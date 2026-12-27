package main

import (
	"crypto/sha256"
	"encoding/base64"
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"net/url"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestReaderProfile(t *testing.T) {
	for _, origin := range []string{"http://public.test", "https://user@home.test", "https://house.test/path", "https://x:123456", "https://x#name"} {
		if validOrigin(origin, true) {
			t.Fatal(origin)
		}
	}
	if validOrigin("http://house.local", false) || !validOrigin("http://house.local", true) {
		t.Fatal("LAN choice")
	}
	for _, p := range []string{"///outside", "/api/states", "/auth/token", "/a/../b", "/%2e%2e/b", "/x?token=bad", "/x?external_auth=0", "/%2foutside", "https://elsewhere/"} {
		if validView(p) {
			t.Fatal(p)
		}
	}
	s := settings{Schema: 1, Origin: "https://house.test", Path: "/home", Mode: "custom"}
	if s.valid() {
		t.Fatal("empty navigation")
	}
	for i := 0; i < 65; i++ {
		s.Tabs = append(s.Tabs, link{Name: "View", Path: fmt.Sprintf("/room/%d?layout=compact#lights", i)})
		if s.valid() != (i < 64) {
			t.Fatal("capacity", i)
		}
	}
	s.Tabs = s.Tabs[:5]
	s.First = 4
	if s.url(4) != "https://house.test/room/4?external_auth=1&layout=compact#lights" || s.url(5) != "" {
		t.Fatal("route")
	}
	s.Tabs[3] = s.Tabs[2]
	if s.valid() {
		t.Fatal("duplicate")
	}
	s.Mode = "private"
	s.First = 2
	if !s.valid() || s.url(2) != "https://house.test/home?external_auth=1&reader=1" {
		t.Fatal("private")
	}
}

func TestEnrollment(t *testing.T) {
	root := t.TempDir()
	var auth login
	mock := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("Content-Type", "application/json")
		switch r.URL.Path {
		case "/api/":
			w.WriteHeader(401)
			return
		case "/auth/token":
			if r.FormValue("client_id") != auth.id {
				t.Error("client")
			}
			switch r.FormValue("grant_type") {
			case "authorization_code":
				if r.FormValue("code_verifier") != auth.verifier || r.FormValue("code") != "sample" || r.FormValue("redirect_uri") != auth.callback {
					t.Error("exchange")
				}
				fmt.Fprint(w, `{"refresh_token":"fixture-only"}`)
				return
			case "refresh_token":
				if r.FormValue("refresh_token") != "fixture-only" {
					t.Error("refresh")
				}
				fmt.Fprint(w, `{"access_token":"sample-access","expires_in":120}`)
				return
			}
		case "/auth/revoke":
			if r.FormValue("token") == "fixture-only" {
				w.WriteHeader(200)
				return
			}
		}
		t.Error("unexpected request")
		w.WriteHeader(400)
	}))
	defer mock.Close()
	var e error
	auth, e = begin(mock.URL, true)
	if e != nil || !probe(mock.URL, true, webClient()) {
		t.Fatal("probe")
	}
	u, _ := url.Parse(auth.url())
	sum := sha256.Sum256([]byte(auth.verifier))
	if u.Query().Get("code_challenge") != base64.RawURLEncoding.EncodeToString(sum[:]) || u.Query().Get("code_challenge_method") != "S256" {
		t.Fatal("challenge")
	}
	good := auth.callback + "?code=sample&state=" + auth.state
	for _, bad := range []string{good + "x", good + "&state=again", good + "&error=denied", strings.Replace(good, mock.URL, "https://elsewhere.test", 1)} {
		if _, e = auth.exchange(bad, webClient()); e == nil {
			t.Fatal("invalid redirect accepted")
		}
	}
	c, e := auth.exchange(good, webClient())
	if e != nil {
		t.Fatal(e)
	}
	path := filepath.Join(root, "profile.json")
	if saveJSON(path, obj{"schema": 7}) != nil || auth.commit(root, c) == nil {
		t.Fatal("unsupported schema")
	}
	if saveJSON(path, obj{"schema": 1, "origin": "https://old.test", "reader": true, "reader_path": "/old", "tabs": []link{{Name: "a", Path: "/old"}}, "boot": true}) != nil || auth.commit(root, c) != nil {
		t.Fatal("switch")
	}
	raw, _ := os.ReadFile(path)
	var cfg map[string]any
	if json.Unmarshal(raw, &cfg) != nil || cfg["reader"] != nil || cfg["reader_path"] != nil || cfg["boot"] != true || strings.Contains(string(raw), c.Refresh) {
		t.Fatal("profile")
	}
	s, e := loadProfile(root)
	if e != nil || !s.valid() || s.Path != "/" || s.Mode != "standard" || len(s.Tabs) != 0 {
		t.Fatal("settings")
	}
	g, e := s.account(root)
	if e != nil {
		t.Fatal(e)
	}
	same := s
	same.Origin = "https://other.test"
	wrong, _ := same.account(root)
	if _, err := wrong.secret(); err == nil {
		t.Fatal("credential crossed servers")
	}
	same.Key = "legacy"
	if os.WriteFile(filepath.Join(root, "legacy-origin"), []byte(mock.URL), 0600) != nil {
		t.Fatal("marker")
	}
	if _, err := same.account(root); err == nil {
		t.Fatal("legacy crossed servers")
	}
	if auth.commit(root, c) != nil {
		t.Fatal("replacement")
	}
	if _, err := g.secret(); err == nil {
		t.Fatal("obsolete session file")
	}
	s, _ = loadProfile(root)
	g, _ = s.account(root)
	if v, ok := g.request(false, false); !ok || v.Access != "sample-access" {
		t.Fatal("grant")
	}
	if _, ok := g.request(true, true); !ok {
		t.Fatal("revocation")
	}
	if _, err := g.secret(); err == nil {
		t.Fatal("signed out")
	}
}

func TestCardPrefix(t *testing.T) {
	root := t.TempDir()
	hash := strings.Repeat("a", 64)
	for line, want := range map[string]string{
		hash:                                "kha",
		hash + "  libsample-runtime-v2.so":  "sample",
		hash + "  libbad,tag-runtime-v2.so": "kha",
		"bad  libother-runtime-v2.so":       "kha",
	} {
		if err := os.WriteFile(filepath.Join(root, "queued.sha256"), []byte(line+"\n"), 0600); err != nil {
			t.Fatal(err)
		}
		if got := cardPrefix(root); got != want {
			t.Fatalf("got %q, want %q", got, want)
		}
	}
}
