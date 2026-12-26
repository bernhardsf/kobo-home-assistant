package main

import (
	"encoding/binary"
	"fmt"
	"strconv"
	"strings"
	"time"
)

// Some MTK kernels report the battery itself online even while discharging.
func unplugged(status, online []string) bool { return powerBlock(status, online) == "" }

// Inconclusive samples can be retried, never treated as an unplugged reader.
func powerPending(reason string) bool {
	switch reason {
	case "power readings incomplete", "battery discharge unconfirmed", "USB offline status unavailable", "external power status unreadable":
		return true
	}
	return false
}

func powerBlock(status, online []string) string {
	if len(status) != len(online) {
		return "power readings incomplete"
	}
	battery, usbOff, unreadable := false, false, false
	for i, s := range status {
		switch s {
		case "Discharging":
			battery = true
		case "Charging", "Full", "Not charging":
			return "battery reports " + s
		default:
			switch online[i] {
			case "0":
				usbOff = true
			case "":
			case "1":
				return "external supply online"
			default:
				unreadable = true
			}
		}
	}
	if unreadable {
		return "external power status unreadable"
	}
	if !battery {
		return "battery discharge unconfirmed"
	}
	if !usbOff {
		return "USB offline status unavailable"
	}
	return ""
}
func locked(conf string) bool {
	if strings.TrimSpace(conf) == "" {
		return true
	}
	for _, s := range strings.Split(strings.ToLower(conf), "\n") {
		key, value, ok := strings.Cut(s, "=")
		if !ok {
			continue
		}
		key = strings.TrimSpace(key)
		if strings.Contains(key, "unlock") || strings.Contains(key, "pincode") || strings.Contains(key, "pinlock") || key == "pin" || strings.Contains(key, "screenlock") {
			switch strings.TrimSpace(value) {
			case "0", "false", "":
			default:
				return true
			}
		}
	}
	return false
}

// Read only KEY_POWER on the dedicated power button device. Never grab input.
// Input timestamps use CLOCK_BOOTTIME, so an old press cannot cross suspend.
type button struct {
	down, release time.Duration
	invalid       bool
}

func (b *button) events(data []byte) {
	if len(data)%16 != 0 {
		b.invalid = true
		return
	}
	for len(data) >= 16 {
		e := data[:16]
		data = data[16:]
		u := binary.LittleEndian
		typ, code := u.Uint16(e[8:]), u.Uint16(e[10:])
		if typ == 0 && code == 3 {
			b.invalid = true
			return
		}
		if typ != 1 || code != 116 {
			continue
		}
		at := time.Duration(u.Uint32(e))*time.Second + time.Duration(u.Uint32(e[4:]))*time.Microsecond
		switch u.Uint32(e[12:]) {
		case 1:
			b.down = at
			b.release = 0
		case 0:
			if b.down > 0 && at >= b.down && at-b.down < 2*time.Second {
				b.release = at
			}
			b.down = 0
		}
	}
}
func safeWake(b button, resumed, now time.Duration, irq int, name string) bool {
	if b.invalid || b.down != 0 || b.release <= 0 || b.release < resumed-2*time.Second || b.release > resumed+3*time.Second || b.release > now || irq < 1 {
		return false
	}
	return allowedWakeIRQ(irq, name)
}
func allowedWakeIRQ(irq int, name string) bool {
	name = strings.ToLower(name)
	for _, s := range []string{"rtc", "alarm", "charger", "usb", "timer", "wifi", "wlan", "hall", "cover"} {
		if strings.Contains(name, s) {
			return false
		}
	}
	return irq == 90 || strings.Contains(name, "pwrkey") || strings.Contains(name, "power-key") || strings.Contains(name, "powerkey")
}
func irqName(raw string, id int) string {
	for _, line := range strings.Split(raw, "\n") {
		k, tail, ok := strings.Cut(line, ":")
		if ok && strings.TrimSpace(k) == strconv.Itoa(id) {
			fields := strings.Fields(tail)
			for len(fields) > 0 {
				if _, err := strconv.ParseUint(fields[0], 10, 64); err != nil {
					break
				}
				fields = fields[1:]
			}
			return strings.Join(fields, " ")
		}
	}
	return ""
}

func idle(state []byte) bool { return strings.TrimSpace(string(state)) == "not running" }

// Only describe power-related kernel counters and whether a button edge
// arrived. Never record raw input, other devices' events or session data.
func buttonReport(b button, start, end string) string {
	result := "power input down=" + strconv.FormatBool(b.down != 0) +
		" release=" + strconv.FormatBool(b.release != 0) + " invalid=" + strconv.FormatBool(b.invalid)
	counts := func(row string) uint64 {
		var total uint64
		for _, field := range strings.Fields(row) {
			n, err := strconv.ParseUint(field, 10, 64)
			if err != nil {
				break
			}
			total += n
		}
		return total
	}
	before := make(map[string]uint64)
	for _, row := range strings.Split(start, "\n") {
		id, fields, _ := strings.Cut(row, ":")
		before[strings.TrimSpace(id)] = counts(fields)
	}
	for _, row := range strings.Split(end, "\n") {
		id, fields, ok := strings.Cut(row, ":")
		id = strings.TrimSpace(id)
		if _, err := strconv.Atoi(id); !ok || err != nil {
			continue
		}
		lower := strings.ToLower(fields)
		if !strings.Contains(lower, "bd71828") && !strings.Contains(lower, "gpio_keys") &&
			!strings.Contains(lower, "pwrkey") && !strings.Contains(lower, "push") {
			continue
		}
		a, exists := before[id]
		z := counts(fields)
		if !exists || z <= a {
			continue
		}
		result += " irq " + id + " +" + strconv.FormatUint(z-a, 10) + " " + strings.Join(strings.Fields(fields), " ")
		if len(result) > 420 {
			return result[:420]
		}
	}
	return result
}

// IRQ 90 is shared. Clara firmware 6.1.286258 exposes two dedicated
// bd71828_pwrkey children. Match hardware lines 16/17, never Linux IRQ IDs.
type keyIRQ struct {
	id, peer         int
	count, peerCount uint64
}

func (a keyIRQ) sameSource(b keyIRQ) bool {
	return a.id > 0 && a.id == b.id && a.peer == b.peer
}

func (a keyIRQ) onePress(b keyIRQ) bool {
	return a.sameSource(b) && b.count > a.count && b.count-a.count == 1 &&
		(a.peer == 0 || (b.peerCount > a.peerCount && b.peerCount-a.peerCount == 1))
}

// Polls may straddle a tap. Keep the baseline briefly for the second edge.
// After a hold, lost edge or counter reset, require a fresh complete pair.
type keyWindow struct {
	base    keyIRQ
	partial time.Time
}

func (w *keyWindow) sample(next keyIRQ, now time.Time) bool {
	prev := w.base
	if prev.sameSource(next) && prev.peer != 0 {
		if prev == next && w.partial.IsZero() {
			return false
		}
		if w.partial.IsZero() {
			w.partial = now
		}
		if now.Sub(w.partial) >= 2*time.Second {
			w.base = next
			w.partial = time.Time{}
			return false
		}
		if next.count >= prev.count && next.peerCount >= prev.peerCount &&
			next.count-prev.count <= 1 && next.peerCount-prev.peerCount <= 1 &&
			(next.count == prev.count) != (next.peerCount == prev.peerCount) {
			return false
		}
	}
	w.base = next
	w.partial = time.Time{}
	return prev.onePress(next)
}

func powerIRQ(raw string) keyIRQ {
	var found, pair keyIRQ
	for _, line := range strings.Split(raw, "\n") {
		left, right, ok := strings.Cut(line, ":")
		if !ok || !strings.Contains(strings.ToLower(right), "bd71828") {
			continue
		}
		n, err := strconv.Atoi(strings.TrimSpace(left))
		if err != nil || n <= 0 || n == 90 {
			continue
		}
		fields := strings.Fields(right)
		if len(fields) < 2 {
			continue
		}
		action := strings.ReplaceAll(strings.ToLower(fields[len(fields)-1]), "_", "-")
		switch action {
		case "bd71828-pwrkey", "bd71828-power-key", "bd71828-shortpush", "bd71828-pwrkey.0", "bd71828-pwrkey.auto", "shortpush", "pwrkey":
		case "gpio-keys":
			// Linux gpio_keys uses its generic name when the BD71828
			// short-push button has no description. Require the actual
			// controller field too, never an arbitrary GPIO or parent IRQ.
			controller := ""
			for _, field := range fields[:len(fields)-1] {
				if _, err := strconv.ParseUint(field, 10, 64); err != nil {
					controller = strings.ToLower(field)
					break
				}
			}
			if controller != "bd71828" && controller != "bd71828_irq" && controller != "bd71828-irq" {
				continue
			}
		default:
			continue
		}
		if strings.Contains(right, ",") {
			return keyIRQ{}
		}
		var count uint64
		for i, field := range fields {
			val, err := strconv.ParseUint(field, 10, 64)
			if err != nil {
				if i == 0 {
					return keyIRQ{}
				}
				break
			}
			if count+val < count {
				return keyIRQ{}
			}
			count += val
		}
		// This handler can own additional idle lines. Only hardware
		// lines 16 and 17 together identify a tap on this controller.
		if action == "bd71828-pwrkey" && len(fields) >= 5 && fields[len(fields)-4] == "bd71828_irq" && fields[len(fields)-2] == "Edge" {
			switch fields[len(fields)-3] {
			case "16":
				if pair.id != 0 {
					return keyIRQ{}
				}
				pair.id, pair.count = n, count
			case "17":
				if pair.peer != 0 {
					return keyIRQ{}
				}
				pair.peer, pair.peerCount = n, count
			}
			continue
		}
		if found.id != 0 {
			return keyIRQ{}
		}
		found = keyIRQ{id: n, count: count}
	}
	if pair.id != 0 || pair.peer != 0 {
		if found.id != 0 || pair.id == 0 || pair.peer == 0 || pair.id == pair.peer {
			return keyIRQ{}
		}
		return pair
	}
	return found
}

func counterWake(b button, irq int, name string, before, after keyIRQ, stable time.Duration) bool {
	return !b.invalid && b.down == 0 && irq == 90 && allowedWakeIRQ(irq, name) &&
		strings.Contains(" "+name+" ", " bd71828_irq ") && stable >= time.Second &&
		before.onePress(after)
}

// Report only power-key wiring, including lines with no counter changes.
func powerLayout(raw string) string {
	var keys []string
	for _, line := range strings.Split(raw, "\n") {
		left, right, ok := strings.Cut(line, ":")
		if !ok || !strings.Contains(right, "bd71828_irq") || !strings.Contains(right, "bd71828_pwrkey") {
			continue
		}
		id, err := strconv.Atoi(strings.TrimSpace(left))
		fields := strings.Fields(right)
		if err != nil || id <= 0 || len(fields) < 5 {
			continue
		}
		lineNumber, err := strconv.Atoi(fields[len(fields)-3])
		if err != nil {
			continue
		}
		keys = append(keys, strconv.Itoa(id)+"/"+strconv.Itoa(lineNumber))
		if len(keys) == 8 {
			break
		}
	}
	return strings.Join(keys, " ")
}

// Sample only the PMIC cable events. Battery status can change to Full
// without a cable transition and is not evidence of USB storage access.
func cableEvents(raw string) string {
	var rows []string
	for _, row := range strings.Split(raw, "\n") {
		name := strings.ReplaceAll(strings.ToLower(row), "_", "-")
		if strings.Contains(name, "dcin-in") || strings.Contains(name, "dcin-out") {
			rows = append(rows, strings.Join(strings.Fields(row), " "))
		}
	}
	return strings.Join(rows, "\n")
}

type wakeGate struct {
	start  keyIRQ
	cables string
	edge   time.Time
}

// An entire new down/up pair is required. A timer, shared IRQ 90, a
// partial key, a double tap or a cable event cannot restore the dashboard.
func (g *wakeGate) sample(current keyIRQ, cables string, now time.Time) (wake, abort bool) {
	a := g.start
	if a.peer == 0 || !a.sameSource(current) || g.cables != cables ||
		current.count < a.count || current.peerCount < a.peerCount ||
		current.count-a.count > 1 || current.peerCount-a.peerCount > 1 {
		return false, true
	}
	if current == a {
		return false, !g.edge.IsZero()
	}
	if g.edge.IsZero() {
		g.edge = now
	}
	if now.Sub(g.edge) >= 2*time.Second {
		return false, true
	}
	return a.onePress(current), false
}

func chargingStatus(reason string) bool {
	switch reason {
	case "battery reports Charging", "battery reports Full", "battery reports Not charging", "external supply online":
		return true
	}
	return false
}

// A failed repaint is different from a failure to park the browser. Only
// the former has already seen the wake tap. Bind it to the current counters,
// cable state and two clocks so the one-shot watcher cannot reuse a stale tap.
func wakeStamp(now, mono time.Duration, raw string) string {
	k := powerIRQ(raw)
	if k.peer == 0 {
		return ""
	}
	return fmt.Sprintf("%d %d %d %d %d %d %q", now, mono, k.id, k.peer, k.count, k.peerCount, cableEvents(raw))
}
func freshStamp(stamp string, now, mono time.Duration, raw string) bool {
	var b, m int64
	if n, err := fmt.Sscan(stamp, &b, &m); err != nil || n != 2 {
		return false
	}
	age, awake := now-time.Duration(b), mono-time.Duration(m)
	return b > 0 && m > 0 && age >= 0 && age <= 8*time.Second && awake >= 0 &&
		age-awake < 300*time.Millisecond && awake-age < 300*time.Millisecond &&
		stamp == wakeStamp(time.Duration(b), time.Duration(m), raw)
}
