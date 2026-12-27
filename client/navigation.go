package main

import (
	"context"
	"fmt"
	"net/http"
	"time"
)

// Cold start runs on the control loop. The one in-flight reachability check
// uses no cookies or reader grant. Its result cannot outlive pause or X.
type navigation struct {
	waiting            chan string
	cancel             context.CancelFunc
	document           bool
	next               time.Time
	attempts, failures int
}

func checkPanel(ctx context.Context, client *http.Client, target string) string {
	req, err := http.NewRequestWithContext(ctx, http.MethodGet, target, nil)
	if err != nil {
		return "panel request failed"
	}
	res, err := client.Do(req)
	if err != nil {
		return "panel unreachable"
	}
	defer res.Body.Close()
	if res.StatusCode != http.StatusOK {
		return "panel HTTP error"
	}
	return "panel reachable"
}

func (n *navigation) stopCheck() {
	if n.cancel != nil {
		n.cancel()
	}
	n.cancel = nil
	n.waiting = nil
}

func (n *navigation) received() {
	n.stopCheck()
	*n = navigation{document: true}
}

func (n *navigation) retry() {
	n.stopCheck()
	*n = navigation{}
}

const maxVisits = 3

// An explicit browser error permits an earlier retry. If the browser never
// answers, release it so Retry can start a fresh process.
func (n *navigation) failed(now time.Time) {
	if !n.document && n.attempts > 0 && n.attempts < maxVisits {
		n.next = now.Add(2 * time.Second)
	}
}

func (n *navigation) exhausted(now time.Time) bool {
	return !n.document && n.attempts >= maxVisits && !now.Before(n.next)
}

// Only the initial, unconfirmed document may auto-navigate. A sleeping or
// previously loaded dashboard keeps its tab and WebSocket recovery path.
func (r *control) startPage(now time.Time) {
	n := &r.nav
	if !r.awake || !r.attached || n.document || n.attempts >= maxVisits || now.Before(n.next) {
		return
	}
	target := r.routes().url(r.tab)
	if target == "" {
		return
	}
	if n.waiting == nil {
		ctx, cancel := context.WithTimeout(context.Background(), 2*time.Second)
		result := make(chan string, 1)
		n.waiting, n.cancel = result, cancel
		go func() { result <- checkPanel(ctx, r.b.grant.client, target) }()
		return
	}
	select {
	case status := <-n.waiting:
		n.stopCheck()
		if status != "panel reachable" {
			if r.tab >= active.count() && status == "panel HTTP error" {
				r.tab = r.lastPin
				n.retry()
				fmt.Println("fallback", r.tab)
				return
			}
			n.failures++
			n.next = now.Add(1200 * time.Millisecond)
			if n.failures >= 5 {
				n.next = now.Add(15 * time.Second)
			}
			if n.failures == 1 {
				r.b.note(status)
				if status == "panel unreachable" {
					fmt.Println("network-wait")
				}
				fmt.Println("unavailable")
			}
			return
		}
		n.failures = 0
		n.attempts++
		r.b.note("panel reachable, opening dashboard")
		r.prepareView(target)
		r.b.send("Page.navigate", obj{"url": target})
		// A hung/blank tab may never return a navigation error. Allow slow
		// responses, then try the known URL again, never a chrome-error URL.
		n.next = now.Add(15 * time.Second)
	default:
	}
}
