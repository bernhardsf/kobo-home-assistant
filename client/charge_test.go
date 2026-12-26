package main

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestChargeHistory(t *testing.T) {
	dir := t.TempDir()
	battery := filepath.Join(dir, "bat")
	os.Mkdir(battery, 0700)
	put := func(name, s string) {
		if err := os.WriteFile(filepath.Join(battery, name), []byte(s), 0600); err != nil {
			t.Fatal(err)
		}
	}
	put("type", "Battery\n")
	put("status", "Discharging\n")
	h := openChargeLog(dir)
	const now = 1800000000
	for _, bad := range []string{"", "-1", "101", "0x", "-0"} {
		put("capacity", bad)
		if !strings.Contains(h.sample(dir, now, true), `"Percent":-1`) || len(h.points) > 0 {
			t.Fatal("invalid gauge", bad)
		}
	}
	put("capacity", "0\n")
	if !strings.Contains(h.sample(dir, now, true), `"Percent":0`) || h.sample(dir, now+59, false) != "" {
		t.Fatal("poll timing")
	}
	put("status", "Charging")
	put("capacity", "9")
	if !strings.Contains(h.sample(dir, now+60, false), `"Charging":true`) || len(h.points) != 1 {
		t.Fatal("charging, write throttle")
	}
	h.sample(dir, now+300, false)
	h = openChargeLog(dir)
	if len(h.points) != 2 || h.points[1][1] != 9 {
		t.Fatal("reopen")
	}
	h.sample(dir, now+86401, false)
	if len(h.points) != 2 || h.points[0][0] != now+300 {
		t.Fatal("expiry")
	}
	h.sample(dir, now, false)
	if len(h.points) != 1 || h.points[0][0] != now {
		t.Fatal("clock rollback")
	}
	os.WriteFile(h.path, []byte("[[123,"), 0600)
	if len(openChargeLog(dir).points) != 0 {
		t.Fatal("corrupt history")
	}
}
