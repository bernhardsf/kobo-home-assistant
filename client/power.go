package main

import (
	"os"
	"strings"
)

// Passive observations only. Nickel decides whether a cable transition wakes
// the reader. A counter change across a pause cannot prove what woke it.
type powerSample struct {
	in, out string
	key     keyIRQ
}

func samplePower() powerSample {
	raw, _ := os.ReadFile("/proc/interrupts")
	return parsePower(string(raw))
}

func parsePower(raw string) powerSample {
	s := powerSample{key: powerIRQ(raw)}
	for _, line := range strings.Split(cableEvents(raw), "\n") {
		name := strings.ReplaceAll(strings.ToLower(line), "_", "-")
		if strings.Contains(name, "dcin-in") {
			s.in = line
		}
		if strings.Contains(name, "dcin-out") {
			s.out = line
		}
	}
	return s
}

func (s powerSample) compare(next powerSample, log func(string)) {
	if s.in != "" && next.in != "" && s.in != next.in {
		log("power input attached during pause")
	}
	if s.out != "" && next.out != "" && s.out != next.out {
		log("power input detached during pause")
	}
	if s.key.onePress(next.key) {
		log("power button pair during pause")
	} else if s.key.sameSource(next.key) && s.key == next.key {
		log("power button counts unchanged during pause")
	}
}
