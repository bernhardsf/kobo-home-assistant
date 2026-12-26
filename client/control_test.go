package main

import (
	"bytes"
	"encoding/json"
	"os"
	"strings"
	"testing"
	"time"
)

func TestTouch(t *testing.T) {
	var out bytes.Buffer
	r := control{b: &bridge{session: "test", out: &out}, attached: true, awake: true, dashboard: true}
	now := time.Now()
	for _, s := range []string{"down 40 50", "up 40 50", "tab 2", "tools"} {
		r.command(s, now)
	}
	if out.Len() != 0 {
		t.Fatal("stale controls enabled")
	}
	r.live = true
	for _, s := range []string{"down 1072 5", "down 0 -1", "move 0 0", "up 0 0", "bogus 0 0", "tab 3"} {
		r.command(s, now)
	}
	if out.Len() != 0 {
		t.Fatal("invalid touch")
	}
	for _, s := range []string{"down 80 52", "down 80 52", "move 84 54", "pause", "up 84 54", "down 80 52"} {
		r.command(s, now)
	}
	results := bytes.Split(bytes.Trim(out.Bytes(), "\x00"), []byte{0})
	if len(results) != 3 {
		t.Fatal(out.String())
	}
	for i, kind := range []string{"touchStart", "touchMove", "touchCancel"} {
		var m struct {
			Params struct {
				Type        string
				TouchPoints []struct{ X, Y float64 }
			}
		}
		if json.Unmarshal(results[i], &m) != nil || m.Params.Type != kind {
			t.Fatal("gesture order")
		}
		if i == 0 && (m.Params.TouchPoints[0].X != 40 || m.Params.TouchPoints[0].Y != 26) {
			t.Fatal("wrong scale")
		}
	}
	if r.live || r.held || r.awake {
		t.Fatal("touch survived pause")
	}
}

func TestWakeProbeScope(t *testing.T) {
	var out bytes.Buffer
	r := control{b: &bridge{session: "test", out: &out}, attached: true, awake: true, dashboard: true}
	now := time.Now()
	r.command("check", now)
	if !strings.Contains(out.String(), `\"resuming\":false`) {
		t.Fatal("initial check treated as wake")
	}
	out.Reset()
	r.command("pause", now)
	r.command("check", now)
	if out.Len() != 0 {
		t.Fatal("probed during pause")
	}
	r.awake = true
	r.command("check", now)
	if !strings.Contains(out.String(), `\"resuming\":true`) || r.live {
		t.Fatal("wake check must flag resume and keep controls locked")
	}
}

func TestBridgeScope(t *testing.T) {
	var out bytes.Buffer
	b := bridge{out: &out, session: "owned", nonce: "fake", updates: make(chan string, 8)}
	b.tools.context = 20
	m := msg{Method: "Runtime.bindingCalled", Session: "owned"}
	m.Params.Name = "claraAppRequest"
	m.Params.Context = 19
	for _, signal := range []string{"socket-down", "network-ready", "sleep:15"} {
		m.Params.Payload = "fake:" + signal
		b.event(m)
	}
	m.Params.Payload = "fake:online:2:1"
	b.event(m)
	m.Params.Context = 20
	for _, s := range []string{"wrong:online:2:1", "fake:online:2:4", "fake:online:2:1:unexpected", "fake:light:500", "fake:socket-down:extra", "other:network-ready", "fake:sleep:1", "fake:sleep:0015", "fake:sleep:-1", "fake:sleep:0 extra"} {
		m.Params.Payload = s
		b.event(m)
	}
	if out.Len() != 0 || len(b.updates) != 0 || b.tools.light.Load() != 0 {
		t.Fatal("accepted invalid message")
	}
	m.Params.Payload = "fake:online:2:1"
	b.event(m)
	if len(b.updates) != 1 || <-b.updates != "online 2 1" {
		t.Fatal("missing live response")
	}
	var log bytes.Buffer
	b.report = &log
	for signal, expected := range map[string]string{
		"socket-down": "offline", "network-down": "offline",
		"socket-ready": "link-ready", "network-ready": "link-ready",
	} {
		m.Params.Payload = "fake:" + signal
		b.event(m)
		if len(b.updates) != 1 || <-b.updates != expected || !strings.Contains(log.String(), " "+signal+"\n") {
			t.Fatal("wrong connection signal", signal)
		}
	}
	m.Params.Payload = "fake:wake-socket-retry"
	b.event(m)
	if !strings.Contains(log.String(), " wake-socket-retry\n") || len(b.updates) != 0 {
		t.Fatal("wake retry is diagnostic only")
	}
	m.Params.Payload = "fake:connected"
	b.event(m)
	if len(b.updates) != 1 || <-b.updates != "signed-in" {
		t.Fatal("expected sign-in progress only")
	}
}

func TestBrowserContract(t *testing.T) {
	cmd := command("/tmp/vinea-v2-test")
	argv := strings.Join(cmd.Args, " ")
	if !strings.Contains(argv, "--remote-debugging-pipe") || strings.Contains(argv, "--remote-debugging-port") ||
		strings.Contains(argv, "grant") || strings.Contains(argv, "/dev/") {
		t.Fatal("unexpected browser arguments")
	}
	for _, env := range cmd.Env {
		if strings.Contains(env, "/dev/") || strings.Contains(env, "grant") {
			t.Fatal(env)
		}
	}
	if !locked("") || !locked("PinLock=true") || locked("[Power]\nPinLock=false") {
		t.Fatal("screen lock guard")
	}
	if _, err := os.Stat("setup.js"); err != nil {
		t.Fatal(err)
	}
}

func TestSleepSettings(t *testing.T) {
	var out bytes.Buffer
	b := bridge{out: &out, session: "test", nonce: "nonce", updates: make(chan string, 4)}
	b.tools.context = 22
	m := msg{Method: "Runtime.bindingCalled", Session: "test"}
	m.Params.Context = 22
	m.Params.Name = "claraAppRequest"
	for _, value := range []string{"0", "15", "30", "60", "120", "300", "600", "1800", "3600", "10800", "21600", "43200", "86400"} {
		m.Params.Payload = "nonce:sleep:" + value
		b.event(m)
		if len(b.updates) != 1 || <-b.updates != "sleep-set "+value {
			t.Fatal(value)
		}
	}
	r := control{b: &b, attached: true, dashboard: true, awake: true}
	r.command("sleep-result 30 saved", time.Now())
	if out.Len() != 0 {
		t.Fatal("unverified session")
	}
	r.live = true
	for _, bad := range []string{"sleep-result 01 saved", "sleep-result 30 bad", "sleep-result 15 saved now", "sleep-result 86401 saved"} {
		r.command(bad, time.Now())
	}
	if out.Len() != 0 {
		t.Fatal("invalid acknowledgment")
	}
	for _, line := range []string{"sleep-result 0 failed", "sleep-result 30 saved", "sleep-result 86400 saved"} {
		out.Reset()
		r.command(line, time.Now())
		if !strings.Contains(out.String(), "clara-sleep") {
			t.Fatal(line)
		}
	}
	if lightTimeout("1800") != 0 || lightTimeout("86400") != 0 {
		t.Fatal("long sleep values leaked into front light timer")
	}
}

func TestPowerEvidence(t *testing.T) {
	const cable = "199: 3 bd71828_irq 12 Edge bd71828-pwr-dcin-in\n200: 5 bd71828_irq 11 Edge bd71828-pwr-dcin-out\n"
	const keys = "195: 4 bd71828_irq 17 Edge bd71828_pwrkey\n196: 6 bd71828_irq 16 Edge bd71828_pwrkey\n"
	before := parsePower(cable + keys)
	for after, expected := range map[string]string{
		"": "",
		strings.Replace(cable, "200: 5", "200: 6", 1) + keys:                                             "power input detached during pause|power button counts unchanged during pause",
		strings.Replace(cable, "199: 3", "199: 4", 1):                                                    "power input attached during pause",
		cable + "195: 5 bd71828_irq 17 Edge bd71828_pwrkey\n196: 7 bd71828_irq 16 Edge bd71828_pwrkey\n": "power button pair during pause",
	} {
		var labels []string
		before.compare(parsePower(after), func(label string) { labels = append(labels, label) })
		if strings.Join(labels, "|") != expected {
			t.Fatalf("unexpected power evidence %v, want %s", labels, expected)
		}
	}
}
