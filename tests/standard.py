"""Run the generic dashboard against a simulated authenticated HA connection."""
import json
import os
from pathlib import Path
import sys
from playwright.sync_api import sync_playwright

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import build
from wake import stale_socket

origin="https://house.test"
views=[f"{origin}/dashboard/{n}?external_auth=1" for n in range(5)]
settings=dict(origin=origin,views=views,private=False,warning=True,includeViews=True,sections=[0]*5)
script=build.setup().replace("PROFILE_CONFIG",json.dumps(settings)).replace("CLARA_INITIAL_LANGUAGE","en")
with sync_playwright() as browser:
    chromium=browser.chromium.launch(executable_path=os.getenv('CHROME'),headless=True,chromium_sandbox=True)
    page=chromium.new_page(offline=True)
    page.set_default_timeout(3000)
    errors=[]
    page.on('pageerror',lambda err:errors.append(str(err)))
    page.route("**/*",lambda route:route.fulfill(status=200,content_type="text/html",body="<body><home-assistant></home-assistant></body>"))
    page.add_init_script("window.ops=[];window.claraAppRequest=s=>ops.push(s);\n"+script)
    for url in [origin+"/different",views[3].replace("house.test","outside.test")]:
        page.goto(url)
        assert page.evaluate("!window.externalApp && !ops.length")
    page.goto(views[3])
    page.evaluate("""()=>{
      const root=document.querySelector('home-assistant');
      root.attachShadow({mode:'open'}).innerHTML='<home-assistant-main style="display:block;height:40px">Original dashboard</home-assistant-main>';
      const main=root.shadowRoot.querySelector("home-assistant-main");
      main.attachShadow({mode:'open'}).innerHTML='<ha-panel-lovelace></ha-panel-lovelace>';
      const panel=main.shadowRoot.firstElementChild;
      panel.attachShadow({mode:'open'}).innerHTML='<hui-root></hui-root>';
      const hui=panel.shadowRoot.firstElementChild;
      hui.attachShadow({mode:'open'}).innerHTML=
        '<ha-tab-group-tab data-path="energy" aria-label="Energy"></ha-tab-group-tab>'+
        '<ha-tab-group-tab class="hide-tab" data-path="private">Private</ha-tab-group-tab>'+
        '<ha-tab-group-tab disabled data-path="restricted">Restricted</ha-tab-group-tab>'+
        '<ha-tab-group-tab data-path="../auth">Invalid</ha-tab-group-tab>';
      window.replies=[];
      window.conn=Object.assign(new EventTarget(),{connected:true,ping:()=>new Promise(done=>replies.push(done))});
      root.hass={connected:true,connection:conn};
      window.check=(epoch,tab)=>dispatchEvent(new CustomEvent("clara-check",{detail:{epoch,tab}}));
    }""")
    page.wait_for_function("ops.includes('NONCE:dashboard')")
    page.evaluate("check(10,2); check(10,3);check(11,3);replies[0]();replies[1]()")
    page.wait_for_function("ops.includes('NONCE:online:11:3')")
    reported=page.evaluate("ops.find(s=>s.startsWith('NONCE:views:11:3:'))")
    assert json.loads(reported.split(":",4)[4])==[{"name":"Energy","path":"/dashboard/energy"}]
    assert page.evaluate("replies.length===2 && !ops.includes('NONCE:online:10:3')")
    page.evaluate("""check(12,3);conn.dispatchEvent(new Event('disconnected'));replies[2]()""")
    assert page.evaluate("ops.includes('NONCE:socket-down') && !ops.includes('NONCE:online:12:3')")
    stale_socket(page,"conn",3)
    assert not errors,errors
    chromium.close()
print("Generic header, fourth link, origin, stale responses and disconnect passed.")
