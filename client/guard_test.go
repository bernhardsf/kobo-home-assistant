package main

import (
	"os"
	"path/filepath"
	"testing"
)

func TestSessionDir(t *testing.T) {
	base, err := filepath.EvalSymlinks(t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	root, alias := filepath.Join(base, "physical"), filepath.Join(base, "tmp")
	dir := filepath.Join(root, "vinea-v2-abcdef")
	if err := os.MkdirAll(dir, 0700); err != nil {
		t.Fatal(err)
	}
	if err := os.Symlink(root, alias); err != nil {
		t.Fatal(err)
	}
	here, err := os.Stat(dir)
	if err != nil {
		t.Fatal(err)
	}
	for _, name := range []string{root, alias} {
		for _, path := range []string{dir, filepath.Join(alias, filepath.Base(dir))} {
			if got, reason := sessionDir(name, path, here); reason != "" || got != dir {
				t.Fatalf("Qt root %s, cwd %s: %s (%s)", name, path, got, reason)
			}
		}
	}
	check := func(path string, info os.FileInfo, want string) {
		t.Helper()
		if p, reason := sessionDir(alias, path, info); reason != want || p != "" {
			t.Fatalf("got %s, %s; want %s", p, reason, want)
		}
	}
	check(filepath.Join(root, "other"), here, "ram-name")
	check(filepath.Join(base, "vinea-v2-abcdef"), here, "ram-parent")
	check(filepath.Join(dir, "vinea-v2-nested"), here, "ram-parent")
	check(dir, nil, "ram-cwd")
	leaf := filepath.Join(root, "vinea-v2-link")
	if err := os.Symlink(dir, leaf); err != nil {
		t.Fatal(err)
	}
	check(leaf, here, "ram-cwd")
	if err := os.Chmod(dir, 0755); err != nil {
		t.Fatal(err)
	}
	check(dir, here, "ram-private")
}

func TestReaderGuard(t *testing.T) {
	tmp := t.TempDir()
	cfg := filepath.Join(tmp, "reader.conf")
	check := func(mounted bool, want string) {
		t.Helper()
		if got := readerGuard(cfg, tmp, func() bool { return mounted }); got != want {
			t.Fatalf("%q, want %q", got, want)
		}
	}
	check(false, "storage")
	check(true, "config-read")
	for _, raw := range []string{"", "[Application]\nPINLock=true"} {
		if err := os.WriteFile(cfg, []byte(raw), 0600); err != nil {
			t.Fatal(err)
		}
		check(true, "screen-lock")
	}
	if err := os.WriteFile(cfg, []byte("PINLock=false"), 0600); err != nil {
		t.Fatal(err)
	}
	for _, suffix := range []string{"state", "pid"} {
		marker := filepath.Join(tmp, "kobrowser."+suffix)
		if err := os.Symlink("missing", marker); err != nil {
			t.Fatal(err)
		}
		check(true, "browser-"+suffix)
		if err := os.Remove(marker); err != nil {
			t.Fatal(err)
		}
	}
	check(true, "")
}
