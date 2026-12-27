package main

import (
	"bytes"
	"strings"
	"testing"
	"time"
)

func TestSectionMappingAndViews(t *testing.T) {
	prior := active
	defer func() { active = prior }()
	active = settings{Schema: 1, Origin: "https://house.test", Mode: "custom", Path: "/", IncludeViews: true, Tabs: []link{
		{Name: "Third", Path: "/dashboard/house", Section: 3, Icon: "car"},
		{Name: "First", Path: "/dashboard/house", Section: 1},
		{Name: "Another", Path: "/dashboard/lights"},
	}}
	if !active.valid() || active.url(0) != active.url(1) || !strings.Contains(active.url(0), "reader=1") || strings.Contains(active.url(2), "reader=1") {
		t.Fatal("incorrect document mapping")
	}
	var commands bytes.Buffer
	r := control{awake: true, dashboard: true, live: true, attached: true, tab: 0, epoch: 1, b: &bridge{out: &commands}}
	r.command("tab 1", time.Now())
	if !r.dashboard || !r.live || !strings.Contains(commands.String(), "clara-kiosk-tab") {
		t.Fatal("same page switched documents")
	}
	r.receiveViews("1:1:" + `[{"name":"Lights","path":"/dashboard/lights"},{"name":"A","path":"/dashboard/a"},
        {"name":"dup","path":"/dashboard/a"},{"name":"Other","path":"/other/a"},{"name":"No","path":"/dashboard/../auth"},
        {"name":"Remote","path":"https://other.test/dashboard/b"},{"name":"secret","path":"/dashboard/x?token=t"}]`)
	r.receiveViews("0:1:[]")
	if len(r.extras) != 1 || r.routes().url(3) != "https://house.test/dashboard/a?external_auth=1" || len(active.Tabs) != 3 {
		t.Fatal("wrong view scope")
	}
	r.receiveViews("1:1:[]")
	if len(r.extras) != 0 {
		t.Fatal("stale views")
	}
	active.Tabs[0].Section = 1
	if active.valid() {
		t.Fatal("duplicate section")
	}
	active.Tabs[0].Section = 4
	if active.valid() {
		t.Fatal("invalid section")
	}
}
