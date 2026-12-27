"""Exercise the optional three-tab adapter with a synthetic shadow DOM and the real reader tools."""
import os
import json
from pathlib import Path
import sys
from playwright.sync_api import sync_playwright
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import build
import catalog
from wake import stale_socket

with sync_playwright() as browser:
    chromium=browser.chromium.launch(executable_path=os.getenv('CHROME'),headless=True,chromium_sandbox=True)
    page=chromium.new_page(viewport={'width':536,'height':679},device_scale_factor=2,has_touch=True,offline=True)
    page.set_default_timeout(3500)
    errors=[]
    page.on('pageerror',lambda err:errors.append(str(err)))
    page.route('**/*',lambda route:route.fulfill(status=200,content_type='text/html',
        body='<body style="margin:0"></body>') if route.request.resource_type=='document' else route.abort())
    setup=build.setup().replace('PROFILE_CONFIG', '{"origin":"http://offline.test","views":["http://offline.test/kobo-panel/home?reader=1&external_auth=1"],"private":true}').replace('CLARA_INITIAL_LANGUAGE','en')
    page.add_init_script('window.ops=[];window.claraAppRequest=s=>ops.push(s);\n'+setup)
    page.goto("http://offline.test/other")
    assert page.evaluate('!window.externalApp && !ops.length')
    page.goto("http://offline.test/kobo-panel/home?reader=1&external_auth=1")
    mount="""async ()=>{
      window.commands=[];window.queries=[];
      window.mock={connected:true,
        connection:Object.assign(new EventTarget(),{
          sendMessagePromise:q=>{queries.push(q);return new Promise(done=>window.release=done)}}),
        callService:(...args)=>commands.push(args)};
      window.fire=(name,detail)=>dispatchEvent(new CustomEvent('clara-'+name,{detail}));
      customElements.define('kha-kobo',class extends HTMLElement {
        activate(){
          this.h=mock;
          this.loaded=true;
          const root=this.attachShadow({mode:'open'});
          root.innerHTML='<main popover="manual"><nav><button>A</button><button>B</button><button>C</button></nav>'+
            '<section>One</section><section>Two</section><section>Three</section>'+
            '<button class="pin">Pin</button><kha-light-slider></kha-light-slider></main>';
          root.querySelector('kha-light-slider').attachShadow({mode:'open'}).innerHTML='<input type="range">';
          this.tabs=root.querySelectorAll('button:not(.pin)');
          this.tab(0);
          root.querySelector('main').showPopover();
        }
        tab(index){
          this.tabs.forEach((b,i)=>b.setAttribute("aria-selected",String(i===index)));
          this.shadowRoot.querySelectorAll('section').forEach((el,i)=>el.hidden=i!==index);
        }
      });
      await customElements.whenDefined('kha-kobo');
      window.card=document.createElement('kha-kobo');
      document.body.append(card);
      card.activate();
    }"""
    page.evaluate(mount)
    page.wait_for_function('ops.includes("NONCE:dashboard")')
    assert page.locator('nav').is_hidden()
    page.evaluate("""()=>{
      fire('kiosk-tab',2);
      fire('check',{epoch:10,tab:2});
      const old=release;
      fire('check',{epoch:11,tab:2});
      old({});
    }""")
    assert not page.evaluate('ops.some(op=>op.includes("online"))')
    page.evaluate("release({})")
    page.wait_for_function('ops.includes("NONCE:online:11:2")')
    assert page.evaluate('card.tabs[2].getAttribute("aria-selected")==="true"')
    page.evaluate("""()=>{
      mock.connected=false;
      fire('check',{epoch:12,tab:2});
      mock.connected=true;
      fire('check',{epoch:13,tab:2});
      release({});
      fire('tools',{level:22,seconds:30,sleep:0});
    }""")
    page.wait_for_function('ops.includes("NONCE:online:13:2")')
    assert page.locator('#clara-reader-tools').is_visible()
    assert page.evaluate('queries')==[{'type':'get_config'}]*3
    assert page.evaluate('commands.length===0 && !ops.includes("NONCE:online:12:2")')
    # A tab switch should never navigate, probe or drop the connection.
    page.evaluate("""()=>{
      for(let i=0;i<50;++i) fire('kiosk-tab',1+i%2);
    }""")
    assert page.evaluate("card.tabs[2].getAttribute('aria-selected')==='true' && queries.length===3 && !commands.length")
    assert not page.evaluate("ops.some(s=>s.endsWith('-down'))")
    # Readiness signals wake the probe. They cannot prove the session is live.
    changes=page.evaluate("""()=>{
      const start=ops.length;
      mock.connection.dispatchEvent(new Event('disconnected'));
      window.dispatchEvent(new Event('offline'));
      window.dispatchEvent(new Event('online'));
      mock.connection.dispatchEvent(new Event('ready'));
      return ops.slice(start);
    }""")
    assert changes==['NONCE:socket-down','NONCE:network-down','NONCE:network-ready','NONCE:socket-ready'],changes
    page.evaluate("fire('check',{epoch:14,tab:2})")
    assert not page.evaluate('ops.includes("NONCE:online:14:2")')
    page.evaluate("release({})")
    page.wait_for_function('ops.includes("NONCE:online:14:2")')
    # A fresh socket can become ready while a ping on the previous socket
    # is still pending, even within the same wake. Model HA's connection
    # wrapper retaining its identity. No timer poll or extra service calls.
    page.evaluate("""()=>{
      window.pings=[];
      mock.connection.connected=true;
      mock.connection.ping=()=>new Promise(resolve=>pings.push(resolve));
      fire('check',{epoch:15,tab:2});
      fire('check',{epoch:15,tab:2});
    }""")
    assert page.evaluate('pings.length===1')
    page.evaluate("""()=>{
      mock.connection.dispatchEvent(new Event('ready'));
      fire('check',{epoch:15,tab:2});
      pings[0]();
    }""")
    assert page.evaluate('pings.length===2 && !ops.includes("NONCE:online:15:2")')
    page.evaluate("fire('check',{epoch:15,tab:2});pings[1]()")
    page.wait_for_function('ops.includes("NONCE:online:15:2")')
    # Socket readiness often precedes the frontend state. A fresh pong
    # must wait for the card but should not cost the next two-second poll.
    page.evaluate("""()=>{
      mock.connected=false;
      fire('check',{epoch:16,tab:2});
      pings[2]();
    }""")
    assert not page.evaluate('ops.includes("NONCE:online:16:2")')
    page.evaluate("mock.connected=true")
    page.wait_for_function('ops.includes("NONCE:online:16:2")',timeout=1000)
    page.evaluate("""()=>{
      fire('check',{epoch:17,tab:2});
      window.dispatchEvent(new Event('offline'));
      pings[3]();
      mock.connection.connected=false;
      fire('check',{epoch:18,tab:2});
    }""")
    assert page.evaluate('pings.length===4 && !ops.includes("NONCE:online:17:2") && !commands.length')
    page.evaluate("mock.connection.connected=true")
    stale_socket(page,"mock.connection",2)
    page.evaluate("fire('tools',{level:22,seconds:30,sleep:600})")
    page.evaluate("data=>fire('battery',data)",dict(At=1800000000,Percent=56,Charging=False,
        Points=[[1800000000-i*300,56+i//8] for i in range(288,0,-1) if not 99<=i<=147]))
    dialog=page.locator('#clara-reader-tools')
    release=dialog.locator('#reader-version')
    assert release.inner_text()=='Kobo Home Assistant v'+build.version()
    assert release.evaluate('r=>r.scrollWidth<=r.clientWidth && r.clientHeight<=parseFloat(getComputedStyle(r).lineHeight)')
    assert dialog.evaluate('d=>d.scrollHeight<=d.clientHeight'),dialog.bounding_box()
    for button in ('#refresh','#done'):
        box=dialog.locator(button).bounding_box()
        assert box['height']>=44 and box['y']>release.bounding_box()['y']
    if os.environ.get("KOBO_V2_PREVIEW"):
        dialog.screenshot(path=os.environ["KOBO_V2_PREVIEW"],scale="css")
    sleep=dialog.locator('#sleep')
    assert dialog.locator('#sleep-duration').inner_text()=='10 minutes'
    assert sleep.bounding_box()['y']>dialog.locator('#timeout').bounding_box()['y']
    sleep.tap()
    assert dialog.locator("#sleep-times button").evaluate_all("bs=>bs.map(b=>+b.value)")==[
        15,30,60,120,300,600,1800,3600,10800,21600,43200,86400,0]
    assert dialog.locator("#sleep-times button").evaluate_all(
        "bs=>bs.every(b=>b.clientWidth>=44 && b.offsetHeight>=44 && b.scrollWidth<=b.clientWidth)")
    assert dialog.locator("#times button").count()==6
    assert dialog.evaluate('d=>d.scrollHeight<=d.clientHeight'),dialog.bounding_box()
    if os.environ.get("KOBO_V2_PREVIEW"):
        dialog.screenshot(path=os.environ["KOBO_V2_PREVIEW"]+".open.png",scale="css")
    position=sleep.bounding_box()
    page.evaluate("fire('battery',{At:1800000300,Percent:9,Charging:false})")
    assert page.locator('#clara-low-charge').is_hidden()
    assert dialog.locator('#charge header > span').inner_text()=='Charge your Kobo'
    assert sleep.bounding_box()==position
    assert dialog.evaluate('d=>d.scrollHeight<=d.clientHeight'),dialog.bounding_box()
    dialog.locator('#done').tap()
    # The native dialog posts its close event on the next task.
    page.locator('#clara-low-charge').wait_for(state='visible')
    page.evaluate("fire('tools',{level:22,seconds:30,sleep:600})")
    assert page.locator('#clara-low-charge').is_hidden()
    sleep.tap()
    page.evaluate("fire('battery',{At:1800000600,Percent:56,Charging:false})")
    assert dialog.locator('#charge header > span').inner_text()=='Battery · 24 h'
    assert sleep.bounding_box()==position
    dialog.locator('#timeout').tap()
    assert dialog.locator('#sleep-times').is_hidden() and dialog.locator('#times').is_visible()
    sleep.tap()
    assert dialog.locator('#times').is_hidden()
    dialog.locator("#sleep-times button[value='120']").tap()
    assert page.evaluate("ops.at(-1)==='NONCE:sleep:120' && commands.length===0")
    assert dialog.locator('#duration').inner_text()=='30 seconds'
    page.evaluate("fire('sleep',{seconds:0,saved:false})")
    assert dialog.locator('#sleep-duration').inner_text()=='Never' and dialog.locator('#message').is_visible()
    page.evaluate("fire('sleep',{seconds:120,saved:true})")
    assert dialog.locator('#sleep-duration').inner_text()=='2 minutes'
    for seconds,label in [(300,'5 minutes'),(1800,'30 minutes'),(3600,'1 hour'),(10800,'3 hours'),
                          (21600,'6 hours'),(43200,'12 hours'),(86400,'24 hours')]:
        sleep.tap()
        option=dialog.locator(f"#sleep-times button[value='{seconds}']")
        assert option.get_attribute("aria-label")==label
        option.tap()
        assert page.evaluate("ops.at(-1)")==f"NONCE:sleep:{seconds}"
        page.evaluate("seconds=>fire('sleep',{seconds,saved:true})",seconds)
        assert dialog.locator('#sleep-duration').inner_text()==label
        assert dialog.locator('#duration').inner_text()=='30 seconds'
    dialog.locator('#done').tap()
    page.evaluate("fire('tools',{level:22,seconds:30,sleep:86400})")
    assert sleep.is_enabled() and dialog.locator('#sleep-duration').inner_text()=='24 hours'
    sleep.tap()
    dialog.locator("#sleep-times button[value='0']").tap()
    assert page.evaluate("ops.at(-1)==='NONCE:sleep:0'")
    dialog.locator('#done').tap()
    page.evaluate("fire('tools',{level:22,seconds:30,sleep:-1})")
    assert sleep.is_disabled() and dialog.locator('#timeout').is_enabled()
    dialog.locator('#done').tap()
    page.evaluate("fire('tools',{level:22,seconds:30,sleep:120})")
    assert dialog.locator('#sleep-duration').inner_text()=='2 minutes'
    # The native screen includes the 90px Qt header. CDP accepts touch
    # locations relative to the page in CSS pixels, never browser controls.
    cdp=page.context.new_cdp_session(page)
    def drag(control):
        box=control.bounding_box()
        before=control.input_value()
        y=round(90+(box['y']+box['height']/2)*2)
        assert 90<=y<1448
        for kind,part in [('touchStart',.30),('touchMove',.52),('touchMove',.79),('touchEnd',None)]:
            points=[]
            if part is not None:
                x=round((box['x']+part*box['width'])*2)
                points=[dict(x=x/2,y=(y-90)/2,id=1)]
            cdp.send("Input.dispatchTouchEvent",dict(type=kind,touchPoints=points))
        assert before!=control.input_value(),(control,before,y)
    assert dialog.locator('[data-code=B]').get_attribute('aria-pressed')=='true'
    dialog.locator('[data-code=E]').tap()
    assert page.evaluate('ops.at(-1)==="NONCE:power:E1"')
    page.evaluate("fire('power',{choice:'E1',active:'P',seconds:30,saved:true})")
    assert 'charging' in dialog.locator('#explain').inner_text()
    dialog.locator('#boost').tap()
    assert page.evaluate('ops.at(-1)==="NONCE:power:E0"')
    page.evaluate("fire('power',{choice:'E0',active:'E',seconds:15,saved:true})")
    assert dialog.locator('#duration').inner_text()=='15 seconds'
    assert dialog.locator('#boost').get_attribute("aria-checked")=="false"
    dialog.locator('[data-code=P]').tap()
    assert page.evaluate('ops.at(-1)==="NONCE:power:P0"')
    page.evaluate("fire('power',{choice:'E0',active:'E',seconds:15,saved:false})")
    assert dialog.locator('#message').is_visible()
    assert dialog.locator('[data-code=E]').get_attribute('aria-pressed')=='true'
    page.evaluate("fire('power',{choice:'B1',active:'B',seconds:15,saved:true})")
    page.evaluate("fire('battery',{At:1800000000,Percent:52,Charging:false,Rate:4})")
    assert '13 h left' in dialog.locator('#stats').inner_text()
    dialog.locator('#language-label').tap()
    assert dialog.locator('#languages button').count()==6 and dialog.locator('#languages').is_visible()
    assert dialog.evaluate('d=>d.scrollHeight<=d.clientHeight')
    dialog.locator('#language-label').tap()
    drag(dialog.locator('#light'))
    assert page.evaluate('ops.at(-1).startsWith("NONCE:light:") && !commands.length')
    dialog.locator('#done').tap()
    page.evaluate("fire('kiosk-tab',0)")
    assert page.evaluate('card.tabs[0].getAttribute("aria-selected")==="true" && !commands.length')
    assert not errors,errors
    # Reordering pins must not change their target section or wake identity.
    another=chromium.new_page(offline=True)
    another.set_default_timeout(3000)
    another.route("**/*",lambda r:r.fulfill(status=200,content_type="text/html",body="<body></body>"))
    panel="http://offline.test/panel?external_auth=1&reader=1"
    cfg=dict(origin="http://offline.test",views=[panel,"http://offline.test/other",panel,panel],
             sections=[3,0,1,2],private=False,cardPrefix="sample")
    helper=build.setup().replace("PROFILE_CONFIG",json.dumps(cfg)).replace("CLARA_INITIAL_LANGUAGE","en")
    another.add_init_script("window.ops=[];window.claraAppRequest=s=>ops.push(s);"+helper)
    another.goto(panel)
    another.evaluate(mount.replace("kha-", "sample-"))
    assert another.evaluate("window.sampleReaderLanguage === 'en'")
    another.wait_for_function('ops.includes("NONCE:dashboard")')
    another.evaluate("fire('check',{epoch:3,tab:1});fire('check',{epoch:4,tab:0});release({})")
    another.wait_for_function('ops.includes("NONCE:online:4:0")')
    assert another.evaluate("queries.length===1 && !card.shadowRoot.querySelectorAll('section')[2].hidden")
    another.evaluate("fire('kiosk-tab',3);fire('check',{epoch:5,tab:3});release({})")
    another.wait_for_function('ops.includes("NONCE:online:5:3")')
    assert another.evaluate("!commands.length && !card.shadowRoot.querySelectorAll('section')[1].hidden")
    # Check symbols and translated copy on a reader-sized German dashboard.
    german=chromium.new_page(viewport={'width':536,'height':679},device_scale_factor=2,has_touch=True,offline=True)
    german.set_default_timeout(3000)
    german.route("**/*",lambda route:route.fulfill(status=200,content_type="text/html",body="<body></body>"))
    german.add_init_script("window.ops=[];window.claraAppRequest=s=>ops.push(s);"+setup.replace('let language="en"','let language="de"'))
    german.goto("http://offline.test/kobo-panel/home?reader=1&external_auth=1")
    german.evaluate(mount)
    german.wait_for_function('ops.includes("NONCE:dashboard")')
    german.evaluate("""()=>{
      fire('tools',{level:18,seconds:15,sleep:600,power:{choice:'B1',active:'P',saved:true}});
      fire('battery',{At:1800000000,Percent:82,Charging:true,Points:Array.from({length:288},(_,i)=>[1800000000-(288-i)*300,Math.round(i<240?88-i/13:70+(i-240)/4)])});
    }""")
    panel=german.locator('#clara-reader-tools')
    assert panel.locator('#boost').inner_text()=='Beim Laden Profil „Leistung“ nutzen'
    assert panel.locator('#boost svg path').is_visible() and panel.locator('#percent svg').is_visible()
    assert panel.locator('#language-label span').inner_text()=='Deutsch'
    arrow=panel.locator('#language-label svg')
    assert arrow.is_visible() and arrow.evaluate("el=>getComputedStyle(el).transform")=="none"
    assert panel.evaluate("d=>d.scrollHeight<=d.clientHeight && d.scrollWidth<=d.clientWidth")
    if os.environ.get("KOBO_V2_PREVIEW"):
        panel.screenshot(path=os.environ["KOBO_V2_PREVIEW"]+".de.png",scale="css")
    panel.locator('#boost svg').tap()
    assert german.evaluate("ops.at(-1)==='NONCE:power:B0'")
    german.evaluate("fire('power',{choice:'B0',active:'B',seconds:15,saved:true})")
    assert panel.locator('#boost svg').is_visible() and panel.locator('#boost path').is_hidden()
    arrow.tap()
    assert panel.locator('#languages').is_visible() and arrow.evaluate("el=>getComputedStyle(el).transform")!="none"
    assert panel.locator('#languages [aria-pressed=true]').inner_text()=='Deutsch'
    assert panel.evaluate("d=>d.scrollHeight<=d.clientHeight")
    arrow.tap()
    assert panel.locator('#languages').is_hidden()
    arrow.tap()
    panel.locator('#languages button[value=en]').tap()
    assert german.evaluate("ops.at(-1)==='NONCE:language:en'")
    german.evaluate("fire('language','en')")
    assert panel.is_hidden() and german.evaluate("ops.at(-1)==='NONCE:refresh' && sessionStorage.getItem('kobo.ha.language')==='en'")
    for code, messages in catalog.messages.items():
        sample=chromium.new_page(viewport={'width':536,'height':679},offline=True)
        sample.set_default_timeout(3500)
        sample.route("**/*",lambda route:route.fulfill(status=200,content_type="text/html",body="<body></body>"))
        sample.add_init_script("window.ops=[];window.claraAppRequest=s=>ops.push(s);"+setup.replace('let language="en"',f'let language="{code}"'))
        sample.goto("http://offline.test/kobo-panel/home?reader=1&external_auth=1")
        sample.evaluate(mount)
        sample.wait_for_function('ops.includes("NONCE:dashboard")')
        sample.evaluate("fire('tools',{level:18,seconds:15,sleep:600,power:{choice:'B1',active:'B',saved:true}})")
        panel=sample.locator('#clara-reader-tools')
        for selector,key in [('#done','settings.done'),('#boost','power.usePerformanceCharging'),
                             ('#duration','timer.seconds15'),('#sleep-duration','timer.minutes10'),
                             ('#explain','power.balancedHint'),('#power b','power.mode')]:
            assert panel.locator(selector).text_content()==messages[key], (code,key)
        sample.close()
    chromium.close()
print("Three-tab compatibility, stale replies, battery, timers and slider passed on a simulated panel.")
