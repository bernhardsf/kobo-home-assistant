package main

import (
	"bufio"
	"crypto/rand"
	"encoding/hex"
	"fmt"

	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"syscall"
	"time"
)

const base = "/mnt/onboard/.adds/kobrowser"
const app = base + "/v2"
const profile = app + "/settings"
const lightRoot = "/sys/class/backlight/mxc_msp430.0"

func command(tmp string) *exec.Cmd {
	cmd := exec.Command(base+"/lib/ld-linux-armhf.so.3",
		"--library-path", base+"/lib", "--preload", app+"/private.so", base+"/bin/content_shell",
		"--browser-subprocess-path="+base+"/bin/content_shell.sh",
		"--no-zygote", "--no-sandbox", "--ozone-platform=fbdev",
		"--user-data-dir="+tmp+"/profile", "--disk-cache-dir="+tmp+"/cache", "--disk-cache-size=4194304",
		"--disable-dev-shm-usage", "--remote-debugging-pipe",
		"--js-flags=--jitless", "--disable-gpu", "--in-process-gpu", "--disable-gpu-compositing",
		"--disable-software-rasterizer", "--enable-low-end-device-mode", "--renderer-process-limit=1",
		"--force-device-scale-factor=2", "--disable-background-networking", "--disable-component-update",
		"--mute-audio", "--enable-features=NetworkServiceInProcess2", "--disable-smooth-scrolling", "about:blank")
	cmd.Dir = tmp
	cmd.Env = []string{"PATH=/bin:/usr/bin:/sbin:/usr/sbin", "HOME=" + tmp, "TMPDIR=" + tmp,
		"FONTCONFIG_FILE=" + app + "/fonts.conf", "XDG_CACHE_HOME=" + tmp,
		"FBDEV_DEVICE=" + tmp + "/panel.fb", "FBDEV_EINK_LIB=" + app + "/private.so", "FBDEV_BAR=0",
		"FBDEV_GRAB_TOUCH=0", "KOBO_HA_FRAME_READY=" + tmp + "/frame", "KOBO_HA_INPUT_BLOCKED=" + tmp + "/isolated"}
	cmd.SysProcAttr = processGroup()
	return cmd
}

// No listening socket, persistent Chromium profile, credentials in argv or
// public control surface. Only the two private pipes reach this child.
func run(dir string) string {
	if reason := guardReason(); reason != "" {
		return reason
	}
	cwd, err := os.Stat(".")
	if err != nil {
		return "ram-stat"
	}
	tmp, reason := sessionDir("/tmp", dir, cwd)
	if reason != "" {
		return reason
	}
	// Old Qt hosts created only 1358 rows. Never map a full-screen
	// browser onto that shorter file before the plugin update activates.
	fb, err := os.Lstat(filepath.Join(tmp, "panel.fb"))
	if err != nil || !fb.Mode().IsRegular() || fb.Size() != 1072*1448*2 {
		return "display-version"
	}
	if !privateRAM(tmp) {
		return "ram-fs"
	}
	if tmp != dir || filepath.Dir(tmp) != "/tmp" {
		fmt.Println("trace ram-alias")
	}
	if os.Mkdir("/tmp/clara-handoff.lock", 0700) != nil {
		return "busy"
	}
	defer os.Remove("/tmp/clara-handoff.lock")
	if reason := guardReason(); reason != "" {
		return reason
	}
	cmd := command(tmp)
	r, w, err := os.Pipe()
	if err != nil {
		return "pipe"
	}
	defer r.Close()
	defer w.Close()
	in, out, err := os.Pipe()
	if err != nil {
		return "pipe"
	}
	defer in.Close()
	defer out.Close()
	cmd.ExtraFiles = []*os.File{r, out}
	var tag [24]byte
	if _, err = rand.Read(tag[:]); err != nil {
		return "nonce"
	}
	b := &bridge{updates: make(chan string, 16), began: time.Now(), report: os.Stdout, in: bufio.NewReader(in), out: w, nonce: hex.EncodeToString(tag[:])}
	var loginFlow login
	enrollMode := len(os.Args) == 4 && os.Args[1] == "enroll"
	if enrollMode {
		loginFlow, err = begin(os.Args[2], os.Args[3] == "lan")
	} else {
		active, err = loadProfile(app)
		if err != nil || !active.valid() {
			return "profile"
		}
		b.grant, err = active.account(app)
		if err == nil {
			_, err = b.grant.secret()
		}
	}
	if err != nil {
		return "authorization"
	}
	if err = cmd.Start(); err != nil {
		return "start"
	}
	r.Close()
	out.Close()
	done := make(chan struct{})
	go func() { cmd.Wait(); close(done) }()
	defer func() {
		// The whole group belongs to this launch. Never signal Nickel or
		// another KOBrowser. Clean up even on an interrupted handshake.
		syscall.Kill(-cmd.Process.Pid, syscall.SIGKILL)
		<-done
	}()
	if enrollMode {
		return enroll(b, loginFlow, done)
	}
	go func() {
		defer func() { b.updates <- "disconnected" }()
		// The installed backend must have used the isolated input scan.
		for i := 0; i < 300; i++ {
			if meta, e := os.Stat(filepath.Join(tmp, "isolated")); e == nil && meta.Size() == 1 {
				if b.init() != nil {
					return
				}
				b.updates <- "attached"
				for {
					m, e := b.next()
					if e != nil {
						return
					}
					b.event(m)
				}
			}
			time.Sleep(100 * time.Millisecond)
		}
		b.updates <- "isolation"
	}()
	return serve(tmp, b, done)
}

func main() {
	runtime.LockOSThread() // Linux ties Pdeathsig to the creating thread.
	syscall.Umask(0077)
	if len(os.Args) > 1 && os.Args[1] != "enroll" {
		utility(os.Args[1:])
		return
	}
	dir, err := os.Getwd()
	if err != nil {
		fmt.Println("exit", "getwd")
		return
	}
	fmt.Println("exit", run(dir))
}
