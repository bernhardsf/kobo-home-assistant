package main

import (
	"encoding/json"
	"math"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"syscall"
	"time"
)

// Called only at existing lifecycle boundaries. No timer, network traffic,
// screen updates or writes on the periodic Eco background gap.
type modeMeter struct {
	path string
	read func() modeReading
	mode string
	last modeReading
}

type modeReading struct {
	at     time.Time // Go's monotonic component excludes Linux suspend.
	boot   int64     // /proc/uptime includes suspend, independent of clock corrections.
	pct    int
	status string
	power  powerSample
}

func readMode(root string) modeReading {
	pct, status := gaugeStatus(root)
	p := modeReading{at: time.Now(), pct: pct, status: status, power: samplePower()}
	raw, _ := os.ReadFile("/proc/uptime")
	up, _, _ := strings.Cut(string(raw), " ")
	if seconds, err := strconv.ParseFloat(up, 64); err == nil && seconds > 0 && seconds < 1e10 {
		p.boot = int64(math.Round(seconds * 1000))
	}
	return p
}

// Each line stands alone, so a crash, rotation or reboot never joins
// unrelated endpoints. Keep unplugged flat intervals in the denominator.
type modeWindow struct {
	End       int64  `json:"end"`
	Mode      string `json:"mode"`
	Next      string `json:"next"`
	MS        int64  `json:"ms"`
	SuspendMS int64  `json:"suspend_ms"`
	From      int    `json:"from"`
	To        int    `json:"to"`
	Quality   string `json:"quality"`
}

func measuredWindow(mode, next string, a, b modeReading) modeWindow {
	ms := b.boot - a.boot
	gap := ms - b.at.Sub(a.at).Milliseconds()
	w := modeWindow{b.at.Unix(), mode, next, ms, max(0, gap), a.pct, b.pct, "ok"}
	switch {
	case a.boot <= 0 || b.boot <= 0 || ms <= 0 || gap < -100 || gap > ms:
		w.Quality = "clock"
	case a.pct < 0 || b.pct < 0 || a.status == "" || b.status == "":
		w.Quality = "unknown"
	case a.status != "Discharging" || b.status != "Discharging":
		w.Quality = "powered"
	case a.power.in == "" || a.power.out == "" || b.power.in == "" || b.power.out == "":
		w.Quality = "unknown"
	case a.power.in != b.power.in || a.power.out != b.power.out:
		w.Quality = "cable"
	case b.pct > a.pct:
		w.Quality = "rise"
	}
	// A dialog or lock screen also hides the panel. Eco can itself suspend
	// repeatedly while paused. Charge those gaps to Eco, not explicit sleep.
	if mode == "hidden" && ms >= 10000 && gap*10 >= 9*ms && w.Quality != "clock" {
		w.Mode = "sleep"
	} else if (mode == "hidden" || (mode != "eco-idle" && gap >= 150)) && w.Quality == "ok" {
		w.Quality = "mixed"
	}
	return w
}

const modeLogLimit = 32 * 1024

func (m *modeMeter) change(next string) {
	if m == nil || next == m.mode || (m.mode == "" && (next == "hidden" || next == "closed")) {
		return
	}
	p := m.read()
	if m.mode != "" {
		w := measuredWindow(m.mode, next, m.last, p)
		m.append(w)
	}
	m.mode, m.last = next, p
}

// Best-effort local diagnostics. A missing or full log must never block
// an action on an error or force a sync in the suspend path.
func (m *modeMeter) append(w modeWindow) {
	row, err := json.Marshal(w)
	if err != nil {
		return
	}
	row = append(row, '\n')
	if info, err := os.Lstat(m.path); err == nil {
		if !info.Mode().IsRegular() {
			return
		}
		if info.Size()+int64(len(row)) > modeLogLimit {
			if os.Rename(m.path, m.path+".1") != nil {
				return
			}
		}
	} else if !os.IsNotExist(err) {
		return
	}
	f, err := os.OpenFile(m.path, os.O_APPEND|os.O_CREATE|os.O_WRONLY|syscall.O_NOFOLLOW, 0600)
	if err == nil {
		_, _ = f.Write(row)
		_ = f.Close()
	}
}

func (r *control) measureMode() {
	if r.meter == nil {
		return
	}
	switch {
	case r.eco:
		r.meter.change("eco-idle")
	case !r.awake:
		r.meter.change("hidden")
	case r.effective != "":
		r.meter.change(r.effective)
	}
}

func newModeMeter(dir string) *modeMeter {
	return &modeMeter{path: filepath.Join(dir, "battery-modes.jsonl"), read: func() modeReading { return readMode(batteryRoot) }}
}
