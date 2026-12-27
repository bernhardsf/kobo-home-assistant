// Companion app for a single dedicated KOBrowser child. Only an anonymous pipe
// connects the app to its own webview. Never attach to a running browser.
package main

import (
	"bufio"
	"bytes"
	_ "embed"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"os"
	"strings"
	"sync"
	"time"
)

type obj = map[string]any
type token struct {
	Access   string `json:"access_token"`
	Lifetime int    `json:"expires_in"`
}
type grant struct {
	origin, id string
	envelope   bool
	file       string
	client     *http.Client
	cached     token
	issued     time.Time
	wallIssue  time.Time
	reused     bool
}

func (g *grant) request(revoke, force bool) (token, bool) {
	// Linux monotonic time excludes suspend. A token ages on the server
	// throughout sleep. Never extend its lifetime if either clock changes.
	now := time.Now()
	g.reused = false
	if !force && !revoke && g.cached.Access != "" {
		elapsed := now.Sub(g.issued)
		wall := now.Round(0).Sub(g.wallIssue)
		age := max(elapsed, wall)
		remaining := g.cached.Lifetime - int(age/time.Second) - 1
		if wall >= 0 && elapsed >= 0 && remaining > 60 {
			temp := g.cached
			temp.Lifetime = remaining
			g.reused = true
			return temp, true
		}
	}
	// A failed forced refresh must not resurrect a rejected credential.
	g.cached = token{}
	raw, err := g.secret()
	if err != nil || len(raw) == 0 || len(raw) > 16384 {
		return token{}, false
	}
	data := url.Values{"client_id": {g.id}}
	if revoke {
		data.Set("action", "revoke")
		data.Set("token", raw)
	} else {
		data.Set("grant_type", "refresh_token")
		data.Set("refresh_token", raw)
	}
	endpoint := g.origin + "/auth/token"
	if revoke {
		endpoint = g.origin + "/auth/revoke"
		data = url.Values{"token": {raw}}
	}
	res, err := g.client.PostForm(endpoint, data)
	if revoke && err == nil && (res.StatusCode == 404 || res.StatusCode == 405) {
		res.Body.Close()
		res, err = g.client.PostForm(g.origin+"/auth/token", url.Values{"action": {"revoke"}, "token": {raw}})
	}
	if err != nil {
		return token{}, false
	}
	defer res.Body.Close()
	if res.StatusCode != 200 {
		return token{}, false
	}
	if revoke {
		return token{}, os.Remove(g.file) == nil
	}
	var t token
	if json.NewDecoder(io.LimitReader(res.Body, 32768)).Decode(&t) != nil || t.Access == "" || t.Lifetime < 1 {
		return token{}, false
	}
	g.cached = t
	g.issued, g.wallIssue = now, now.Round(0)
	return t, true
}

type msg struct {
	ID      int             `json:"id"`
	Method  string          `json:"method"`
	Session string          `json:"sessionId"`
	Error   json.RawMessage `json:"error"`
	Result  struct {
		Session string `json:"sessionId"`
		Targets []struct {
			ID   string `json:"targetId"`
			Type string `json:"type"`
			URL  string `json:"url"`
		} `json:"targetInfos"`
		Identifier string          `json:"identifier"`
		ErrorText  string          `json:"errorText"`
		Exception  json.RawMessage `json:"exceptionDetails"`
	} `json:"result"`
	Params struct {
		FrameID string `json:"frameId"`
		Request struct {
			URL string `json:"url"`
		} `json:"request"`
		RequestID string `json:"requestId"`
		Name      string `json:"name"`
		Payload   string `json:"payload"`
		Context   int    `json:"executionContextId"`
		Frame     struct {
			ID          string `json:"id"`
			URL         string `json:"url"`
			Parent      string `json:"parentId"`
			Unreachable string `json:"unreachableUrl"`
		} `json:"frame"`
	} `json:"params"`
}
type bridge struct {
	tools          readerRequests
	sendMu         sync.Mutex
	updates        chan string
	began          time.Time
	in             *bufio.Reader
	out            io.Writer
	report         io.Writer
	seq            int
	session, nonce string
	grant          grant
}

func (b *bridge) note(s string) {
	if b.report != nil {
		fmt.Fprintln(b.report, "trace", time.Since(b.began).Round(time.Millisecond), s)
	}
}
func (b *bridge) send(method string, params obj) int {
	b.sendMu.Lock()
	defer b.sendMu.Unlock()
	b.seq++
	cmd := obj{"id": b.seq, "method": method, "params": params}
	if b.session != "" {
		cmd["sessionId"] = b.session
	}
	data, _ := json.Marshal(cmd)
	if _, err := b.out.Write(append(data, 0)); err != nil {
		return -1
	}
	return b.seq
}
func (b *bridge) next() (msg, error) {
	for {
		data, e := b.in.ReadBytes(0)
		if e != nil {
			return msg{}, e
		}
		if !bytes.Contains(data, []byte(`"id"`)) && !bytes.Contains(data, []byte("Runtime.bindingCalled")) &&
			!bytes.Contains(data, []byte("Inspector.targetCrashed")) && !bytes.Contains(data, []byte("Runtime.exceptionThrown")) && !bytes.Contains(data, []byte("Fetch.requestPaused")) {
			continue
		}
		var m msg
		if json.Unmarshal(data[:len(data)-1], &m) == nil {
			return m, nil
		}
	}
}
func (b *bridge) call(method string, params obj) (msg, error) {
	n := b.send(method, params)
	if n < 0 {
		return msg{}, io.EOF
	}
	for {
		m, e := b.next()
		if e != nil {
			return msg{}, e
		}
		if m.ID == n {
			if m.Error != nil || m.Result.Exception != nil || m.Result.ErrorText != "" {
				return m, errors.New("command failed")
			}
			return m, nil
		}
	}
}

// Restrict the companion API to the Home Assistant top-level document.
// No generic eval, arbitrary callbacks, or refresh credentials in the page.
//
//go:embed setup.js
var setup string

func (b *bridge) attach() error {
	var page string
	for i := 0; i < 50 && page == ""; i++ {
		m, e := b.call("Target.getTargets", obj{})
		if e != nil {
			return e
		}
		for _, p := range m.Result.Targets {
			if p.Type == "page" && p.URL == "about:blank" {
				page = p.ID
				break
			}
		}
		if page == "" {
			time.Sleep(200 * time.Millisecond)
		}
	}
	if page == "" {
		b.note("no startup page")
		return errors.New("no page")
	}
	m, e := b.call("Target.attachToTarget", obj{"targetId": page, "flatten": true})
	if e != nil {
		return e
	}
	b.session = m.Result.Session
	if b.session == "" {
		return errors.New("no session")
	}
	b.note("private browser connected")
	for _, v := range []string{"Page.enable", "Runtime.enable"} {
		if _, e = b.call(v, obj{}); e != nil {
			return e
		}
	}
	if _, e = b.call("Runtime.addBinding", obj{"name": "claraAppRequest"}); e != nil {
		return e
	}
	return nil
}

func (b *bridge) source(config string) string {
	js := string(bytes.ReplaceAll(bytes.ReplaceAll([]byte(setup), []byte("CLARA_INITIAL_LANGUAGE"), []byte(savedLanguage(profile))), []byte("NONCE"), []byte(b.nonce)))
	return strings.Replace(js, "PROFILE_CONFIG", config, 1)
}
func (b *bridge) init() error {
	if e := b.attach(); e != nil {
		return e
	}
	js := b.source(active.script())
	if _, e := b.call("Page.addScriptToEvaluateOnNewDocument", obj{"source": js}); e != nil {
		return e
	}
	b.note("companion interface installed")
	return nil
}
func (b *bridge) event(m msg) {
	if m.Session == b.session {
		if m.Result.Identifier != "" {
			b.updates <- "script " + m.Result.Identifier
			return
		}
		if m.Result.ErrorText != "" {
			switch m.Result.ErrorText {
			case "net::ERR_INTERNET_DISCONNECTED", "net::ERR_ADDRESS_UNREACHABLE", "net::ERR_NETWORK_CHANGED", "net::ERR_CONNECTION_REFUSED", "net::ERR_TIMED_OUT", "net::ERR_ABORTED", "net::ERR_CONNECTION_TIMED_OUT":
				b.note("navigation " + m.Result.ErrorText)
			default:
				b.note("navigation failed")
			}
			b.updates <- "navigation-failed"
		}
		switch m.Method {
		case "Page.frameNavigated":
			f := m.Params.Frame
			if f.Parent == "" {
				switch {
				case f.Unreachable != "":
					b.note("browser error page")
				case strings.HasPrefix(f.URL, active.Origin+"/"):
					b.note("dashboard URL committed")
				case f.URL == "about:blank":
					b.note("blank page")
				default:
					b.note("unexpected page")
				}
			}
		case "Inspector.targetCrashed":
			b.updates <- "renderer"
			return
		case "Runtime.exceptionThrown":
			b.note("script exception")
		}
	}
	if m.Error != nil {
		b.note("child API error")
	}
	if m.Result.Exception != nil {
		b.note("page callback error")
	}
	if m.Session != b.session || m.Method != "Runtime.bindingCalled" || m.Params.Name != "claraAppRequest" || m.Params.Context <= 0 {
		return
	}
	payload := m.Params.Payload
	b.tools.accept(m.Params.Context, b.nonce, payload)
	if b.tools.context == m.Params.Context {
		var n uint64
		var tab int
		if _, err := fmt.Sscanf(payload, b.nonce+":online:%d:%d", &n, &tab); err == nil && tab >= 0 && (tab < active.count() || active.Mode == "custom" && active.IncludeViews && tab < active.count()+maxTabs) && payload == fmt.Sprintf("%s:online:%d:%d", b.nonce, n, tab) {
			b.updates <- fmt.Sprintf("online %d %d", n, tab)
			return
		}
		if raw, ok := strings.CutPrefix(payload, b.nonce+":views:"); ok && active.Mode == "custom" && active.IncludeViews && len(raw) <= 65536 {
			b.updates <- "views " + raw
			return
		}
		if raw, ok := strings.CutPrefix(payload, b.nonce+":power:"); ok && validPower(raw) {
			b.updates <- "power-set " + raw
			return
		}
		if raw, ok := strings.CutPrefix(payload, b.nonce+":sleep:"); ok && sleepDelay(raw) >= 0 {
			b.updates <- "sleep-set " + raw
			return
		}
		// Only these fixed labels can enter the reader's session log.
		switch payload {
		case b.nonce + ":wake-auth-rejected":
			b.note("wake auth rejected")
			return
		case b.nonce + ":wake-socket-retry":
			b.note("wake-socket-retry")
			return
		case b.nonce + ":socket-down", b.nonce + ":network-down":
			b.note(payload[len(b.nonce)+1:])
			b.updates <- "offline"
			return
		case b.nonce + ":socket-ready", b.nonce + ":network-ready":
			b.note(payload[len(b.nonce)+1:])
			b.updates <- "link-ready"
			return
		}
	}
	switch payload {
	case b.nonce + ":ready":
		b.note("dashboard document ready")
		b.tools.context = 0
		b.updates <- "loading"
		return
	case b.nonce + ":connected":
		b.note("Home Assistant connected")
		b.updates <- "signed-in"
		return
	case b.nonce + ":main":
		b.note("main layout loaded")
		return
	case b.nonce + ":loading":
		b.note("still loading")
		return
	case b.nonce + ":dashboard":
		b.tools.context = m.Params.Context
		b.note("Kobo dashboard loaded")
		b.updates <- "dashboard"
		return
	case b.nonce + ":failed":
		b.note("dashboard connection failed")
		b.updates <- "unavailable"
		return
	case b.nonce + ":get", b.nonce + ":force", b.nonce + ":revoke":
	default:
		return
	}
	revoke := payload == b.nonce+":revoke"
	t, ok := b.grant.request(revoke, payload == b.nonce+":force")
	callback := "window.externalAuthSetToken(false,'Sign-in unavailable')"
	if revoke {
		if ok {
			callback = "window.externalAuthRevokeToken(true)"
			b.updates <- "signed-out"
		} else {
			callback = "window.externalAuthRevokeToken(false)"
		}
	} else if ok {
		j, _ := json.Marshal(t)
		callback = "window.externalAuthSetToken(true," + string(j) + ")"
		if b.grant.reused {
			b.note("cached session reused")
		} else {
			b.note("session refreshed")
		}
	} else {
		b.note("session request unavailable")
		b.updates <- "unavailable"
	}
	exp := `if(window===top && location.origin===` + jsString(active.Origin) + ` && window.externalApp){ ` + callback + `; }`
	b.send("Runtime.evaluate", obj{"contextId": m.Params.Context, "expression": exp, "returnByValue": false, "silent": true})
}

func jsString(v string) string { b, _ := json.Marshal(v); return string(b) }
