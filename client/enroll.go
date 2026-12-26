package main

import (
	"bufio"
	"fmt"
	"io"
	"os"
	"strings"
	"time"
)

// Only the server's own authorization page gets touches. No dashboard
// bindings or reader grant are installed in the temporary sign-in process.
func enroll(b *bridge, l login, done <-chan struct{}) string {
	return runEnrollment(b, l, done, app, "isolated", os.Stdin, guardReason)
}
func runEnrollment(b *bridge, l login, done <-chan struct{}, root, isolation string, keys io.Reader, guard func() string) string {
	events := make(chan msg, 8)
	stop := make(chan struct{})
	defer close(stop)
	go func() {
		defer close(events)
		for i := 0; i < 300; i++ {
			if meta, e := os.Stat(isolation); e == nil && meta.Size() == 1 {
				break
			}
			select {
			case <-stop:
				return
			case <-time.After(100 * time.Millisecond):
			}
		}
		if meta, e := os.Stat(isolation); e != nil || meta.Size() != 1 || b.attach() != nil {
			return
		}
		if _, e := b.call("Fetch.enable", obj{"patterns": []obj{{"resourceType": "Document", "requestStage": "Request"}}}); e != nil {
			return
		}
		fmt.Println("attached")
		b.send("Page.navigate", obj{"url": l.url()})
		for {
			m, e := b.next()
			if e != nil {
				return
			}
			select {
			case events <- m:
			case <-stop:
				return
			}
		}
	}()
	lines := make(chan string, 8)
	go func() {
		defer close(lines)
		in := bufio.NewScanner(keys)
		for in.Scan() {
			select {
			case lines <- in.Text():
			case <-stop:
				return
			}
		}
	}()
	tick := time.NewTicker(time.Second)
	defer tick.Stop()
	timeout := time.After(5 * time.Minute)
	r := control{b: b, attached: true}
	var mainFrame string
	for {
		select {
		case <-timeout:
			return "authorization"
		case <-done:
			return "renderer"
		case <-tick.C:
			if guard() != "" {
				return "storage"
			}
		case m, ok := <-events:
			if !ok {
				return "renderer"
			}
			if m.Session != b.session {
				continue
			}
			switch m.Method {
			case "Fetch.requestPaused":
				u := m.Params.Request.URL
				id := m.Params.RequestID
				if strings.HasPrefix(u, l.callback+"?") && mainFrame != "" && m.Params.FrameID == mainFrame {
					b.send("Fetch.failRequest", obj{"requestId": id, "errorReason": "Aborted"})
					cred, e := l.exchange(u, webClient())
					if e != nil || guard() != "" || l.commit(root, cred) != nil {
						return "authorization"
					}
					fmt.Println("enrolled")
					return "closed"
				}
				if !strings.HasPrefix(u, l.origin+"/") {
					b.send("Fetch.failRequest", obj{"requestId": id, "errorReason": "BlockedByClient"})
					return "authorization"
				}
				b.send("Fetch.continueRequest", obj{"requestId": id})
			case "Page.frameNavigated":
				f := m.Params.Frame
				if f.Parent != "" || f.URL == "about:blank" {
					continue
				}
				if f.Unreachable != "" {
					return "network"
				}
				if !strings.HasPrefix(f.URL, l.origin+"/auth/") {
					return "authorization"
				}
				mainFrame = f.ID
				r.dashboard = true
				r.live = true
				fmt.Println("auth-page")
			case "Inspector.targetCrashed":
				return "renderer"
			}
		case line, ok := <-lines:
			if !ok || line == "quit" {
				return "closed"
			}
			if line == "pause" {
				return "cancelled"
			}
			if strings.HasPrefix(line, "resume ") {
				r.awake = true
				if r.live {
					fmt.Println("auth-page")
				}
				continue
			}
			if !r.live || !r.awake {
				continue
			}
			if key, ok := strings.CutPrefix(line, "key "); ok {
				if len(key) == 1 && key[0] >= 32 && key[0] < 127 {
					b.send("Input.insertText", obj{"text": key})
				} else if code := map[string]int{"Backspace": 8, "Enter": 13, "Tab": 9}[key]; code != 0 {
					for _, kind := range []string{"keyDown", "keyUp"} {
						b.send("Input.dispatchKeyEvent", obj{"type": kind, "key": key, "code": key, "windowsVirtualKeyCode": code})
					}
				}
				continue
			}
			var action string
			var x, y int
			if _, e := fmt.Sscanf(line, "%s %d %d", &action, &x, &y); e == nil {
				r.touch(action, x, y)
			}
		}
	}
}
