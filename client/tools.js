 // Installed at document start in the dedicated browser only. The normal
 // reader URL (including the toolbar fallback) must keep its web tabs.
 const kioskPage=()=>self===top && location.origin===config.origin;
 // Home Assistant paints its ordinary shell before Lovelace loads the card.
 // Cover that layer from the first HTML element, including during reload.
 // A manual popover is in the browser top layer, above this cover.
 // The companion seeds each browser session with its saved preference.
 // Session storage carries a confirmed change across reloads in this WebView.
 // Older three-section cards use their own custom-element namespace.
 const prefix=config.cardPrefix || "kha";
 const panelTag=prefix+"-kobo";
 const sliderTag=prefix+"-light-slider";
 let language="CLARA_INITIAL_LANGUAGE";
 if(kioskPage()){
   try{language=sessionStorage.getItem('kobo.ha.language')||language}catch{}
   if(!Object.hasOwn(koboLanguages,language))language='en';
   window[prefix+"ReaderLanguage"]=language;
 }
 const labels=koboMessages[language] || koboMessages.en;
 const tr=key=>labels[key] ?? koboMessages.en[key] ?? key;
 let uncover=()=>{};
 if(config.private && kioskPage()){
   const cover=document.createElement("style");
   cover.textContent='html::after{content:'+JSON.stringify(tr("startup.opening"))+';position:fixed!important;inset:0!important;z-index:2147483647!important;display:grid!important;place-items:center!important;box-sizing:border-box!important;padding-top:132px!important;background:white url("/static/icons/favicon-192x192.png") center calc(50% - 14px)/96px 96px no-repeat!important;color:#18231f!important;font:600 18px system-ui!important;pointer-events:auto!important}';
   const watch=new MutationObserver(installCover);
   function installCover(){
     if(!document.documentElement)return;
     watch.disconnect();
     document.documentElement.append(cover);
   }
   watch.observe(document,{childList:true});
   installCover();
   // Leave errors, authentication and the retry button reachable on failure.
   const fallback=setTimeout(()=>uncover(),25000);
   uncover=()=>{
     clearTimeout(fallback);
     watch.disconnect();
     cover.remove();
     removeEventListener("pagehide",uncover);
     removeEventListener("popstate",uncover);
   };
   addEventListener("pagehide",uncover);
   addEventListener("popstate",uncover);
 }
 let activeCard, nativeSheet;
 function nativeLayout(root){
   const main=root?.querySelector("main"), nav=main?.querySelector(":scope > nav");
   if(!kioskPage() || !main?.isConnected || nav?.querySelectorAll("button").length!==3)return;
   activeCard=root;
   // Keep the first grid cell and the native tabs' click targets. A shadow
   // stylesheet survives replacement of the panel template and inline styles.
   if(root.adoptedStyleSheets && CSSStyleSheet.prototype.replaceSync){
     if(!nativeSheet){
       nativeSheet=new CSSStyleSheet();
       nativeSheet.replaceSync("main[popover]{grid-template-rows:0px 1fr 172px!important}"+
         "main[popover]>nav{visibility:hidden!important;overflow:hidden!important;min-height:0}");
     }
     if(!root.adoptedStyleSheets.includes(nativeSheet))
       root.adoptedStyleSheets=[...root.adoptedStyleSheets,nativeSheet];
   }else{
     nav.style.visibility="hidden";
     nav.style.overflow="hidden";
     main.style.gridTemplateRows="0px 1fr 172px";
   }
 }
 // Authentication can finish before navigation to the reader route. Check
 // that route on each activation, including replacement cards after reconnect.
 if(config.private)customElements.whenDefined(panelTag).then(ctor=>{
   const activate=ctor.prototype.activate;
   if(typeof activate!=="function")return;
   ctor.prototype.activate=function(...args){
     nativeLayout(this.shadowRoot);
     const result=activate.apply(this,args);
     // Reapply the native choice before the replacement card's first paint.
     if(kioskPage())syncTab(this.shadowRoot);
     if(kioskPage() && !panelReady)requestAnimationFrame(()=>attachPanel(this.shadowRoot));
     return result;
   };
 });
 function readerTools(){
   const dialog=document.createElement("dialog");
   dialog.lang=language;
   dialog.setAttribute("aria-label",tr("settings.title"));
   const holder=document.createElement("div");
   dialog.append(holder);
   dialog.id="clara-reader-tools";
   const style=document.createElement("style");
   const root=holder.attachShadow({mode:"open"});
   style.textContent=
     'dialog#clara-reader-tools{position:fixed;inset:8px 8px auto auto;margin:0;padding:0;border:2px solid #16201e;border-radius:0;width:min(364px,calc(100vw - 20px));max-height:calc(100dvh - 20px);overflow:auto;color:#16201e;background:white;font:16px system-ui;color-scheme:light}'+
     'dialog#clara-reader-tools::backdrop{background:transparent}';
   document.head.append(style);
   const v2=typeof koboRuntimeVersion==="string";
   // Draw status marks directly. The reader font lacks several symbol glyphs.
   const chevron='<svg aria-hidden="true" width="18" height="12" viewBox="0 0 18 12"><path d="M2 2l7 7 7-7" fill="none" stroke="currentColor" stroke-width="2.5"/></svg>';
   const timerRow=(id,title,value,options)=>
     '<div class="delay"><span id="'+id+'-label">'+title+'</span>'+
     '<button id="'+id+'" aria-expanded="false" aria-controls="'+options+'" aria-labelledby="'+id+'-label '+value+'">'+
     '<span id="'+value+'"></span>'+chevron+'</button></div>'+
     '<div class="times" id="'+options+'" hidden></div>';
   root.innerHTML='<style>'+
     '#modes{display:flex;gap:3px;margin:6px 0}#modes button{flex:1;padding:0 3px;font-size:15px}#modes button:first-child{flex:1.5}'+
     '#boost{justify-content:flex-start;border:0;width:100%;padding:0;font-size:15px}'+
     '#boost svg{flex:none;border:2px solid #16201e}#boost path{display:none}'+
     '#boost[aria-checked=true] svg{background:#16201e}#boost[aria-checked=true] path{display:inline}'+
     '#stats,#explain{font-size:14px;height:20px;line-height:20px}#power{border-bottom:1px solid #79817f;margin-bottom:9px}#power b{display:block}#locale button#language-label{width:100%;justify-content:space-between;padding:0 10px}#languages[hidden]{display:none}#languages{margin-bottom:0;gap:4px}#language-label{margin-bottom:4px}'+
     'button:focus-visible{outline:2px solid currentColor;outline-offset:-5px}'+
     '.panel{padding:10px 12px}label{display:flex;gap:8px;align-items:center;justify-content:space-between;font-weight:650}'+
     '.buttons{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px;border-top:1px solid #79817f;padding-top:12px}'+
     'output{font-variant-numeric:tabular-nums}input{display:block;margin:2px 0 6px;width:100%;height:46px;accent-color:#16201e;touch-action:none;appearance:none;background:transparent}'+
     'input:focus{outline:none}input:focus-visible::-webkit-slider-thumb{outline:1px solid;outline-offset:2px}input::-webkit-slider-runnable-track{height:6px;background:#45514c;border-radius:0}input::-webkit-slider-thumb{appearance:none;width:26px;height:26px;margin-top:-10px;border:3px solid #16201e;background:white;border-radius:50%}'+
     'button{display:flex;align-items:center;justify-content:center;gap:6px;font:inherit;font-weight:650;background:white;color:inherit;padding:0 6px;min-height:44px;border:2px solid;border-radius:0;touch-action:manipulation}'+
     '.delay{display:flex;align-items:center;justify-content:space-between;gap:6px;margin-bottom:12px;font-weight:650}'+
     '.delay button{min-width:148px;justify-content:space-between;padding:0 10px}.times,#languages{display:grid;grid-template-columns:1fr 1fr;gap:6px;margin-bottom:12px}.times[hidden]{display:none}'+
     '#sleep-times{grid-template-columns:repeat(4,minmax(0,1fr));gap:4px;margin-bottom:6px}#sleep-times button{padding:0 2px}#sleep-times button:last-child{grid-column:1/-1}'+
     '#language-label span{margin-left:auto}button[aria-expanded=true]>svg{transform:rotate(180deg)}'+
     '#languages button[aria-pressed=true]{position:relative;color:white;background:#000;border-color:#000}'+
     '#languages button[aria-pressed=true]::before{content:"";position:absolute;left:12px;top:calc(50% - 8px);width:6px;height:11px;border:solid currentColor;border-width:0 2px 2px 0;transform:rotate(45deg)}'+
     '#message{font-size:14px;margin:0 0 12px}button[aria-pressed=true],#done{color:white;background:#16201e;border-color:#16201e}'+
     '#charge{border-bottom:1px solid #79817f;margin-bottom:10px;padding-bottom:6px}#charge header{display:flex;justify-content:space-between;align-items:center;font-weight:650}#history{display:block;width:100%;margin-top:5px;font:12px system-ui;fill:currentColor}#low{font-weight:bold}'+
     '#percent{display:flex;align-items:center;gap:4px}#percent:not(.charging) svg{display:none}'+
     '</style><div class="panel"><div id="charge"><header><span>'+tr("battery.history")+'</span><b id="percent"><svg aria-hidden="true" width="13" height="18" viewBox="0 0 13 18"><path fill="currentColor" d="M8 0L0 10h5l-1 8 9-11H8z"/></svg><span></span></b></header><span id="low" hidden>'+tr("battery.low")+'</span>'+
     '<svg id="history" viewBox="0 0 340 106" role="img" aria-label="'+tr('battery.history')+'">'+
     '<g text-anchor="end"><text x="32" y="11">100%</text><text x="32" y="49">50%</text><text x="32" y="87">0%</text></g>'+
     '<g stroke="#919998"><line x1="40" y1="7" x2="333" y2="7"/><line x1="40" y1="45" x2="333" y2="45" stroke-dasharray="3 4"/><line x1="40" y1="83" x2="333" y2="83"/></g>'+
     '<text x="40" y="102">−24 h</text><text text-anchor="middle" x="186" y="102">−12 h</text><text text-anchor="end" x="333" y="102">'+tr('battery.now')+'</text>'+
     '<path fill="none" stroke="currentColor" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round"/><circle cx="333" r="0"/></svg></div>'+
     '<section id="power"><b>'+tr("power.mode")+'</b><div id="modes" role="group" aria-label="'+tr("power.mode")+'">'+
     '<button data-code="P">'+tr("power.performance")+'</button><button data-code="B">'+tr("power.balanced")+'</button><button data-code="E">'+tr("power.eco")+'</button></div>'+
     '<div id="explain"></div><button id="boost" role="switch">'+
     '<svg aria-hidden="true" width="19" height="19" viewBox="0 0 19 19"><path d="M3 10l4 4 9-10" fill="none" stroke="white" stroke-width="2.8"/></svg>'+
     tr('power.usePerformanceCharging')+'</button></section>'+
     '<label for="light">'+tr("light.brightness")+'<output></output></label>'+
     '<input id="light" type="range" min="1" max="100" step="1">'+
     timerRow("timeout",tr("light.timeout"),"duration","times")+
     (v2?timerRow("sleep",tr("sleep.timeout"),"sleep-duration","sleep-times"):"")+
     '<div id="locale"><button id="language-label" aria-expanded="false" aria-controls="languages">'+tr("settings.language")+'<span>'+koboLanguages[language]+'</span>'+chevron+'</button>'+
     '<div id="languages" hidden role="group" aria-labelledby="language-label"></div></div><div id="message" role="status" hidden></div>'+
     '<div class="buttons"><button id="refresh"><svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M21 4v7h-7M21 11a9 9 0 1 0-2 7"/></svg>'+tr("settings.reload")+'</button>'+
     '<button id="done">'+tr("settings.done")+'</button></div></div>';
   // The v2 build supplies the installed version. Leave older launchers unlabelled.
   if(v2){
     const release=document.createElement("div");
     release.id="reader-version";
     release.style.cssText="grid-column:1/-1;text-align:center;font-size:14px;line-height:18px;font-weight:600";
     release.textContent="Kobo Home Assistant v"+koboRuntimeVersion;
     root.querySelector(".buttons").prepend(release);
   }
   // Only the companion supplies charge samples. Do not poll or repaint a
   // closed graph, and never join samples across a long sleep.
   const graph=root.querySelector('#history');
   // Keep the timer controls at fixed coordinates as the options expand.
   root.querySelector("#locale").before(root.querySelector("#power"));
   dialog.setAttribute("autofocus","");
   const stats=document.createElement('div');
   stats.id="stats";
   graph.after(stats);
   const meter=root.querySelector('#percent');
   const reminder=document.createElement('button');
   reminder.id='clara-low-charge';
   reminder.popover='manual';
   reminder.lang=language;
   reminder.style.cssText='position:fixed;inset:8px 8px auto auto;margin:0;max-width:calc(100vw - 16px);font:600 16px system-ui;color:white;background:#121b19;border:2px solid white;min-height:48px;padding:8px 14px;touch-action:manipulation';
   document.body.append(reminder);
   let reading={}, dismissed=false;
   reminder.onclick=()=>{dismissed=true;reminder.hidePopover()};
   function low(){
     return config.warning!==false && reading.Percent>=0 && reading.Percent<10 && !reading.Charging;
   }
   function showReminder(){
     if(low() && !dismissed && !(v2 && dialog.open)){
       const text=reading.Percent+'% · '+tr('battery.low')+'   ×';
       if(reminder.textContent!==text)reminder.textContent=text;
       if(!reminder.matches(':popover-open'))reminder.showPopover();
     }else if(reminder.matches(':popover-open'))reminder.hidePopover();
   }
   if(v2)dialog.addEventListener("close",showReminder);
   function showCharge(){
     const {At,Percent,Points,Charging,Rate}=reading;
     stats.textContent=tr(Charging?"battery.charging":Number.isFinite(Rate)&&Rate>0&&Percent>0?"battery.remaining":"battery.estimating")
       .replace("{0}",Number(Rate).toFixed(1)).replace("{1}",Math.round(Percent/Rate));
     const available=Percent>=0;
     meter.classList.toggle('charging',available&&Charging);
     meter.querySelector('span').textContent=available?Percent+'%':tr('common.unavailable');
     const hint=root.querySelector('#low');
     // Keep the sleep buttons fixed even if charge drops while the picker is open.
     hint.hidden=v2 || !low();
     if(v2)root.querySelector('#charge header > span').textContent=tr(low()?'battery.low':'battery.history');
     const points=(Points||[]).filter(([t,p])=>t>=At-86400 && t<At && p>=0 && p<=100);
     if(available)points.push([At,Percent]);
     let last, path='';
     for(const [t,p] of points){
       const x=(333-(At-t)*293/86400).toFixed(1), y=(83-p*.76).toFixed(1);
       path+=(last && t-last<=660?'L':'M')+x+' '+y+'l0 0';
       last=t;
     }
     graph.querySelector('path').setAttribute('d',path);
     const dot=graph.querySelector('circle');
     dot.setAttribute('r',available?4:0);
     if(available)dot.setAttribute('cy',83-Percent*.76);
   }
   window.addEventListener('clara-battery',e=>{
     const data=e.detail;
     if(!kioskPage() || !Number.isInteger(data?.Percent) || data.Percent< -1 || data.Percent>100 ||
        !Number.isInteger(data.At) || typeof data.Charging!=='boolean' ||
        (data.Points!=null && (!Array.isArray(data.Points) || data.Points.length>289 ||
          !data.Points.every(p=>Array.isArray(p) && p.length===2 && p.every(Number.isInteger)))))return;
     reading=data;
     if(data.Charging || data.Percent>=10)dismissed=false;
     showReminder();
     if(dialog.open)showCharge();
   });
   const list=root.querySelector('#languages');
   const power=root.querySelector('#power'), boost=root.querySelector('#boost');
   const languageButton=root.querySelector('#language-label');
   function localePicker(open){
     list.hidden=!open;
     stats.hidden=open;
     power.hidden=open;
     languageButton.setAttribute('aria-expanded',String(open));
   }
   languageButton.onclick=()=>localePicker(list.hidden);
   let pendingLanguage=null;
   for(const [code,name] of Object.entries(koboLanguages)){
     const button=document.createElement('button');
     button.textContent=name;
     button.lang=button.value=code;
     button.setAttribute('aria-pressed',String(code===language));
     button.onclick=()=>{
       if(!dialog.open || !kioskPage() || pendingLanguage || code===language)return;
       pendingLanguage=code;
       list.setAttribute('aria-busy','true');
       message.hidden=true;
       notify('language:'+code);
     };
     list.append(button);
   }
   window.addEventListener('clara-language',e=>{
     if(!kioskPage() || !pendingLanguage)return;
     const code=e.detail;
     const saved=code===pendingLanguage;
     pendingLanguage=null;
     list.removeAttribute('aria-busy');
     if(saved){
       try{
         sessionStorage.setItem('kobo.ha.language',code);
         dialog.close();
         notify('refresh');
         return;
       }catch{}
     }
     message.textContent=tr('settings.languageSaveFailed');
     message.hidden=false;
   });
   document.body.append(dialog);
   const slider=root.querySelector("input"), label=root.querySelector("output");
   // The embedded browser may not display native select popups.
   const message=root.querySelector("#message");
   const choices=new Map([[15,"timer.seconds15"],[30,"timer.seconds30"],[60,"timer.minute1"],[120,"timer.minutes2"],[300,"timer.minutes5"],[600,"timer.minutes10"]]);
   const sleepChoices=new Map([...choices,[1800,"timer.minutes30"],[3600,"timer.hour1"],[10800,"timer.hours3"],
     [21600,"timer.hours6"],[43200,"timer.hours12"],[86400,"timer.hours24"],[0,"timer.never"]]);
   function expand(active){
     for(const options of root.querySelectorAll(".times")){
       options.hidden=options!==active;
       root.querySelector('[aria-controls="'+options.id+'"]').setAttribute("aria-expanded",String(!options.hidden));
     }
     // Reuse the language area on v2 so both selectors stay in place.
     localePicker(false);
     power.hidden=!!active;
     root.querySelector(v2?'#locale':'#charge').hidden=!!active;
   }
   function timer(id,values){
     const button=root.querySelector('#'+id), duration=button.querySelector("span");
     const options=root.querySelector('#'+button.getAttribute("aria-controls"));
     function display(n){
       duration.textContent=tr(values.get(n)||"common.unavailable");
       for(const b of options.children)b.setAttribute("aria-pressed",String(Number(b.value)===n));
     }
     button.onclick=()=>expand(options.hidden?options:null);
     for(const [seconds,text] of values){
       const b=document.createElement("button");
       b.value=seconds;
       b.textContent=tr(text);
       // Keep all 13 options on screen, with full labels in the selector and for speech.
       if(id==="sleep" && seconds){
         const [unit,scale]=seconds<60?["timer.secondsShort",1]:seconds<3600?["timer.minutesShort",60]:["timer.hoursShort",3600];
         b.setAttribute("aria-label",tr(text));
         b.textContent=tr(unit).replace("{0}",seconds/scale);
       }
       b.onclick=()=>{
         if(!dialog.open || !kioskPage() || button.disabled || options.hidden)return;
         expand(null);
         display(seconds);
         message.hidden=true;
         notify(id+":"+seconds);
       };
       options.append(b);
     }
     function result(n,saved){
       if(!values.has(n))return;
       display(n);
       message.textContent=saved?"":tr("timer.saveFailed");
       message.hidden=saved;
     }
     return {button,display,result};
   }
   const lightTimer=timer("timeout",choices);
   let choice="B1";
   const buttons=[...root.querySelectorAll('#modes button')];
   function showPower(value){
     if(!/^[PBE][01]$/.test(value?.choice))return;
     choice=value.choice;
     for(const b of buttons)b.setAttribute('aria-pressed',String(choice[0]===b.dataset.code));
     boost.setAttribute('aria-checked',String(choice[1]==="1"));
     const hints={P:"power.performanceHint",B:"power.balancedHint",E:"power.ecoHint"};
     root.querySelector('#explain').textContent=tr(value.active==="P"&&choice[0]!=="P"?"power.performanceCharging":hints[choice[0]]);
     if(choices.has(value.seconds))lightTimer.display(value.seconds);
     message.hidden=value.saved!==false;
     if(!message.hidden)message.textContent=tr("power.saveFailed");
   }
   function setPower(next){
     if(dialog.open && kioskPage() && next!==choice)notify("power:"+next);
   }
   for(const b of buttons)b.onclick=()=>setPower(b.dataset.code+choice[1]);
   boost.onclick=()=>setPower(choice[0]+(choice[1]==="1"?"0":"1"));
   window.addEventListener('clara-power',e=>{if(dialog.open && kioskPage())showPower(e.detail)});
   const sleepTimer=v2?timer("sleep",sleepChoices):null;
   window.addEventListener("clara-timeout",e=>lightTimer.result(Math.abs(e.detail),e.detail>=0));
   if(sleepTimer)window.addEventListener("clara-sleep",e=>{
     if(typeof e.detail?.saved==="boolean")sleepTimer.result(e.detail.seconds,e.detail.saved);
   });
   slider.oninput=()=>{
     if(!dialog.open || !kioskPage() || slider.disabled)return;
     label.textContent=slider.value+"%";
     notify("light:"+slider.value);
   };
   root.querySelector("#done").onclick=()=>dialog.close();
   dialog.onclick=e=>{if(e.composedPath()[0]===dialog)dialog.close()};
   root.querySelector("#refresh").onclick=()=>{
     if(!dialog.open || !kioskPage())return;
     dialog.close();
     notify("refresh");
   };
   window.addEventListener("clara-tools",e=>{
     if(dialog.open){dialog.close();return}
     const {level,seconds,sleep}=e.detail||{};
     if(!kioskPage() || !Number.isInteger(level) || !choices.has(seconds))return;
     expand(null);
     lightTimer.display(seconds);
     showPower(e.detail.power||{choice:"B1",active:"B"});
     if(sleepTimer){
       sleepTimer.display(sleep);
       sleepTimer.button.disabled=!sleepChoices.has(sleep);
     }
     message.hidden=true;
     lightTimer.button.disabled=slider.disabled=level<1 || level>100;
     slider.value=level;
     label.textContent=slider.disabled?tr("common.unavailable"):slider.value+"%";
     showCharge();
     dialog.showModal();
     if(v2)showReminder();
   });
   return ()=>dialog.close();
 }
