package main

import (
	"bufio"
	"bytes"
	"context"
	"encoding/base64"
	"io"
	"net/http"
	"os"
	"os/exec"
	"strings"
	"testing"
	"time"
)

// A fresh desktop browser. Only local fixtures, no device commands.
// Exercise the actual inherited fds,
// renderer connection and touch input instead of mocking the protocol.
func desktopPipe(t *testing.T, test func(*bridge)) {
	exe := os.Getenv("CHROME")
	if exe == "" {
		t.Skip("CHROME not specified")
	}
	ctx, cancel := context.WithTimeout(context.Background(), 30*time.Second)
	defer cancel()
	cmd := exec.CommandContext(ctx, exe, "--headless", "--remote-debugging-pipe",
		"--no-first-run", "--no-default-browser-check", "--disable-sync", "--disable-extensions",
		"--disable-background-networking", "--disable-component-update", "--disable-gpu",
		"--proxy-server=http://127.0.0.1:1", "--js-flags=--jitless",
		"--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1", "--user-data-dir="+t.TempDir(),
		"--window-size=536,679", "--force-device-scale-factor=2", "about:blank")
	r, w, e := os.Pipe()
	if e != nil {
		t.Fatal(e)
	}
	defer func() {
		// Closing the command pipe ends this test browser even if the
		// enrollment goroutine is still attaching. Leave its session alone.
		w.Close()
		if cmd.Process != nil {
			cmd.Wait()
		}
	}()
	in, out, e := os.Pipe()
	if e != nil {
		t.Fatal(e)
	}
	defer in.Close()
	cmd.ExtraFiles = []*os.File{r, out}
	if e = cmd.Start(); e != nil {
		t.Fatal(e)
	}
	r.Close()
	out.Close()
	b := &bridge{in: bufio.NewReader(in), out: w}
	test(b)
}

func TestDesktopTouchPipe(t *testing.T) {
	desktopPipe(t, func(b *bridge) {
		var e error
		if e = b.attach(); e != nil {
			t.Fatal("private pipe handshake", e)
		}
		evaluate := func(js string) error {
			_, e := b.call("Runtime.evaluate", obj{"expression": js})
			return e
		}
		if e = evaluate(`document.body.innerHTML='<button style="position:absolute;left:100px;top:100px;width:90px;height:90px">Test</button>';window.hits=0;document.querySelector('button').onclick=()=>hits++`); e != nil {
			t.Fatal(e)
		}
		c := control{b: b, awake: true, attached: true, dashboard: true, live: true}
		c.touch("down", 264, 280)
		c.touch("up", 264, 280)
		for i := 0; i < 20; i++ {
			if evaluate("if(hits!==1)throw Error('tap missing')") == nil {
				return
			}
			time.Sleep(50 * time.Millisecond)
		}
		t.Fatal("expected exactly one synthetic click at 132,140")
	})
}

// The network is blocked by a dead loopback proxy. Intercept both loads
// inside the throwaway browser and serve an empty fixture on the second.
func TestColdBrowserNavigation(t *testing.T) {
	desktopPipe(t, func(b *bridge) {
		var log bytes.Buffer
		b.began = time.Now()
		b.report = &log
		b.nonce = "offline"
		b.updates = make(chan string, 8)
		b.grant.client = &http.Client{Transport: panelTransport(func(req *http.Request) (*http.Response, error) {
			return &http.Response{StatusCode: 200, Body: io.NopCloser(strings.NewReader(""))}, nil
		})}
		if err := b.init(); err != nil {
			t.Fatal(err)
		}
		if _, err := b.call("Fetch.enable", obj{"patterns": []obj{{"urlPattern": "*"}}}); err != nil {
			t.Fatal(err)
		}
		r := control{b: b, attached: true, awake: true}
		now := time.Now()
		coldTick(t, &r, now)
		requests := 0
		retried := false
		for {
			m, err := b.next()
			if err != nil {
				t.Fatalf("document failed, log %s", log.String())
			}
			if m.Method == "Fetch.requestPaused" {
				requests++
				if requests == 1 {
					b.send("Fetch.failRequest", obj{"requestId": m.Params.RequestID, "errorReason": "InternetDisconnected"})
				} else {
					b.send("Fetch.fulfillRequest", obj{"requestId": m.Params.RequestID, "responseCode": 200,
						"responseHeaders": []obj{{"name": "Content-Type", "value": "text/html"}},
						"body":            base64.StdEncoding.EncodeToString([]byte("<!doctype html><title>Simulated</title>"))})
				}
				continue
			}
			b.event(m)
			select {
			case event := <-b.updates:
				if event == "navigation-failed" && !retried {
					retried = true
					r.nav.failed(now)
					coldTick(t, &r, now.Add(2*time.Second))
					continue
				}
				if event != "loading" || !retried || requests < 2 || !strings.Contains(log.String(), "navigation net::ERR_INTERNET_DISCONNECTED") {
					t.Fatalf("unexpected page result %s %s", event, log.String())
				}
				return
			default:
			}
		}
	})
}

// Load a transient fourth view through the actual browser pipe. No real
// network, account or dashboard is involved.
func TestExtraViewPipe(t *testing.T) {
	prior := active
	defer func() { active = prior }()
	active = settings{Schema: 1, Origin: "https://offline.test", Mode: "custom", Path: "/", IncludeViews: true,
		Tabs: []link{{Name: "Home", Path: "/dashboard/home"}, {Name: "Rooms", Path: "/dashboard/rooms"}, {Name: "Energy", Path: "/energy"}}}
	desktopPipe(t, func(b *bridge) {
		b.nonce = "fixture"
		b.updates = make(chan string, 8)
		if err := b.init(); err != nil {
			t.Fatal(err)
		}
		if _, err := b.call("Fetch.enable", obj{"patterns": []obj{{"urlPattern": "*"}}}); err != nil {
			t.Fatal(err)
		}
		r := control{b: b, epoch: 7}
		r.receiveViews("7:0:[{\"name\":\"Deck\",\"path\":\"/dashboard/deck\"}]")
		r.tab = 3
		target := r.routes().url(r.tab)
		if target != "https://offline.test/dashboard/deck?external_auth=1" {
			t.Fatal("extra target")
		}
		r.prepareView(target)
		b.send("Page.navigate", obj{"url": target})
		for {
			m, err := b.next()
			if err != nil {
				t.Fatal(err)
			}
			if m.Method == "Fetch.requestPaused" {
				b.send("Fetch.fulfillRequest", obj{"requestId": m.Params.RequestID, "responseCode": 200,
					"responseHeaders": []obj{{"name": "Content-Type", "value": "text/html"}},
					"body":            base64.StdEncoding.EncodeToString([]byte("<!doctype html><title>Fixture</title>"))})
				continue
			}
			b.event(m)
			select {
			case change := <-b.updates:
				if id, ok := strings.CutPrefix(change, "script "); ok {
					r.extraScript = id
					continue
				}
				if change != "loading" || r.extraScript == "" {
					t.Fatal("unregistered document", change)
				}
				if _, err := b.call("Runtime.evaluate", obj{"expression": "if(!window.externalApp)throw Error('no companion')"}); err != nil {
					t.Fatal(err)
				}
				r.tab = 0
				r.prepareView(active.url(0))
				if r.extraScript != "" {
					t.Fatal("temporary registration retained")
				}
				return
			default:
			}
		}
	})
}
