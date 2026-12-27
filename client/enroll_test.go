package main

import (
	"bytes"
	"fmt"
	"io"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

// The only live endpoint is a temporary loopback server with a fictional account.
// Exercise both browser redirects and the companion's real code exchange.
func TestBrowserSignIn(t *testing.T) {
	root := t.TempDir()
	marker := filepath.Join(root, "isolated")
	if err := os.WriteFile(marker, []byte("1"), 0600); err != nil {
		t.Fatal(err)
	}
	pageReady := make(chan struct{}, 1)
	mock := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		switch r.URL.Path {
		case "/auth/authorize":
			w.Header().Set("Content-Type", "text/html")
			fmt.Fprint(w, `<input type="password" autofocus><script>
   const field=document.querySelector('input');
   field.focus();
   if(!window.externalApp)field.oninput=()=>{
      if(field.value==='abc'){
        const query=new URL(location.href).searchParams;
        location.href=query.get('redirect_uri')+'?code=sample-code&state='+query.get('state');
      }
   };
   fetch('/fixture-ready');
   </script>`)
		case "/fixture-ready":
			select {
			case pageReady <- struct{}{}:
			default:
			}
			w.WriteHeader(http.StatusNoContent)
		case "/auth/token":
			if r.FormValue("code") != "sample-code" {
				t.Error("wrong code")
			}
			fmt.Fprint(w, `{"refresh_token":"sample-refresh"}`)
		case "/kobo-home-assistant/callback":
			t.Error("callback reached server")
		default:
			w.WriteHeader(404)
		}
	}))
	defer mock.Close()
	auth, e := begin(mock.URL, true)
	if e != nil {
		t.Fatal(e)
	}
	desktopPipe(t, func(b *bridge) {
		var log bytes.Buffer
		b.began = time.Now()
		b.report = &log
		r, w := io.Pipe()
		defer r.Close()
		defer w.Close()
		done := make(chan struct{})
		stop := make(chan struct{})
		defer close(stop)
		go func() {
			defer close(done)
			if _, err := fmt.Fprintln(w, "resume 1 0"); err != nil {
				return
			}
			// Cold Chrome startup on CI can take longer than the entire
			// input budget. Wait for the mock page to install its handler.
			select {
			case <-pageReady:
			case <-stop:
				return
			}
			for i := 0; i < 150; i++ {
				select {
				case <-stop:
					return
				case <-time.After(50 * time.Millisecond):
				}
				if _, err := fmt.Fprint(w, "key Backspace\nkey Backspace\nkey Backspace\nkey a\nkey b\nkey c\n"); err != nil {
					return
				}
			}
		}()
		if result := runEnrollment(b, auth, done, root, marker, r, func() string { return "" }); result != "closed" {
			t.Fatal("sign-in failed", result)
		}
		if strings.Contains(log.String(), "sample-") {
			t.Fatal("logged credential")
		}
		cfg, e := loadProfile(root)
		if e != nil || !cfg.valid() {
			t.Fatal("missing profile")
		}
		g, e := cfg.account(root)
		if e != nil {
			t.Fatal(e)
		}
		if secret, e := g.secret(); e != nil || secret != "sample-refresh" {
			t.Fatal("session not saved")
		}
	})
}
