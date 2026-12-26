"""One vector mark for GitHub and the native Clara launch screen."""
import argparse
import json
import os
from pathlib import Path

MARK = Path(__file__).with_name("kobo-home-assistant.svg")

def artwork():
    icon = MARK.read_text().replace('width="512" height="512"', 'x="318" y="0" width="324" height="324"')
    return f"""<svg xmlns="http://www.w3.org/2000/svg" width="960" height="540" viewBox="0 0 960 540">
    <title>Home Assistant v2 for Kobo</title>
    {icon}
    <g fill="#102e3d" text-anchor="middle" font-family="Arial, Helvetica, sans-serif">
      <text x="424" y="421" font-size="80" letter-spacing="-2.6" font-weight="700">Home Assistant</text>
      <rect x="727" y="363" width="88" height="60" rx="14"/>
      <text x="771" y="407" font-weight="700" font-size="40" fill="white">v2</text>
      <path stroke="#102e3d" stroke-width="3" d="M268 490h98m228 0h98"/>
      <text x="480" y="504" font-size="44"><tspan font-family="Georgia, serif" font-style="italic">for </tspan><tspan font-weight="700">Kobo</tspan></text>
    </g></svg>"""

def render(header=None,export=None):
    from playwright.sync_api import sync_playwright
    with sync_playwright() as pw:
        browser=pw.chromium.launch(executable_path=os.getenv("CHROME"),headless=True,chromium_sandbox=True)
        page=browser.new_page(offline=True)
        def draw(svg,w,h,transparent=False):
            page.set_viewport_size({"width":w,"height":h})
            page.set_content('<style>body{margin:0;display:grid;place-items:center;height:100vh}</style>'+svg)
            return page.screenshot(omit_background=transparent)
        if header:
            png=draw(artwork(),960,540)
            header.write_text('static const unsigned char launchPng[]={'+','.join(map(str,png))+'};\n')
            icons=json.loads(MARK.with_name('icons.json').read_text())
            sheet='<svg width="'+str(len(icons)*48)+'" height="48" stroke="#122d38" fill="none" stroke-width="2" stroke-linejoin="round" stroke-linecap="round">'
            for i,d in enumerate(icons.values()):
                sheet+=f'<path transform="translate({i*48}) scale(2)" d="{d}"/>'
            sheet+='</svg>'
            pixels=draw(sheet,len(icons)*48,48,True)
            hills=draw(MARK.with_name('landscape.svg').read_text(),944,385)
            with header.with_name('welcome-art.h').open('w') as h:
                for key,blob in [('hills',hills),('symbols',pixels)]:
                    h.write('static const unsigned char '+key+'[]={'+','.join(map(str,blob))+'};\n')
                h.write('static const char *const iconKeys[]={'+','.join(map(json.dumps,icons))+'};\n')
        if export:
            export.mkdir(exist_ok=True,parents=True)
            (export/'kobo-home-assistant.svg').write_bytes(MARK.read_bytes())
            (export/'kobo-home-assistant.png').write_bytes(draw(MARK.read_text(),512,512,True))
            (export/'github-banner.png').write_bytes(draw(artwork(),1280,640))
        browser.close()

if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("folder",type=Path)
    render(export=parser.parse_args().folder)
