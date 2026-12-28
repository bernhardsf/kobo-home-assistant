package main

import (
	"bufio"
	"encoding/json"
	"fmt"
	"os"
	"os/signal"
	"path/filepath"
	"strconv"
	"strings"
	"syscall"
	"time"
)

// Sleep has its own allowlist. The front light still tops out at ten minutes.
func sleepDelay(value string) int {
	switch value {
	case "0", "15", "30", "60", "120", "300", "600", "1800", "3600", "10800", "21600", "43200", "86400":
		n, _ := strconv.Atoi(value)
		return n
	}
	return -1
}

// Only the Qt parent can write these messages. Keep the touch stream separate
// from the page bridge and discard incomplete gestures across sleep.
func validPower(v string) bool {
	return len(v) == 2 && strings.ContainsAny(v[:1], "PBE") && (v[1] == '0' || v[1] == '1')
}

type control struct {
	meter                                  *modeMeter
	policy, effective                      string
	quiet, eco                             bool
	extras                                 []link
	extraScript                            string
	lastPin                                int
	nav                                    navigation
	pausedPower                            powerSample
	resuming, awaitResume                  bool
	b                                      *bridge
	c                                      controller
	history                                *chargeLog
	attached, dashboard, awake, held, live bool
	epoch                                  uint64
	tab                                    int
}

func (r *control) emit(name string, data any) {
	if !r.attached || !r.awake || !r.dashboard {
		return
	}
	payload, err := json.Marshal(data)
	if err != nil {
		return
	}
	exp := `if(self===top && location.origin===` + jsString(active.Origin) + `)window.dispatchEvent(new CustomEvent(` + jsString(name) + `,{detail:` + string(payload) + `}))`
	r.b.send("Runtime.evaluate", obj{"expression": exp, "silent": true})
}

func (r *control) battery(now time.Time, force bool) {
	if data := r.history.sample(batteryRoot, now.Unix(), force); data != "" {
		r.emit("clara-battery", json.RawMessage(data))
		n, charging := gauge(batteryRoot)
		fmt.Println("battery", n, charging)
	}
}

func (r *control) touch(kind string, x, y int) {
	if !r.live || !r.awake || !r.dashboard || x < 0 || x >= 1072 || y < 0 || y >= 1358 {
		return
	}
	typ, ok := map[string]string{"down": "touchStart", "move": "touchMove", "up": "touchEnd", "cancel": "touchCancel"}[kind]
	if !ok || (kind == "down") == r.held {
		return
	}
	points := []obj{}
	if kind == "down" || kind == "move" {
		points = append(points, obj{"x": float64(x) / 2, "y": float64(y) / 2, "id": 1})
		r.held = true
	} else {
		r.held = false
	}
	r.b.send("Input.dispatchTouchEvent", obj{"type": typ, "touchPoints": points})
}

func (r *control) invalidate() {
	if r.held {
		r.touch("cancel", 0, 0)
	}
	r.live = false
}

func (r *control) powerDetails(saved bool) obj {
	return obj{"choice": r.policy, "active": r.effective, "saved": saved, "seconds": r.c.timeout}
}
func (r *control) applyDefaults() {
	if r.c.explicitTimeout || r.effective == "" {
		return
	}
	r.c.timeout = 15
	if r.effective == "P" {
		r.c.timeout = 30
	}
}

// Eco turns the frontlight off as soon as it pauses. Check briefly for
// a late firmware restore on the existing slow tick after each suspend.
func (r *control) ecoLight(now time.Time, start bool) {
	c := &r.c
	if !r.eco || !c.enabled {
		return
	}
	if start {
		c.checkUntil = now.Add(4 * time.Second)
	} else if !now.Before(c.checkUntil) {
		return
	}
	if c.sleepLight() && (start || !c.dim) {
		c.dim = true
		fmt.Println("eco-dark")
	}
}

func (r *control) command(s string, now time.Time) bool {
	if s == "pace quiet" || s == "pace fast" {
		r.quiet = s == "pace quiet"
		return true
	}
	if strings.HasPrefix(s, "policy ") {
		f := strings.Fields(s)
		if len(f) == 4 && validPower(f[1]) && (f[2] == f[1][:1] || (f[1][1] == '1' && f[2] == "P")) && (f[3] == "ok" || f[3] == "error") {
			if r.history != nil && r.effective != f[2] {
				r.history.trend = drainTrend{}
			}
			r.policy, r.effective = f[1], f[2]
			r.measureMode()
			r.applyDefaults()
			if r.live {
				r.emit("clara-power", r.powerDetails(f[3] == "ok"))
			}
		}
		return true
	}
	var epoch uint64
	var tab int
	if s == "quit" {
		return false
	}
	if strings.HasPrefix(s, "eco-gap ") {
		if _, err := fmt.Sscanf(s, "eco-gap %d", &epoch); err == nil && r.eco {
			next := samplePower()
			if r.pausedPower.key.onePress(next.key) {
				fmt.Println("eco-key", epoch)
			} else {
				r.ecoLight(now, true)
			}
		}
		return true
	}
	if s == "pause" || s == "eco-idle" {
		r.eco = s == "eco-idle" && r.awake && r.dashboard
		if r.awake {
			if r.history != nil {
				r.history.trend = drainTrend{}
			}
			r.resuming = r.dashboard
			r.pausedPower = samplePower()
			r.invalidate()
			r.awake = false
			r.nav.stopCheck()
			r.c.adjust(int(r.b.tools.light.Swap(0)), now)
			r.c.saveLevel(now)
			r.ecoLight(now, true)
			// Never write the backlight while Nickel owns a modal or sleeps.
		}
		r.measureMode()
		return true
	}
	if _, e := fmt.Sscanf(s, "resume %d %d", &epoch, &tab); e == nil && epoch >= r.epoch && tab >= 0 && tab < r.routes().count() {
		// Qt issues a new epoch on loss of connectivity. An in-flight
		// reply from the previous socket must never resume input.
		if r.awaitResume && epoch == r.epoch {
			return true
		}
		r.awaitResume = false
		waking := !r.awake
		r.eco = false
		if !r.awake && r.pausedPower != (powerSample{}) {
			r.pausedPower.compare(samplePower(), r.b.note)
			r.pausedPower = powerSample{}
		}
		r.invalidate()
		if active.Mode == "custom" && r.routes().url(tab) != r.routes().url(r.tab) {
			r.nav.retry()
			r.dashboard = false
		}
		r.epoch, r.tab, r.awake = epoch, tab, true
		if tab < active.count() {
			r.extras = nil
		}
		if r.dashboard {
			// Let the browser verify HA while we read the backlight and
			// battery gauge and possibly save a point to the history file.
			r.probe()
			// Revalidating a lost connection also uses "resume". It is
			// not a user wake and must not change brightness or its timer.
			if waking {
				r.c.wakeLight(now)
				fmt.Println("lit")
			}
			r.battery(now, true)
		}
		r.measureMode()
		return true
	}
	if !r.awake {
		return true
	}
	if s == "route-ready" {
		// A route can return during the cold-start backoff. Only advance
		// a failed reachability check, never navigate an existing page.
		if r.attached && !r.nav.document && r.nav.failures > 0 && r.nav.waiting == nil {
			r.nav.next = now
			r.startPage(now)
		}
		return true
	}
	if s == "reload" {
		r.invalidate()
		// A failed first visit can leave Chromium on about:blank. Retry
		// always targets the configured URL until a document has answered.
		if r.dashboard && r.nav.document {
			r.b.send("Page.reload", obj{"ignoreCache": true})
		} else {
			r.b.note("retry dashboard URL")
			r.nav.retry()
			r.startPage(now)
		}
		r.dashboard = false
		return true
	}
	if !r.attached || !r.dashboard {
		return true
	}
	if s == "check" {
		r.probe()
		return true
	}
	if s == "activity" {
		wasDim := r.c.dim
		r.c.mark("touch")
		r.c.tick(now)
		if wasDim && !r.c.dim {
			fmt.Println("lit")
		}
		return true
	}
	if !r.live {
		return true
	}
	if raw, ok := strings.CutPrefix(s, "sleep-result "); ok {
		value, status, found := strings.Cut(raw, " ")
		if delay := sleepDelay(value); found && delay >= 0 && (status == "saved" || status == "failed") {
			r.emit("clara-sleep", obj{"seconds": delay, "saved": status == "saved"})
		}
		return true
	}
	if s == "tools" || strings.HasPrefix(s, "tools ") {
		// Older hosts lack a sleep clock. Never offer a timer they cannot run.
		sleep := sleepDelay(strings.TrimPrefix(s, "tools "))
		level := 0
		if r.c.enabled {
			level = r.c.on
		}
		r.battery(now, true)
		r.emit("clara-tools", obj{"level": level, "seconds": r.c.timeout, "sleep": sleep, "power": r.powerDetails(true)})
		return true
	}
	if _, e := fmt.Sscanf(s, "tab %d", &tab); e == nil && tab >= 0 && tab < r.routes().count() {
		if active.Mode == "custom" && r.routes().url(tab) != r.routes().url(r.tab) {
			r.invalidate()
			r.dashboard = false
			r.tab = tab
			r.nav.retry()
			r.startPage(now)
			return true
		}
		r.tab = tab
		r.emit("clara-kiosk-tab", tab)
		return true
	}
	var kind string
	var x, y int
	if _, e := fmt.Sscanf(s, "%s %d %d", &kind, &x, &y); e == nil {
		r.touch(kind, x, y)
	}
	return true
}

func (r *control) probe() {
	if r.awaitResume {
		return
	}
	r.emit("clara-check", obj{"epoch": r.epoch, "tab": r.tab, "resuming": r.resuming})
}

// Document lifetime and connection health are independent. In particular,
// a token refresh may fail as the radio comes up, then succeed on the
// same page. No second "dashboard" event will arrive in that case.
func (r *control) connectionEvent(message string) string {
	switch message {
	case "loading":
		r.invalidate()
		r.resuming = false
		r.dashboard = false
		r.nav.received()
	case "unavailable", "offline":
		r.invalidate()
		if r.dashboard {
			r.awaitResume = true
			if message == "unavailable" {
				r.b.note("connection unavailable, retaining dashboard")
				// Use the normal disconnected state and delayed Retry button.
				return "offline"
			}
		}
	case "link-ready":
		if !r.live {
			r.probe()
		}
		return ""
	case "dashboard":
		r.nav.received()
		r.dashboard = true
		r.probe()
	}
	return message
}

func (r *control) verifyReply(message string) bool {
	if !r.awake || !r.dashboard || r.awaitResume || message != "online "+strconv.FormatUint(r.epoch, 10)+" "+strconv.Itoa(r.tab) {
		return false
	}
	r.resuming = false
	r.live = true
	if r.tab < active.count() {
		r.lastPin = r.tab
	}
	return true
}

func (r *control) settings(now time.Time) {
	if r.eco {
		r.ecoLight(now, false)
		return
	}
	if !r.awake || !r.dashboard {
		return
	}
	if r.held {
		r.c.last = now
	}
	tools := &r.b.tools
	r.c.adjust(int(tools.light.Swap(0)), now)
	if n := int(tools.timeout.Swap(0)); n > 0 {
		if !r.c.setTimeout(n, now) {
			n = -r.c.timeout
		}
		r.emit("clara-timeout", n)
	}
	if requested := tools.language.Swap(nil); requested != nil {
		code := *requested
		if !writePreference(filepath.Join(profile, "language"), code) {
			code = ""
		}
		r.emit("clara-language", code)
	}
	wasDim := r.c.dim
	r.c.tick(now)
	if !wasDim && r.c.dim {
		fmt.Println("dim")
	}
	r.battery(now, false)
	if tools.refresh.Swap(false) {
		fmt.Println("loading")
		r.command("reload", now)
	}
}

func serve(tmp string, b *bridge, done <-chan struct{}) string {
	r := control{b: b, c: controller{dir: tmp, preference: profile + "/front-light-seconds"}, history: openChargeLog(profile)}
	r.meter = newModeMeter(profile)
	defer func() {
		if r.meter.mode != "" && storageAvailable() {
			r.meter.change("closed")
		}
	}()
	defer r.nav.stopCheck()
	stop := make(chan os.Signal, 1)
	signal.Notify(stop, syscall.SIGTERM, syscall.SIGINT)
	defer signal.Stop(stop)
	lines := make(chan string, 32)
	go func() {
		defer close(lines)
		in := bufio.NewScanner(os.Stdin)
		for in.Scan() {
			lines <- in.Text()
		}
	}()
	tick := time.NewTicker(200 * time.Millisecond)
	defer tick.Stop()
	var check time.Time
	lightStarted := false
	defer func() {
		if lightStarted && guardReason() == "" {
			if r.awake {
				r.c.restore()
			} else {
				r.c.saveLevel(time.Now())
			}
		}
	}()
	for {
		select {
		case <-stop:
			return "term"
		case <-done:
			return "renderer"
		case s, ok := <-lines:
			quiet := r.quiet
			if !ok || !r.command(s, time.Now()) {
				return "closed"
			}
			if quiet != r.quiet {
				if r.quiet {
					tick.Reset(time.Second)
				} else {
					tick.Reset(200 * time.Millisecond)
				}
			}
		case message := <-b.updates:
			switch message {
			case "disconnected", "isolation", "signed-out", "renderer":
				return message
			case "attached":
				r.attached = true
				if r.awake {
					n, charging := gauge(batteryRoot)
					fmt.Println("battery", n, charging)
				}
			case "signed-in":
				// Progress only. This must never mark the dashboard live.
			case "navigation-failed":
				r.nav.failed(time.Now())
				continue
			case "loading", "unavailable", "offline", "link-ready", "dashboard":
				message = r.connectionEvent(message)
				if message == "" {
					continue
				}
			default:
				if id, ok := strings.CutPrefix(message, "script "); ok {
					r.extraScript = id
					continue
				}
				if info, ok := strings.CutPrefix(message, "views "); ok {
					if r.live && r.awake && r.dashboard {
						r.receiveViews(info)
					}
					continue
				}
				if strings.HasPrefix(message, "sleep-set ") || strings.HasPrefix(message, "power-set ") {
					if r.live && r.awake && r.dashboard {
						fmt.Println(message)
					}
					continue
				}
				if !r.verifyReply(message) {
					continue
				}
			}
			fmt.Println(message)
		case now := <-tick.C:
			if now.After(check) {
				if reason := guardReason(); reason != "" {
					return reason
				}
				check = now.Add(time.Second)
			}
			if r.awake && r.nav.exhausted(now) {
				return "page-timeout"
			}
			r.startPage(now)
			if !lightStarted && r.awake && r.dashboard {
				r.c.start(lightRoot, now)
				r.applyDefaults()
				lightStarted = true
				r.battery(now, true)
			}
			r.settings(now)
		}
	}
}
