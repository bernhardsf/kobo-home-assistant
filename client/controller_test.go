package main

import (
	"os"
	"path/filepath"
	"strconv"
	"testing"
	"time"
)

func TestFrontLight(t *testing.T) {
	for _, start := range []int{0, 26, 100} {
		d := t.TempDir()
		os.WriteFile(filepath.Join(d, "brightness"), []byte(strconv.Itoa(start)), 0600)
		os.WriteFile(filepath.Join(d, "max_brightness"), []byte("100\n"), 0600)
		c := controller{dir: d}
		now := time.Now()
		c.start(d, now)
		if !c.enabled || c.level() == 0 {
			t.Fatal("enable")
		}
		c.mark("held")
		c.tick(now.Add(time.Minute))
		if c.dim {
			t.Fatal("dimmed while dragging")
		}
		c.take("held")
		c.tick(now.Add(90 * time.Second))
		if c.level() != 0 || !c.dim {
			t.Fatal("dim")
		}
		c.mark("touch")
		c.tick(now.Add(91 * time.Second))
		if c.level() != c.on || c.dim {
			t.Fatal("wake")
		}
		c.tick(now.Add(140 * time.Second))
		c.restore()
		if c.level() != start {
			t.Fatal("restore")
		}
		c.mark("garage")
		if c.tab() != 2 || c.tab() != -1 {
			t.Fatal("tab request")
		}
	}
}

func TestReaderTools(t *testing.T) {
	r := readerRequests{context: 12}
	for _, req := range []string{"tag:light:-1", "tag:light:0", "tag:light:101", "tag:light:+1", "tag:light:001", "other:refresh", "other:light:75", "tag:light:80x"} {
		r.accept(12, "tag", req)
	}
	r.accept(11, "tag", "tag:refresh")
	r.accept(13, "tag", "tag:light:28")
	if r.light.Load() != 0 || r.refresh.Load() {
		t.Fatal("invalid tool request accepted")
	}
	d := t.TempDir()
	os.WriteFile(filepath.Join(d, "brightness"), []byte("32"), 0600)
	os.WriteFile(filepath.Join(d, "max_brightness"), []byte("100"), 0600)
	c := controller{dir: d}
	now := time.Now()
	c.start(d, now)
	for _, n := range []string{"1", "100", "73"} {
		r.accept(12, "tag", "tag:light:"+n)
	}
	c.adjust(int(r.light.Swap(0)), now.Add(5*time.Second))
	c.tick(now.Add(34 * time.Second))
	if c.level() != 73 {
		t.Fatal("drag did not set last value")
	}
	c.tick(now.Add(35 * time.Second))
	if c.level() != 0 {
		t.Fatal("idle")
	}
	c.mark("touch")
	c.tick(now.Add(36 * time.Second))
	if c.level() != 73 {
		t.Fatal("new wake brightness")
	}
	r.accept(12, "tag", "tag:refresh")
	if !r.refresh.Swap(false) || r.refresh.Load() {
		t.Fatal("refresh")
	}
	c.restore()
	if c.level() != 32 {
		t.Fatal("restore")
	}
}

func TestLightTimeout(t *testing.T) {
	d := t.TempDir()
	os.WriteFile(filepath.Join(d, "brightness"), []byte("42"), 0600)
	os.WriteFile(filepath.Join(d, "max_brightness"), []byte("100"), 0600)
	pref := filepath.Join(d, "front-light-seconds")
	os.WriteFile(pref, []byte("bogus"), 0600)
	c := controller{dir: d, preference: pref}
	now := time.Now()
	c.start(d, now)
	if c.timeout != 30 {
		t.Fatal("default")
	}
	r := readerRequests{context: 5}
	for _, v := range []string{"0", "-1", "16", "060", "900", "60s", "1e2"} {
		r.accept(5, "tag", "tag:timeout:"+v)
	}
	r.accept(2, "tag", "tag:timeout:60")
	r.accept(5, "wrong", "tag:timeout:60")
	if r.timeout.Load() != 0 {
		t.Fatal("invalid timeout accepted")
	}
	for _, seconds := range []int{15, 30, 60, 120, 300, 600} {
		r.accept(5, "tag", "tag:timeout:"+strconv.Itoa(seconds))
		if !c.setTimeout(int(r.timeout.Swap(0)), now) {
			t.Fatal("save")
		}
		c = controller{dir: d, preference: pref}
		c.start(d, now)
		if c.timeout != seconds {
			t.Fatal("read back")
		}
		deadline := now.Add(time.Duration(seconds) * time.Second)
		c.tick(deadline.Add(-time.Millisecond))
		if c.level() != 42 {
			t.Fatal("early")
		}
		c.tick(deadline)
		if !c.dim || c.level() != 0 {
			t.Fatal("late")
		}
		c.mark("touch")
		c.tick(deadline.Add(time.Second))
		if c.level() != 42 {
			t.Fatal("wake")
		}
	}
	c.preference = filepath.Join(d, "missing", "seconds")
	if c.setTimeout(15, now) || c.timeout != 600 {
		t.Fatal("failed write")
	}
}

func TestReaderLanguage(t *testing.T) {
	r := readerRequests{context: 12}
	dir := t.TempDir()
	path := filepath.Join(dir, "language")
	for _, bad := range []string{"", "EN", "en:extra", "../ja", "it\n", "zz"} {
		r.accept(12, "tag", "tag:language:"+bad)
		if r.language.Load() != nil {
			t.Fatal("invalid language", bad)
		}
	}
	r.accept(0, "tag", "tag:language:fr")
	r.accept(12, "tag", "other:language:de")
	if r.language.Load() != nil {
		t.Fatal("invalid context or token")
	}
	if savedLanguage(dir) != "en" || !writePreference(path, "invalid") || savedLanguage(dir) != "en" {
		t.Fatal("fallback")
	}
	for _, code := range readerLanguages {
		r.accept(12, "tag", "tag:language:"+code)
		if got := r.language.Swap(nil); got == nil || *got != code || !writePreference(path, code) || savedLanguage(dir) != code {
			t.Fatal("preference", code)
		}
	}
}

func TestRememberKioskBrightness(t *testing.T) {
	d := t.TempDir()
	now := time.Now()
	write := func(key, value string) {
		t.Helper()
		if err := os.WriteFile(filepath.Join(d, key), []byte(value), 0600); err != nil {
			t.Fatal(err)
		}
	}
	write("brightness", "99\n")
	write("max_brightness", "100\n")
	pref := filepath.Join(d, "front-light-seconds")
	c := controller{dir: d, preference: pref}
	c.start(d, now)
	c.adjust(40, now)
	c.adjust(11, now.Add(300*time.Millisecond))
	c.tick(now.Add(time.Second / 2))
	if _, err := os.Stat(c.levelPath); !os.IsNotExist(err) {
		t.Fatal("drag wrote early")
	}
	c.tick(now.Add(time.Second))
	if c.saved != 11 {
		t.Fatal("last choice not saved")
	}
	c.sleepLight()
	write("brightness", "99\n")
	c.wakeLight(now)
	write("brightness", "99\n")
	c.tick(now.Add(time.Second))
	if c.level() != 11 {
		t.Fatal("reader overrode wake level")
	}
	c.adjust(22, now)
	c.restore()
	if c.level() != 99 {
		t.Fatal("X must restore the original reader level")
	}
	c = controller{dir: d, preference: pref}
	c.start(d, now)
	if c.level() != 22 || c.initial != 99 {
		t.Fatal("lost latest choice on reopen")
	}
	c.tick(now.Add(time.Minute))
	if c.level() != 0 {
		t.Fatal("re-lit after idle")
	}
	c.restore()
	for _, invalid := range []string{"0", "-4", "101", "broken"} {
		write("front-light-level", invalid)
		c = controller{dir: d, preference: pref}
		c.start(d, now)
		if c.level() != 99 {
			t.Fatal("invalid preference accepted")
		}
	}
}
