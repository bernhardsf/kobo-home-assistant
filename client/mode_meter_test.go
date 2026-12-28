package main

import (
	"bufio"
	"bytes"
	"encoding/json"
	"os"
	"path/filepath"
	"testing"
	"time"
)

func sampleReading() modeReading {
	return modeReading{at: time.Now(), boot: 1000, pct: 85, status: "Discharging", power: powerSample{in: "in", out: "out"}}
}

func TestModeWindows(t *testing.T) {
	a := sampleReading()
	b := a
	b.pct = 83
	b.boot += 3600000
	b.at = b.at.Add(time.Hour)
	for _, mode := range []string{"P", "B", "E", "eco-idle"} {
		w := measuredWindow(mode, "closed", a, b)
		if w.Mode != mode || w.Quality != "ok" || w.MS != 3600000 || w.SuspendMS != 0 || w.From-w.To != 2 {
			t.Fatal(w)
		}
	}
	if w := measuredWindow("hidden", "E", a, b); w.Quality != "mixed" {
		t.Fatal(w)
	}
	b.at = a.at.Add(time.Second)
	if w := measuredWindow("hidden", "E", a, b); w.Mode != "sleep" || w.Quality != "ok" || w.SuspendMS != 3599000 {
		t.Fatal(w)
	}
	if w := measuredWindow("eco-idle", "E", a, b); w.Mode != "eco-idle" || w.Quality != "ok" {
		t.Fatal(w)
	}
	if w := measuredWindow("E", "hidden", a, b); w.Quality != "mixed" {
		t.Fatal(w)
	}
	for reason, change := range map[string]func(*modeReading){
		"powered": func(p *modeReading) { p.status = "Charging" },
		"cable":   func(p *modeReading) { p.power.out = "changed" },
		"unknown": func(p *modeReading) { p.pct = -1 },
		"rise":    func(p *modeReading) { p.pct = 90 },
		"clock":   func(p *modeReading) { p.boot = 0 },
	} {
		c := b
		change(&c)
		if w := measuredWindow("hidden", "E", a, c); w.Quality != reason {
			t.Fatal(reason, w)
		}
	}
}

func TestModeBoundaries(t *testing.T) {
	dir := t.TempDir()
	p := sampleReading()
	reads := 0
	m := newModeMeter(dir)
	m.read = func() modeReading { reads++; p.at = p.at.Add(time.Minute); p.boot += 60000; return p }
	r := control{meter: m, b: &bridge{out: &bytes.Buffer{}}, awake: true, dashboard: true}
	now := time.Now()
	for _, cmd := range []string{"policy E1 E ok", "policy E1 E ok", "pace quiet", "eco-idle"} {
		r.command(cmd, now)
	}
	if reads != 2 {
		t.Fatal(reads)
	}
	for i := 0; i < 10; i++ {
		r.command("eco-gap 1", now)
	}
	if reads != 2 {
		t.Fatal("Eco background read", reads)
	}
	r.command("pause", now)
	r.command("pause", now)
	p.boot += 3600000
	r.dashboard = false
	r.command("resume 2 0", now)
	r.command("resume 3 0", now)
	r.command("policy B1 B ok", now)
	r.command("policy B1 P ok", now)
	m.change("closed")
	if reads != 7 {
		t.Fatal(reads)
	}
	raw, err := os.ReadFile(m.path)
	if err != nil {
		t.Fatal(err)
	}
	scanner := bufio.NewScanner(bytes.NewReader(raw))
	for _, mode := range []string{"E", "eco-idle", "sleep", "E", "B", "P"} {
		var w modeWindow
		if !scanner.Scan() || json.Unmarshal(scanner.Bytes(), &w) != nil || w.Mode != mode || w.Quality != "ok" {
			t.Fatalf("%s %v %s", mode, w, raw)
		}
	}
	if scanner.Scan() {
		t.Fatal("extra transition")
	}
}

func TestModeBounded(t *testing.T) {
	dir := t.TempDir()
	m := newModeMeter(dir)
	m.read = sampleReading
	for i := 0; i < 1600; i++ {
		m.change([]string{"P", "B"}[i%2])
	}
	for _, name := range []string{m.path, m.path + ".1"} {
		if st, e := os.Stat(name); e != nil || st.Size() > modeLogLimit {
			t.Fatal(name, e)
		}
	}
	outside := filepath.Join(dir, "target")
	os.WriteFile(outside, []byte("unchanged"), 0600)
	m.path = filepath.Join(dir, "link")
	if err := os.Symlink(outside, m.path); err != nil {
		t.Fatal(err)
	}
	m.change("E")
	if raw, _ := os.ReadFile(outside); string(raw) != "unchanged" {
		t.Fatal("followed link")
	}
}

func BenchmarkModeUnchanged(b *testing.B) {
	m := newModeMeter(b.TempDir())
	m.read = func() modeReading { b.Fatal("unexpected sample"); return modeReading{} }
	m.mode = "E"
	b.ResetTimer()
	for i := 0; i < b.N; i++ {
		m.change("E")
	}
}
func BenchmarkModeTransition(b *testing.B) {
	m := newModeMeter(b.TempDir())
	m.read = sampleReading
	b.ResetTimer()
	for i := 0; i < b.N; i++ {
		m.change([]string{"B", "E"}[i%2])
	}
}
