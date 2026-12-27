"""Exercise the design in desktop Chrome with networking disabled. No Kobo is needed."""
from pathlib import Path
import os
import json
import tempfile
from preview import generate
from playwright.sync_api import sync_playwright, expect

ROOT = Path(__file__).resolve().parent
PREVIEW = os.environ.get("KOBO_DESIGN_PREVIEW")
issues = []
screens = set()

def check(name=""):
    result = page.locator("#page").evaluate("""e=> {
      const box=e.getBoundingClientRect();
      return [e.clientHeight, e.scrollHeight, e.scrollWidth,
        Array.from(e.querySelectorAll('button,select,input:not([hidden]),h2')).filter(el=>{
          const r=el.getBoundingClientRect()
          // Single-line URL fields can scroll internally while editing.
          const clipped=!el.matches('#tab-path,#path') && el.scrollWidth>el.clientWidth+1
          if(el.closest('.more-links'))return clipped
          return r.bottom>box.bottom+1||r.left<box.left-1||r.right>box.right+1||clipped
        }).map(n=>n.outerHTML.slice(0,90))]
    }""")
    state = page.evaluate("screen")
    screens.add(state)
    if result != [1354,1354,1072,[]]:
        issues.append((name or state, result))
    if PREVIEW and name:
        page.locator("#frame").screenshot(path=str(Path(PREVIEW)/(name+".png")))

def click(key,name=""):
    page.locator('[data-do="'+key+'"]').first.click()
    check(name)

def jump(key,name=""):
    page.locator('[data-jump="'+key+'"]').first.click()
    check(name)

def load_tabs(data):
    with page.expect_file_chooser() as chooser:
        page.click('[data-do=import-tabs]')
    chooser.value.set_files({"name":"tabs.json","mimeType":"application/json",
        "buffer":data if isinstance(data,bytes) else json.dumps(data).encode()})
    expect(page.locator("#tab-file")).to_have_value("")
    check()

def wifi():
    page.locator("#wifi").click()
    check()

with sync_playwright() as driver:
    browser=driver.chromium.launch(executable_path=os.environ.get("CHROME"),headless=True,chromium_sandbox=True)
    ctx=browser.new_context(viewport={"width":1240,"height":900},offline=True,service_workers="block")
    page=ctx.new_page()
    page.set_default_timeout(2000)
    page.on("pageerror",lambda err:issues.append(str(err)))
    page.on("request",lambda req:issues.append(req.url) if not req.url.startswith("blob:null/") and req.url.split("#")[0].split("?")[0]!=url else None)
    url=(ROOT/"index.html").as_uri()
    page.goto(url)
    check("first")
    assert page.locator("#frame").evaluate("e=>getComputedStyle(e).borderRadius")=="0px"
    assert page.locator("#screen .btn").first.evaluate("e=>getComputedStyle(e).borderRadius")=="4px"
    assert not page.locator('input[type=password]').count()
    page.locator("#server").click()
    click("connect")
    click("test")
    assert "unavailable" in page.locator("#testresult").inner_text()
    assert page.locator('[data-do=signin]').is_disabled()
    page.locator("#server").click()
    click("welcome")
    click("connect","link")
    assert page.locator('[data-do=signin]').is_disabled()
    for addr in ['bad url','ftp://example.test','https://user@example.test','https://example.test/?value=3']:
        page.fill("#address",addr)
        click("test")
        assert page.locator('[data-do=signin]').is_disabled()
    page.fill("#address","http://homeassistant.local:8123")
    click("test","local-http")
    assert "unencrypted" in page.locator("#http").inner_text()
    wifi()
    assert page.locator('[data-do=test]').is_disabled()
    wifi()
    page.fill("#address","https://homeassistant.local:8123")
    click("test","link-tested")
    click("signin","approval")
    click("mfa","verification")
    click("authorise","standard")
    page.fill("#path","//other.test/home")
    click("save-dash")
    assert page.locator("#dasherror").inner_text()
    page.fill("#path","/dashboard-home/overview")
    click("preview-links","standard-destination")
    assert not page.locator(".picker.views").count()
    click("leave-demo")
    click("mode/Custom tabs","empty-tabs")
    assert not page.locator(".custom-label").count()
    assert page.locator("[data-do=save-dash]").is_disabled()
    assert page.locator("[data-do=export-tabs]").is_disabled()
    click("add-link")
    page.fill("#tab-name","Office")
    page.fill("#tab-path","/lovelace/office")
    page.select_option("#tab-icon","light")
    click("keep-link")
    assert page.locator(".custom-link svg").count()==1
    example=json.loads((ROOT/"tabs.example.json").read_text())
    for bad in [b"{", {"version":1,"tabs":[]}, dict(example,first=4),
                dict(example,tabs=example["tabs"]*2),dict(example,includeViews="false"),
                *[dict(example,tabs=[dict(example["tabs"][0],**change)]) for change in (
                    dict(path="https://other.example/home"),dict(path="/api/config"),dict(path="/home?access_token=secret"),
                    dict(icon="<script>"),dict(section=0),dict(name=""),dict(path="/%2fexample"))]]:
        load_tabs(bad)
        assert page.locator("#dasherror").inner_text()
        assert page.locator(".custom-label").inner_text()=="Office"
    load_tabs(example)
    assert not page.locator("#dasherror").inner_text()
    click("more-links","sample-views")
    assert page.locator(".menu-item").all_text_contents()==["Climate","Security","Garden","Night mode"]
    click("menu-page/1")
    click("preview-view/7")
    assert page.locator(".view-name").inner_text()=="Garage"
    assert page.locator(".custom-label").all_text_contents()==["Home","Lights","Garage"]
    click("more-links")
    assert page.locator(".menu-item").first.inner_text()=="Energy"
    click("goto-link/2")
    assert page.locator(".custom-label").all_text_contents()==["Home","Lights","Energy"]
    click("leave-demo")
    preset=dict(version=1,first=0,includeViews=False,tabs=[
        dict(name=name,path="/test-panel/home",section=i+1,icon=key)
        for i,(name,key) in enumerate([("Floor plan","floor-plan"),("Scenes","scenes"),("Tesla","car")])])
    load_tabs(preset)
    check("custom-tabs")
    assert page.locator(".custom-link svg").count()==3
    with page.expect_download() as f:
        click("export-tabs")
    assert json.loads(f.value.path().read_text())==preset
    click("preview-links")
    for i in range(3):
        click("goto-link/"+str(i))
        assert "/test-panel/home · Section "+str(i+1) in page.locator(".address").inner_text()
    click("leave-demo")
    click("edit-link/0","panel-tab")
    assert page.input_value("#tab-section")=="1"
    assert page.input_value("#tab-path")=="/test-panel/home"
    page.fill("#tab-name","Discard this")
    click("discard-link")
    assert page.locator(".custom-label").all_text_contents()==["Floor plan","Scenes","Tesla"]
    click("edit-link/1")
    assert page.input_value("#tab-path")=="/test-panel/home"
    click("discard-link")
    click("add-link","new-tab")
    click("keep-link")
    assert "name" in page.locator("#link-error").inner_text()
    page.fill("#tab-name","Studio")
    for bad in ["//wrong.test/path","https://homeassistant.local:9000/foo","https://user@homeassistant.local:8123/foo",
                "https://homeassistant.local:8123.other.test/","/\\other.test/foo","javascript:alert(1)","http://homeassistant.local:8123/foo"]:
        page.fill("#tab-path",bad)
        click("keep-link")
        assert page.locator("#link-error").inner_text()
    page.fill("#tab-path","https://homeassistant.local:8123/dashboard-studio/desk?view=1#lights")
    check("custom-url")
    click("keep-link","fourth-tab")
    assert page.locator(".overflow").is_visible()
    page.select_option("#first",label="Studio")
    click("more-links")
    click("edit-link/3")
    assert page.input_value("#tab-path")=="/dashboard-studio/desk?view=1#lights"
    page.fill("#tab-name","Scenes")
    click("keep-link")
    assert "different" in page.locator("#link-error").inner_text()
    page.fill("#tab-name","Studio & desk")
    page.select_option("#position","0")
    click("keep-link")
    assert page.input_value("#first")=="0"
    click("preview-links","link-target")
    assert "desk?view=1#lights" in page.locator(".wall").inner_text()
    click("goto-link/1","floor")
    assert page.locator(".view-name").inner_text()=="Floor plan"
    click("goto-link/2","scene-tab")
    assert page.locator(".view-name").inner_text()=="Scenes"
    click("more-links","extra-tabs")
    page.keyboard.press("Escape")
    assert page.locator(".more-links").is_hidden()
    click("more-links")
    assert page.locator(".view-name").inner_text()=="Scenes"
    click("goto-link/3","tesla-tab")
    assert page.locator(".view-name").inner_text()=="Tesla"
    assert page.locator(".more-links").is_hidden()
    assert page.locator(".custom-link[aria-pressed=true]").inner_text()=="Tesla"
    click("more-links")
    assert page.locator(".menu-item").first.inner_text()=="Scenes"
    click("goto-link/2")
    assert page.locator(".custom-label").all_text_contents()==["Studio & desk","Floor plan","Scenes"]
    click("leave-demo")
    click("edit-link/0")
    click("remove-link")
    page.select_option("#first",label="Scenes")
    click("save-dash","configured")
    page.locator("#server").click()
    check("no-server")
    assert page.locator('[data-do=open]').is_disabled()
    assert "Server unavailable" in page.locator("#page").inner_text()
    page.locator("#server").click()
    click("open","all-tabs")
    assert page.locator(".picker [aria-pressed=true]").inner_text()=="Scenes"
    for n in range(3):
        click("goto-link/"+str(n))
    click("leave-demo")
    click("settings")
    click("dashboard")
    click("edit-link/2")
    click("remove-link")
    click("edit-link/1")
    click("remove-link")
    click("edit-link/0")
    click("remove-link")
    assert page.locator("[data-do=preview-links]").is_disabled()
    click("cancel-dash")
    click("home")
    click("open")
    assert page.locator(".custom-link").count()==3
    wifi()
    assert page.locator('[data-do=open]').is_disabled()
    check("offline")
    click("demo","apartment")
    click("lamp/0")
    click("view/Scenes")
    click("scene/1")
    click("view/Climate")
    click("warm")
    click("view/Energy")
    click("leave-demo")
    click("settings","options")
    click("display")
    page.locator("#brightness").press("ArrowRight")
    click("settings")
    click("battery","battery")
    click("power-mode/Eco","eco")
    assert page.locator(".power-badge").inner_text()=="E"
    assert page.locator(".bar > svg + button .power-badge").count()==1
    click("toggle/boost")
    click("power-mode/Performance")
    assert page.locator("#timeout").input_value()=="30 seconds"
    click("power-mode/Balanced")
    click("toggle/boost")
    assert page.locator("#percent").inner_text()=="32%"
    click("battery-close")
    assert "Artwork" not in page.locator("#page").inner_text()
    for key in ["sleep","language","startup","system"]:
        click(key)
        if key=="sleep":
            assert "Kobo default" in page.locator("#page").inner_text()
            check("sleep")
            click("gallery","gallery-empty")
            image=page.locator(".bar").screenshot()
            with page.expect_file_chooser() as chooser:
                page.click("[data-do=art-add]")
            chooser.value.set_files([dict(name=f"Sample-{i}.png",mimeType="image/png",buffer=image) for i in range(7)])
            expect(page.locator("#gallery button")).to_have_count(1)
            click("art-page/0","gallery")
            assert page.locator("#gallery img").count()==6
            click("art-pick/1","gallery-selected")
            click("art-save")
            assert "Sample 1" in page.locator("#page").inner_text()
            click("gallery")
            assert page.locator('[data-do="art-pick/1"]').get_attribute("aria-pressed")=="true"
            click("art-mode/1")
            click("art-save")
            assert "Random" in page.locator("#page").inner_text()
            click("gallery")
            click("art-mode/0")
            click("art-save")
            assert "Kobo default" in page.locator("#page").inner_text()
        click("settings")
    click("home")
    click("power")
    click("off")
    click("reboot")
    wifi()
    click("settings")
    click("connect")
    page.fill("#address","https://second.example")
    assert page.locator('[data-do=signin]').is_disabled()
    click("test")
    click("signin")
    click("connect-return")
    click("settings")
    click("home")
    assert "second.example" not in page.locator("#page").inner_text()
    click("settings")
    click("connect")
    click("signout")
    click("revoke")
    assert page.evaluate("!s.server")
    jump("home")
    click("settings")
    click("dashboard")
    click("mode/Demo")
    click("save-dash")
    wifi()
    click("open")
    assert "Demo apartment" in page.locator("#page").inner_text()
    click("leave-demo")
    click("settings")
    click("system")
    click("clear")
    click("reset")
    click("kobo")
    click("home")
    for w,h in [(390,844),(820,768),(1440,900)]:
        page.set_viewport_size({"width":w,"height":h})
        for key in ["welcome","home","settings","connect","dashboard"]:
            jump(key)
            assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    page.locator("#zoom").click()
    assert page.locator("#screen").bounding_box()["width"]==1072
    assert page.locator("#screen").bounding_box()["height"]==1448
    assert page.evaluate("!document.querySelector('input[type=password]')")
    page.screenshot(path=str(Path(PREVIEW)/"full.png")) if PREVIEW else None
    # Exercise the shortcuts, overflow selection and maximum-width labels.
    page.goto(url+"#custom-tabs")
    page.reload()
    assert not page.locator(".custom-label").count()
    load_tabs(preset)
    assert page.locator(".custom-label").all_text_contents()==["Floor plan","Scenes","Tesla"]
    assert not page.locator(".overflow").count()
    for i in range(9):
        click("add-link")
        label="W"*23+str(i) if i==8 else "Living room lighting "+str(i)
        path="/lovelace/"+str(i)+"?filter="+"a"*480
        page.fill("#tab-name",label)
        page.fill("#tab-path",path)
        click("keep-link")
    page.select_option("#first",label=label)
    click("preview-links","many-tabs")
    assert page.locator(".view-name").inner_text()==label
    assert path in page.locator(".wall").inner_text()
    assert page.locator(".custom-link").count()==3
    assert page.locator(".views").evaluate("""el=>el.scrollWidth<=el.clientWidth+1 &&
      new Set([...el.children].map(b=>b.offsetTop)).size===1 &&
      [...el.children].every(b=>b.offsetWidth>=100 && b.offsetHeight>=100)""")
    assert page.locator(".custom-label").all_text_contents()==["Floor plan","Scenes",label]
    assert page.locator(".custom-label").last.evaluate("el=>getComputedStyle(el).fontSize==='27px' && el.scrollWidth>el.clientWidth")
    click("more-links")
    assert page.locator(".menu-item").first.inner_text()=="Tesla"
    click("menu-page/1")
    click("menu-page/2")
    assert "Page 3 of 3" in page.locator(".menu-nav").inner_text()
    assert page.locator(".menu-item").count()==1
    assert page.locator(".more-links").evaluate("e=>e.scrollHeight<=e.clientHeight && e.scrollWidth<=e.clientWidth && e.getBoundingClientRect().bottom<document.querySelector('#page').getBoundingClientRect().bottom")
    assert page.locator(".menu-item").first.get_attribute("data-do")=="goto-link/10"
    click("goto-link/10")
    assert page.locator(".view-name").inner_text()=="Living room lighting 7"
    click("more-links")
    click("menu-page/1")
    click("menu-page/2")
    click("goto-link/11")
    click("more-links")
    assert page.locator(".view-name").inner_text()==label
    page.locator(".wall").click(position={"x":12,"y":16})
    assert page.locator(".more-links").is_hidden()
    click("goto-link/1")
    assert page.locator(".view-name").inner_text()=="Scenes"
    click("leave-demo")
    assert page.input_value("#first")=="11"
    page.goto(url+"#more-tabs")
    page.reload()
    click("more-links","overflow")
    click("goto-link/3")
    assert page.locator(".view-name").inner_text()=="Climate"
    with tempfile.TemporaryDirectory() as tmp:
        local=Path(tmp)/"preloaded.html"
        generate(ROOT/"tabs.example.json",local)
        base=url
        url=local.as_uri()
        page.goto(url)
        assert page.locator(".custom-label").all_text_contents()==["Home","Lights","Energy"]
        click("include-views")
        assert not page.locator(".overflow").count()
        click("cancel-dash")
        click("dashboard")
        assert page.locator(".overflow").is_visible()
        url=base
    page.goto(url+"?style=square")
    check("welcome-square")
    jump("dashboard")
    click("mode/Custom tabs","square")
    assert page.locator(".back").evaluate("e=>getComputedStyle(e).borderRadius")=="4px"
    page.goto(url+"?style=rounded")
    check("welcome-rounded")
    assert page.locator("#screen .btn").first.evaluate("e=>getComputedStyle(e).borderRadius")=="18px"
    browser.close()
    print(len(screens),"screens checked,",len(issues),"issues")
    assert not issues,issues[:8]
