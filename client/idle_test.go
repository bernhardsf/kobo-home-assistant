package main

import (
	"bytes"
	"io"
	"net/http"
	"os"
	"strings"
	"testing"
	"time"
)

func TestSessionAcrossSuspend(t *testing.T) {
	file := t.TempDir() + "/fixture"
	if err := os.WriteFile(file, []byte("sample"), 0600); err != nil {
		t.Fatal(err)
	}
	calls := 0
	g := grant{file: file, origin: "https://reader.test", client: &http.Client{Transport: panelTransport(func(r *http.Request) (*http.Response, error) {
		calls++
		return &http.Response{StatusCode: 200, Body: io.NopCloser(strings.NewReader(`{"access_token":"fixture","expires_in":1800}`))}, nil
	})}}
	get := func(expect int, force bool) token {
		result, ok := g.request(false, force)
		if !ok || calls != expect {
			t.Fatalf("unexpected request count %d, expected %d", calls, expect)
		}
		return result
	}
	get(1, false)
	g.wallIssue = g.wallIssue.Add(-10 * time.Minute)
	if v := get(1, false); v.Lifetime > 1200 || !g.reused {
		t.Fatal("short sleep lifetime")
	}
	// A 46 minute wall-clock interval with only 7 minutes of CPU uptime.
	g.issued = g.issued.Add(-7 * time.Minute)
	g.wallIssue = g.wallIssue.Add(-36 * time.Minute)
	if v := get(2, false); v.Lifetime != 1800 || g.reused {
		t.Fatal("stale token after long suspend")
	}
	get(3, true)
	g.wallIssue = g.wallIssue.Add(time.Hour)
	get(4, false)
	g.issued = g.issued.Add(-31 * time.Minute)
	get(5, false)
}

func TestPowerSettings(t *testing.T) {
	var out bytes.Buffer
	b := bridge{out: &out, session: "test", nonce: "nonce", updates: make(chan string, 4)}
	b.tools.context = 22
	m := msg{Method: "Runtime.bindingCalled", Session: "test"}
	m.Params.Context = 22
	m.Params.Name = "claraAppRequest"
	for _, value := range []string{"P0", "P1", "B0", "B1", "E0", "E1", "E2", "P", "E1 extra", "B1\n", "0B"} {
		m.Params.Payload = "nonce:power:" + value
		b.event(m)
		if len(value) == 2 && strings.Contains("PBE", value[:1]) && value != "E2" {
			if len(b.updates) != 1 || <-b.updates != "power-set "+value {
				t.Fatal(value)
			}
		} else if len(b.updates) > 0 {
			t.Fatal(value)
		}
	}
	r := control{b: &b, awake: true, attached: true, dashboard: true, live: true}
	r.command("policy E1 E ok", time.Now())
	if r.c.timeout != 15 || !strings.Contains(out.String(), "clara-power") {
		t.Fatal("eco default")
	}
	r.command("policy E1 P ok", time.Now())
	if r.c.timeout != 30 {
		t.Fatal("charging override")
	}
	r.c.explicitTimeout = true
	r.command("policy E1 E ok", time.Now())
	if r.c.timeout != 30 {
		t.Fatal("user preference lost")
	}
	r.command("pace quiet", time.Now())
	if !r.quiet {
		t.Fatal("quiet pace")
	}
	r.command("pace fast", time.Now())
	if r.quiet {
		t.Fatal("fast pace")
	}
}

func TestDrainTrend(t *testing.T) {
	var d drainTrend
	for i := 0; i < 30; i++ {
		if d.sample(1000+int64(i)*60, 90-i/15, false) != 0 {
			t.Fatal("premature estimate")
		}
	}
	if d.sample(2800, 88, false) != 4 {
		t.Fatal("30 minute rate")
	}
	if d.sample(2860, 88, true) != 0 || d.first != 0 {
		t.Fatal("charging")
	}
	d.sample(3000, 87, false)
	if d.sample(7200, 80, false) != 0 || d.initial != 80 {
		t.Fatal("sleep gap")
	}
}
