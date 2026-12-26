package main

import (
	"bytes"
	"errors"
	"io"
	"net/http"
	"strings"
	"testing"
	"time"
)

type panelTransport func(*http.Request) (*http.Response, error)

func (f panelTransport) RoundTrip(req *http.Request) (*http.Response, error) { return f(req) }
func coldTick(t *testing.T, r *control, now time.Time) {
	t.Helper()
	r.startPage(now)
	deadline := time.Now().Add(time.Second)
	for r.nav.waiting != nil && time.Now().Before(deadline) {
		time.Sleep(time.Millisecond)
		r.startPage(now)
	}
	if r.nav.waiting != nil {
		t.Fatal("reachability check did not finish")
	}
}

func TestColdStart(t *testing.T) {
	var out, log bytes.Buffer
	calls := 0
	b := &bridge{out: &out, report: &log, grant: grant{client: &http.Client{Transport: panelTransport(func(req *http.Request) (*http.Response, error) {
		calls++
		if req.URL.String() != active.url(0) || req.Method != "GET" || req.Header.Get("Authorization") != "" || req.Header.Get("Cookie") != "" || req.Body != nil {
			t.Error("unexpected probe")
		}
		if calls == 1 {
			return nil, errors.New("private-network-detail")
		}
		return &http.Response{StatusCode: 200, Body: io.NopCloser(strings.NewReader(""))}, nil
	})}}}
	r := control{b: b, awake: true}
	now := time.Now()
	coldTick(t, &r, now)
	if calls != 0 {
		t.Fatal("before attach")
	}
	r.attached = true
	coldTick(t, &r, now)
	if out.Len() != 0 || !strings.Contains(log.String(), "panel unreachable") || strings.Contains(log.String(), "private-network-detail") {
		t.Fatal("network down")
	}
	coldTick(t, &r, now.Add(time.Second))
	if calls != 1 {
		t.Fatal("backoff missing")
	}
	coldTick(t, &r, now.Add(3*time.Second))
	if !strings.Contains(out.String(), "Page.navigate") || strings.Contains(out.String(), "Page.reload") {
		t.Fatal("no recovery")
	}
	for i := 1; i <= 7; i++ {
		coldTick(t, &r, now.Add(time.Duration(20*i)*time.Second))
	}
	if strings.Count(out.String(), "Page.navigate") != 3 || !r.nav.exhausted(now.Add(150*time.Second)) {
		t.Fatal("expected bounded retries")
	}
	r.command("reload", now)
	coldTick(t, &r, now)
	if strings.Count(out.String(), "Page.navigate") != 4 || strings.Contains(out.String(), "Page.reload") {
		t.Fatal("blank reload")
	}
	r.nav.received()
	r.dashboard = true
	r.command("pause", now)
	r.dashboard = false
	r.command("resume 7 2", now)
	coldTick(t, &r, now.Add(time.Hour))
	if calls != 5 || r.tab != 2 {
		t.Fatal("warm return navigated")
	}
}

func TestCancelProbe(t *testing.T) {
	stopped := make(chan struct{})
	r := control{awake: true, attached: true, b: &bridge{grant: grant{client: &http.Client{Transport: panelTransport(func(req *http.Request) (*http.Response, error) {
		<-req.Context().Done()
		close(stopped)
		return nil, req.Context().Err()
	})}}}}
	r.startPage(time.Now())
	r.command("pause", time.Now())
	select {
	case <-stopped:
	case <-time.After(time.Second):
		t.Fatal("check still active")
	}
	if r.nav.waiting != nil {
		t.Fatal("stale result may reach new session")
	}
}

func TestRouteRecoveryDuringColdBackoff(t *testing.T) {
	var out bytes.Buffer
	calls := 0
	r := control{awake: true, attached: true, b: &bridge{out: &out, grant: grant{client: &http.Client{Transport: panelTransport(func(req *http.Request) (*http.Response, error) {
		calls++
		if calls <= 5 {
			return nil, errors.New("offline")
		}
		return &http.Response{StatusCode: 200, Body: http.NoBody}, nil
	})}}}}
	now := time.Now()
	for i := 0; i < 5; i++ {
		now = now.Add(2 * time.Second)
		coldTick(t, &r, now)
	}
	if r.nav.next.Sub(now) != 15*time.Second {
		t.Fatal("missing cold-start backoff")
	}
	now = now.Add(time.Second)
	r.command("route-ready", now)
	r.command("route-ready", now)
	coldTick(t, &r, now)
	r.nav.received()
	r.command("route-ready", now)
	if calls != 6 || strings.Count(out.String(), "Page.navigate") != 1 || r.live {
		t.Fatal("route recovery must start one check and keep controls locked")
	}
}

func init() {
	active = settings{Schema: 1, Origin: "https://offline.test", Path: "/panel", Mode: "private"}
}
