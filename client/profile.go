package main

import (
	"crypto/rand"
	"crypto/sha256"
	"encoding/base64"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net"
	"net/http"
	"net/url"
	"os"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
	"time"
)

const maxTabs = 64

type link struct {
	Icon    string `json:"icon,omitempty"`
	Section int    `json:"section,omitempty"`
	Name    string `json:"name"`
	Path    string `json:"path"`
}
type settings struct {
	IncludeViews bool   `json:"includeViews,omitempty"`
	Schema       int    `json:"schema"`
	Origin       string `json:"origin"`
	AllowHTTP    bool   `json:"allow_http"`
	Mode         string `json:"mode"`
	Path         string `json:"path"`
	Tabs         []link `json:"tabs"`
	First        int    `json:"first"`
	Key          string `json:"key"`
	Warnings     *bool  `json:"warning,omitempty"`
}
type credential struct{ Origin, Client, Refresh string }

var invalid = errors.New("invalid reader profile")
var keyPattern = regexp.MustCompile("^[a-zA-Z0-9_-]{32}$")
var hostPattern = regexp.MustCompile("^[a-z0-9.-]+$")
var active settings // immutable from process startup
func validOrigin(origin string, allowLAN bool) bool {
	u, err := url.Parse(origin)
	if err != nil || len(origin) > 180 || u.Opaque != "" || u.User != nil || u.Hostname() == "" || strings.ContainsAny(origin, "\\ \t\r\n%") || origin != u.Scheme+"://"+u.Host || u.Host != strings.ToLower(u.Host) || strings.HasSuffix(u.Host, ":") {
		return false
	}
	if u.Port() != "" {
		n, e := strconv.Atoi(u.Port())
		if e != nil || n < 1 || n > 65535 || strconv.Itoa(n) != u.Port() || u.Scheme == "https" && n == 443 || u.Scheme == "http" && n == 80 {
			return false
		}
	}
	name := u.Hostname()
	ip := net.ParseIP(name)
	if ip == nil && (!hostPattern.MatchString(name) || strings.Contains(name, "..") || strings.HasPrefix(name, ".")) {
		return false
	}
	return u.Scheme == "https" || u.Scheme == "http" && allowLAN && (ip.IsPrivate() || ip.IsLoopback() || strings.HasSuffix(name, ".local"))
}
func validView(path string) bool {
	if len(path) > 512 || !strings.HasPrefix(path, "/") || strings.HasPrefix(path, "//") || strings.ContainsAny(path, "\\ \r\n\t") {
		return false
	}
	u, e := url.Parse(path)
	if e != nil || u.IsAbs() || u.Host != "" || u.String() != path || u.ForceQuery || strings.ContainsAny(u.Path, "\\\r\n\t%") || strings.HasPrefix(u.Path, "//") {
		return false
	}
	for _, part := range strings.Split(u.Path, "/") {
		if part == ".." || part == "." {
			return false
		}
	}
	switch strings.Split(strings.TrimPrefix(u.Path, "/"), "/")[0] {
	case "api", "auth", "local", "static":
		return false
	}
	q, e := url.ParseQuery(u.RawQuery)
	if e != nil {
		return false
	}
	for k := range q {
		switch strings.ToLower(k) {
		case "external_auth", "access_token", "token", "refresh_token", "authsig", "password", "code":
			return false
		}
	}
	return true
}
func (s settings) private() bool { return s.Mode == "private" }
func (s settings) count() int {
	switch s.Mode {
	case "custom":
		return len(s.Tabs)
	case "standard":
		return 1
	}
	return 3
}
func (s settings) valid() bool {
	if s.Schema != 1 || !validOrigin(s.Origin, s.AllowHTTP) || !validView(s.Path) || s.First < 0 || s.First >= s.count() {
		return false
	}
	switch s.Mode {
	case "standard", "private":
		return true
	case "custom":
		if len(s.Tabs) > maxTabs {
			return false
		}
		seen := map[string]bool{}
		for i, item := range s.Tabs {
			switch item.Icon {
			case "", "home", "floor-plan", "scenes", "car", "light", "energy", "climate", "grid", "sun", "moon", "link", "none":
			default:
				return false
			}
			key := fmt.Sprintf("%d:%s", item.Section, s.url(i))
			if strings.TrimSpace(item.Name) == "" || len([]rune(item.Name)) > 30 || !validView(item.Path) || item.Section < 0 || item.Section > 3 || seen[key] {
				return false
			}
			seen[key] = true
		}
		return true
	}
	return false
}
func (s settings) section(tab int) int {
	if s.private() {
		return tab + 1
	}
	if s.Mode == "custom" && tab >= 0 && tab < len(s.Tabs) {
		return s.Tabs[tab].Section
	}
	return 0
}
func (s settings) urlFor(path string, tab int) string {
	u, err := url.Parse(s.Origin + path)
	if err != nil {
		return ""
	}
	q := u.Query()
	q.Set("external_auth", "1")
	if s.section(tab) > 0 {
		q.Set("reader", "1")
	}
	u.RawQuery = q.Encode()
	return u.String()
}
func (s settings) url(tab int) string {
	if tab < 0 || tab >= s.count() {
		return ""
	}
	if s.Mode == "custom" {
		return s.urlFor(s.Tabs[tab].Path, tab)
	}
	return s.urlFor(s.Path, tab)
}

// A migrated installation keeps the original component namespace on its
// three-section dashboard. Never inject an unchecked name into a selector.
var previousCard = regexp.MustCompile(`^[0-9a-f]{64}  lib([a-z][a-z0-9]{0,31})-runtime-v2\.so$`)

func cardPrefix(root string) string {
	raw, err := readSmall(filepath.Join(root, "queued.sha256"))
	if err == nil {
		if match := previousCard.FindStringSubmatch(strings.TrimSpace(string(raw))); match != nil {
			return match[1]
		}
	}
	return "kha"
}

func (s settings) script() string {
	var views []string
	var sections []int
	for i := 0; i < s.count(); i++ {
		views = append(views, s.url(i))
		sections = append(sections, s.section(i))
	}
	data, _ := json.Marshal(obj{"cardPrefix": cardPrefix(app), "origin": s.Origin, "views": views, "sections": sections, "includeViews": s.Mode == "custom" && s.IncludeViews, "private": s.private(), "warning": s.Warnings == nil || *s.Warnings})
	return string(data)
}
func readSmall(path string) ([]byte, error) {
	f, e := os.Open(path)
	if e != nil {
		return nil, e
	}
	defer f.Close()
	b, e := io.ReadAll(io.LimitReader(f, 65537))
	if e != nil || len(b) > 65536 {
		return nil, invalid
	}
	return b, nil
}
func saveJSON(path string, value any) error {
	data, e := json.Marshal(value)
	if e != nil {
		return e
	}
	f, e := os.CreateTemp(filepath.Dir(path), ".pending-*")
	if e != nil {
		return e
	}
	defer os.Remove(f.Name())
	if _, e = f.Write(data); e == nil {
		e = f.Sync()
	}
	c := f.Close()
	if e != nil {
		return e
	}
	if c != nil {
		return c
	}
	return os.Rename(f.Name(), path)
}
func loadProfile(root string) (settings, error) {
	var s settings
	b, e := readSmall(filepath.Join(root, "profile.json"))
	if e != nil || json.Unmarshal(b, &s) != nil || s.Schema != 1 {
		return settings{}, invalid
	}
	return s, nil
}
func webClient() *http.Client {
	return &http.Client{Timeout: 10 * time.Second, Transport: &http.Transport{}, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}
}
func (s settings) account(root string) (grant, error) {
	g := grant{origin: s.Origin, client: webClient()}
	if !validOrigin(s.Origin, s.AllowHTTP) {
		return grant{}, invalid
	}
	if s.Key == "legacy" {
		origin, err := readSmall(filepath.Join(root, "legacy-origin"))
		if err != nil || string(origin) != s.Origin {
			return grant{}, invalid
		}
		g.file = filepath.Join(root, "../ha-profile/.clara-grant")
		g.id = s.Origin + "/kobo-clara"
	} else {
		if !keyPattern.MatchString(s.Key) {
			return grant{}, invalid
		}
		g.id = s.Origin + "/kobo-home-assistant"
		g.file = filepath.Join(root, "session-"+s.Key)
		g.envelope = true
	}
	return g, nil
}
func (g *grant) secret() (string, error) {
	b, e := readSmall(g.file)
	if e != nil || len(b) == 0 {
		return "", invalid
	}
	if !g.envelope {
		return string(b), nil
	}
	var c credential
	if json.Unmarshal(b, &c) != nil || c.Origin != g.origin || c.Client != g.id || c.Refresh == "" {
		return "", invalid
	}
	return c.Refresh, nil
}
func randomID(size int) (string, error) {
	b := make([]byte, size)
	if _, e := rand.Read(b); e != nil {
		return "", e
	}
	return base64.RawURLEncoding.EncodeToString(b), nil
}

type login struct {
	origin, id, callback, state, verifier string
	lan                                   bool
}

func begin(origin string, lan bool) (login, error) {
	if !validOrigin(origin, lan) {
		return login{}, invalid
	}
	state, e := randomID(24)
	if e != nil {
		return login{}, e
	}
	verifier, e := randomID(48)
	if e != nil {
		return login{}, e
	}
	return login{origin, origin + "/kobo-home-assistant", origin + "/kobo-home-assistant/callback", state, verifier, lan}, nil
}
func (l login) url() string {
	sum := sha256.Sum256([]byte(l.verifier))
	return l.origin + "/auth/authorize?" + url.Values{"client_id": {l.id}, "redirect_uri": {l.callback}, "state": {l.state}, "response_type": {"code"}, "code_challenge_method": {"S256"}, "code_challenge": {base64.RawURLEncoding.EncodeToString(sum[:])}}.Encode()
}
func (l login) exchange(addr string, client *http.Client) (credential, error) {
	u, e := url.Parse(addr)
	if e != nil || u.User != nil || u.Fragment != "" || u.Scheme+"://"+u.Host+u.EscapedPath() != l.callback {
		return credential{}, invalid
	}
	q, e := url.ParseQuery(u.RawQuery)
	if e != nil || len(q["state"]) != 1 || q.Get("state") != l.state || len(q["code"]) != 1 || q.Get("code") == "" || q.Has("error") {
		return credential{}, invalid
	}
	res, e := client.PostForm(l.origin+"/auth/token", url.Values{"grant_type": {"authorization_code"}, "client_id": {l.id}, "code": {q.Get("code")}, "code_verifier": {l.verifier}, "redirect_uri": {l.callback}})
	if e != nil {
		return credential{}, invalid
	}
	defer res.Body.Close()
	var data struct {
		Refresh string `json:"refresh_token"`
	}
	if res.StatusCode != 200 || json.NewDecoder(io.LimitReader(res.Body, 32768)).Decode(&data) != nil || data.Refresh == "" {
		return credential{}, invalid
	}
	return credential{l.origin, l.id, data.Refresh}, nil
}
func (l login) commit(root string, c credential) error {
	if c.Origin != l.origin || c.Client != l.id || len(c.Refresh) == 0 || len(c.Refresh) > 16384 {
		return invalid
	}
	key, e := randomID(24)
	if e != nil {
		return e
	}
	path := filepath.Join(root, "session-"+key)
	if e = saveJSON(path, c); e != nil {
		return e
	}
	// Keep the existing account and choices until a completed authorization.
	cfg := map[string]any{}
	raw, err := readSmall(filepath.Join(root, "profile.json"))
	if !os.IsNotExist(err) && (err != nil || len(raw) == 0 || (json.Unmarshal(raw, &cfg) != nil || cfg == nil || cfg["schema"] != float64(1))) {
		os.Remove(path)
		return invalid
	}
	oldKey, _ := cfg["key"].(string)
	if cfg["origin"] != l.origin {
		delete(cfg, "reader")
		delete(cfg, "includeViews")
		delete(cfg, "reader_path")
		cfg["mode"] = "standard"
		cfg["path"] = "/"
		cfg["first"] = 0
		cfg["tabs"] = []link{}
		cfg["account"] = "Home Assistant"
	}
	cfg["schema"] = 1
	cfg["origin"] = l.origin
	cfg["key"] = key
	cfg["allow_http"] = l.lan
	if e = saveJSON(filepath.Join(root, "profile.json"), cfg); e != nil {
		os.Remove(path)
		return e
	}
	if oldKey != key && keyPattern.MatchString(oldKey) {
		os.Remove(filepath.Join(root, "session-"+oldKey))
	}
	return nil
}
func probe(origin string, lan bool, client *http.Client) bool {
	if !validOrigin(origin, lan) {
		return false
	}
	res, e := client.Get(origin + "/api/")
	if e != nil {
		return false
	}
	defer res.Body.Close()
	if res.StatusCode == 401 {
		return true
	}
	return res.StatusCode == 200 && strings.Contains(res.Header.Get("Content-Type"), "application/json")
}
func utility(args []string) {
	if guardReason() != "" {
		return
	}
	if len(args) == 3 && args[0] == "probe" && probe(args[1], args[2] == "lan", webClient()) {
		fmt.Println("reachable")
	}
	if len(args) == 1 && args[0] == "revoke" {
		s, e := loadProfile(app)
		if e != nil {
			return
		}
		g, e := s.account(app)
		if e != nil {
			return
		}
		if _, ok := g.request(true, true); ok {
			fmt.Println("revoked")
		}
	}
}
