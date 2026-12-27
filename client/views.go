package main

import (
	"encoding/json"
	"fmt"
	"net/url"
	"strings"
)

// The control loop owns the optional list. The saved pins and login stay
// immutable in the renderer and its browser event goroutine.
func (r *control) routes() settings {
	s := active
	if len(r.extras) > 0 {
		s.Tabs = append(s.Tabs[:len(s.Tabs):len(s.Tabs)], r.extras...)
	}
	return s
}
func (r *control) receiveViews(message string) {
	if !active.IncludeViews || active.Mode != "custom" || r.tab >= active.count() {
		return
	}
	raw, ok := strings.CutPrefix(message, fmt.Sprintf("%d:%d:", r.epoch, r.tab))
	var list []link
	if !ok || json.Unmarshal([]byte(raw), &list) != nil || len(list) > 128 {
		return
	}
	current, _ := url.Parse(active.Tabs[r.tab].Path)
	base := strings.Split(current.Path, "/")[1]
	if base == "" {
		return
	}
	seen := map[string]bool{}
	for _, pin := range active.Tabs {
		u, _ := url.Parse(pin.Path)
		seen[u.Path] = true
	}
	var extra []link
	for _, v := range list {
		if !validView(v.Path) || strings.ContainsAny(v.Path, "?#") || v.Section != 0 {
			continue
		}
		u, _ := url.Parse(v.Path)
		parts := strings.Split(u.Path, "/")
		name := strings.Join(strings.Fields(v.Name), " ")
		if len(parts) != 3 || parts[1] != base || parts[2] == "" || seen[u.Path] || name == "" || len([]rune(name)) > 24 {
			continue
		}
		seen[u.Path] = true
		extra = append(extra, link{Name: name, Path: v.Path, Icon: "link"})
		if len(extra) == maxTabs {
			break
		}
	}
	r.extras = extra
	labels := make([]string, len(extra))
	for i, v := range extra {
		labels[i] = v.Name
	}
	b, _ := json.Marshal(labels)
	fmt.Println("views", string(b))
}

// Authorize just the selected extra document, using the same exact-URL
// check as a pin. Remove that registration before the next navigation.
func (r *control) prepareView(target string) {
	if r.extraScript != "" {
		r.b.send("Page.removeScriptToEvaluateOnNewDocument", obj{"identifier": r.extraScript})
		r.extraScript = ""
	}
	if r.tab < active.count() {
		return
	}
	views := make([]string, r.tab+1)
	views[r.tab] = target
	data, _ := json.Marshal(obj{"origin": active.Origin, "views": views, "warning": active.Warnings == nil || *active.Warnings})
	js := r.b.source(string(data))
	r.b.send("Page.addScriptToEvaluateOnNewDocument", obj{"source": js})
}
