package main

import (
	"os"
	"path/filepath"
	"strings"
	"syscall"
)

// Report fixed reasons only. Never include the Nickel configuration, paths,
// process IDs or a browser error string in the log on shared storage.
func readerGuard(conf, tmp string, mounted func() bool) string {
	if !mounted() {
		return "storage"
	}
	raw, err := os.ReadFile(conf)
	if err != nil {
		return "config-read"
	}
	if locked(string(raw)) {
		return "screen-lock"
	}
	for _, marker := range []string{"state", "pid"} {
		_, err := os.Lstat(filepath.Join(tmp, "kobrowser."+marker))
		if err == nil {
			return "browser-" + marker
		}
		if !os.IsNotExist(err) {
			return "marker-read"
		}
	}
	return ""
}

func guardReason() string {
	return readerGuard("/mnt/onboard/.kobo/Kobo/Kobo eReader.conf", "/tmp", storageAvailable)
}

// Qt creates the directory via /tmp, whereas getcwd and /proc/self/fd
// can use its physical path. Bind both to the same directory and use the
// resolved name for the framebuffer adapter. Reject aliases of the leaf.
func sessionDir(root, dir string, cwd os.FileInfo) (string, string) {
	name := filepath.Base(dir)
	if !filepath.IsAbs(dir) || !strings.HasPrefix(name, "vinea-v2-") || len(name) == len("vinea-v2-") {
		return "", "ram-name"
	}
	parent, err := filepath.EvalSymlinks(root)
	if err != nil {
		return "", "ram-root"
	}
	actual, err := filepath.EvalSymlinks(filepath.Dir(dir))
	if err != nil || actual != parent {
		return "", "ram-parent"
	}
	physical := filepath.Join(parent, name)
	info, err := os.Lstat(physical)
	if err != nil || !info.IsDir() || cwd == nil || !os.SameFile(info, cwd) {
		return "", "ram-cwd"
	}
	if info.Mode().Perm() != 0700 || int(info.Sys().(*syscall.Stat_t).Uid) != os.Geteuid() {
		return "", "ram-private"
	}
	return physical, ""
}
