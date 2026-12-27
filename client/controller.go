package main

import (
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"sync/atomic"
	"time"
)

// The only inter-process messages are fixed marker names in this session's
// private RAM directory. No coordinates, input history or credentials.
type controller struct {
	explicitTimeout                   bool
	dir, file                         string
	initial, on                       int
	timeout                           int
	preference                        string
	levelPath                         string
	saveAfter, checkAfter, checkUntil time.Time
	saved                             int
	last                              time.Time
	dim, enabled                      bool
}

func (c *controller) path(key string) string { return filepath.Join(c.dir, key) }
func (c *controller) take(key string) bool   { return os.Remove(c.path(key)) == nil }
func (c *controller) mark(key string) bool   { return os.WriteFile(c.path(key), nil, 0600) == nil }
func (c *controller) level() int {
	data, e := os.ReadFile(c.file)
	if e != nil {
		return -1
	}
	if len(data) > 0 && data[len(data)-1] == '\n' {
		data = data[:len(data)-1]
	}
	n, e := strconv.Atoi(string(data))
	if e != nil {
		return -1
	}
	return n
}
func (c *controller) set(n int) bool {
	if n < 0 || n > 100 {
		return false
	}
	f, e := os.OpenFile(c.file, os.O_WRONLY|os.O_TRUNC, 0)
	if e != nil {
		return false
	}
	_, e = f.WriteString(strconv.Itoa(n) + "\n")
	return f.Close() == nil && e == nil && c.level() == n
}
func (c *controller) start(path string, now time.Time) {
	c.last = now
	c.timeout = 30
	if data, err := os.ReadFile(c.preference); err == nil {
		if n := lightTimeout(strings.TrimSpace(string(data))); n > 0 {
			c.timeout = n
			c.explicitTimeout = true
		}
	}
	c.file = filepath.Join(path, "max_brightness")
	if c.level() != 100 {
		return
	}
	c.file = filepath.Join(path, "brightness")
	c.initial = c.level()
	if c.initial < 0 || c.initial > 100 {
		return
	}
	c.on = c.initial
	if c.preference != "" {
		c.levelPath = filepath.Join(filepath.Dir(c.preference), "front-light-level")
		if data, err := os.ReadFile(c.levelPath); err == nil {
			raw := strings.TrimSpace(string(data))
			if n, err := strconv.Atoi(raw); err == nil && n >= 1 && n <= 100 && strconv.Itoa(n) == raw {
				c.on, c.saved = n, n
			}
		}
	}
	if c.on == 0 {
		c.on = 15
	}
	c.enabled = c.set(c.on)
}
func (c *controller) tick(now time.Time) {
	if !c.saveAfter.IsZero() && !now.Before(c.saveAfter) {
		c.saveLevel(now)
	}
	if !c.enabled {
		return
	}
	held := false
	if _, err := os.Stat(c.path("held")); err == nil {
		held = true
	}
	if c.take("touch") || held {
		c.last = now
		if c.dim {
			if !c.set(c.on) {
				c.enabled = false
			}
			c.take("dim")
			c.dim = false
		}
	} else if !c.dim && now.Sub(c.last) >= time.Duration(c.timeout)*time.Second && c.mark("dim") {
		if c.set(0) {
			c.dim = true
		} else {
			c.take("dim")
			c.enabled = false
		}
	}
	if !c.dim && now.Before(c.checkUntil) && !now.Before(c.checkAfter) {
		c.ensureLevel()
		c.checkAfter = now.Add(300 * time.Millisecond)
	}
}

// Store only explicit slider choices. Never save the OS level read during
// suspend, charging, dimming or X. Coalesce the drag into one flash write.
func (c *controller) saveLevel(now time.Time) {
	if c.saveAfter.IsZero() {
		return
	}
	if c.on != c.saved && !writePreference(c.levelPath, strconv.Itoa(c.on)) {
		c.saveAfter = now.Add(time.Minute)
		return
	}
	c.saved = c.on
	c.saveAfter = time.Time{}
}

// The reader can restore its own frontlight again while the network joins.
// A transient readback failure must not disable the brightness slider.
func (c *controller) ensureLevel() {
	if c.enabled && c.on > 0 {
		if current := c.level(); current >= 0 && current != c.on {
			c.set(c.on)
		}
	}
}

func (c *controller) wakeLight(now time.Time) {
	c.last, c.dim = now, false
	c.checkAfter, c.checkUntil = now, now.Add(4*time.Second)
	c.ensureLevel()
}

// Avoid a bright pulse when handing the display to Kobo's sleep screen.
// Do not write the saved reader brightness or light up a dark panel.
func (c *controller) sleepLight() bool {
	if !c.enabled {
		return false
	}
	level := c.level()
	if level < 0 || (level > 0 && !c.set(0)) {
		return false
	}
	if !c.dim {
		c.take("dim")
	}
	return true
}
func (c *controller) restore() {
	c.saveLevel(time.Now())
	if c.on > 0 {
		c.set(c.initial)
	}
	c.take("dim")
}
func (c *controller) tab() int {
	choice := -1
	for i, name := range []string{"floor", "scenes", "garage"} {
		if c.take(name) {
			choice = i
		}
	}
	return choice
}

// Only the injected dashboard in the current context can issue a tool request.
// The browser event loop records the latest value. The 150 ms controller loop
// coalesces drag events and owns all writes to the reader's front light.
type readerRequests struct {
	context  int
	light    atomic.Int32
	timeout  atomic.Int32
	language atomic.Pointer[string]
	refresh  atomic.Bool
}

func (r *readerRequests) accept(context int, nonce, payload string) {
	if context <= 0 || context != r.context || nonce == "" {
		return
	}
	if raw, ok := strings.CutPrefix(payload, nonce+":language:"); ok {
		for _, code := range readerLanguages {
			if raw == code {
				r.language.Store(&raw)
				break
			}
		}
		return
	}
	if payload == nonce+":refresh" {
		r.refresh.Store(true)
		return
	}
	if raw, ok := strings.CutPrefix(payload, nonce+":timeout:"); ok {
		if n := lightTimeout(raw); n > 0 {
			r.timeout.Store(int32(n))
		}
		return
	}
	value, ok := strings.CutPrefix(payload, nonce+":light:")
	if !ok || len(value) > 3 {
		return
	}
	n, e := strconv.Atoi(value)
	if e == nil && n >= 1 && n <= 100 && strconv.Itoa(n) == value {
		r.light.Store(int32(n))
	}
}

func (c *controller) adjust(n int, now time.Time) {
	if !c.enabled || c.dim || n < 1 || n > 100 {
		return
	}
	if c.level() != n && !c.set(n) {
		return
	}
	c.on = n
	c.last = now
	if c.levelPath != "" {
		c.saveAfter = now.Add(650 * time.Millisecond)
	}
}

func lightTimeout(value string) int {
	switch value {
	case "15", "30", "60", "120", "300", "600":
		n, _ := strconv.Atoi(value)
		return n
	}
	return 0
}

// The preference belongs to the reader. Keep it across restarts, regardless of USB power.
func (c *controller) setTimeout(n int, now time.Time) bool {
	if !c.enabled || c.dim || lightTimeout(strconv.Itoa(n)) == 0 {
		return false
	}
	c.last = now
	if n == c.timeout && c.explicitTimeout {
		return true
	}
	if !writePreference(c.preference, strconv.Itoa(n)) {
		return false
	}
	c.timeout = n
	c.explicitTimeout = true
	return true
}

var readerLanguages = [...]string{"en", "de", "es", "ja", "fr", "it"}

func savedLanguage(dir string) string {
	data, err := os.ReadFile(filepath.Join(dir, "language"))
	if err == nil {
		for _, code := range readerLanguages {
			if strings.TrimSpace(string(data)) == code {
				return code
			}
		}
	}
	return "en"
}

func writePreference(path, value string) bool {
	tmp, err := os.CreateTemp(filepath.Dir(path), ".setting-*")
	if err != nil {
		return false
	}
	defer os.Remove(tmp.Name())
	_, err = tmp.WriteString(value + "\n")
	if err == nil {
		err = tmp.Sync()
	}
	if tmp.Close() != nil || err != nil || os.Rename(tmp.Name(), path) != nil {
		return false
	}
	return true
}
