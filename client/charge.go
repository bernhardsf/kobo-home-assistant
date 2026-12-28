package main

import (
	"encoding/json"
	"os"
	"path/filepath"
	"strconv"
	"strings"
)

const batteryRoot = "/sys/class/power_supply"

// Read the same gauge as the native bar. A failed read isn't a 0% reading.
func gauge(root string) (int, bool) {
	pct, status := gaugeStatus(root)
	return pct, status == "Charging"
}

func gaugeStatus(root string) (int, string) {
	entries, _ := os.ReadDir(root)
	for _, entry := range entries {
		attr := func(name string) string {
			data, _ := os.ReadFile(filepath.Join(root, entry.Name(), name))
			return strings.TrimSpace(string(data))
		}
		if attr("type") != "Battery" {
			continue
		}
		s := attr("capacity")
		n, err := strconv.Atoi(s)
		if err == nil && len(s) <= 3 && strings.Trim(s, "0123456789") == "" && n >= 0 && n <= 100 {
			return n, attr("status")
		}
	}
	return -1, ""
}

// A session estimate uses contiguous discharge in one mode. Never infer a
// discharge rate across charging, suspend, clock jumps or a missing sample.
type drainTrend struct {
	first, last       int64
	initial, previous int
}

func (d *drainTrend) sample(now int64, percent int, charging bool) float64 {
	if charging || percent < 0 {
		*d = drainTrend{}
		return 0
	}
	if d.first == 0 || now < d.last || now-d.last > 150 || percent > d.previous {
		*d = drainTrend{now, now, percent, percent}
		return 0
	}
	d.last, d.previous = now, percent
	if now-d.first < 1800 || d.initial-percent < 2 {
		return 0
	}
	return float64(d.initial-percent) * 3600 / float64(now-d.first)
}

type chargeLog struct {
	trend   drainTrend
	path    string
	checked int64
	points  [][2]int64
}

func openChargeLog(dir string) *chargeLog {
	h := &chargeLog{path: filepath.Join(dir, "battery-24h.json")}
	if info, err := os.Lstat(h.path); err == nil && info.Mode().IsRegular() && info.Size() <= 16384 {
		data, _ := os.ReadFile(h.path)
		if json.Unmarshal(data, &h.points) != nil {
			h.points = nil
		}
	}
	return h
}

// Called from the existing awake poll. Wall time includes time in suspend.
// Only the latest 24 hours live in the local profile, never in HA.
func (h *chargeLog) sample(root string, now int64, force bool) string {
	if !force && now >= h.checked && now-h.checked < 60 {
		return ""
	}
	h.checked = now
	pct, charging := gauge(root)
	points := h.points[:0]
	for _, p := range h.points {
		if p[0] < now-86400 || p[0] > now || p[1] < 0 || p[1] > 100 {
			continue
		}
		if len(points) == 0 || p[0]-points[len(points)-1][0] >= 300 {
			points = append(points, p)
		}
	}
	h.points = points
	if pct >= 0 && (len(points) == 0 || now-points[len(points)-1][0] >= 300) {
		h.points = append(points, [2]int64{now, int64(pct)})
		raw, _ := json.Marshal(h.points)
		writePreference(h.path, string(raw))
	}
	payload, _ := json.Marshal(struct {
		Rate     float64
		At       int64
		Percent  int
		Charging bool
		Points   [][2]int64
	}{h.trend.sample(now, pct, charging), now, pct, charging, h.points})
	return string(payload)
}
