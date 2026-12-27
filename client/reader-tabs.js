 // Try the component directly on its first frame. Fall back to an occasional
 // lookup when an older dashboard build doesn't call activate().
 let panelReady=false, observed=false, attempts=0;
 // The native bar outlives Lovelace cards. Remember its selection across
 // replacements and same-tab reloads, without persisting it in HA.
 const tabKey="clara.kiosk.tab";
 let desiredTab=0;
 try{
   const index=sessionStorage.getItem(tabKey);
   if(kioskPage() && /^[012]$/.test(index))desiredTab=Number(index);
 }catch{}
 function rememberTab(index){
   if(![0,1,2].includes(index) || desiredTab===index)return;
   desiredTab=index;
   try{sessionStorage.setItem(tabKey,String(index))}catch{}
 }
 function syncTab(root){
   if(!kioskPage() || !root?.host?.isConnected || !root.host.loaded)return;
   const button=root.querySelectorAll("nav button")[desiredTab];
   const section=root.querySelectorAll("main > section")[desiredTab];
   if(button && section && (section.hidden || button.getAttribute("aria-selected")!=="true"))
     root.host.tab(desiredTab);
 }
 function attachPanel(card){
   const main=card?.querySelector("main[popover]");
   if(!kioskPage() || !main?.isConnected || !main.matches(":popover-open") ||
      card.querySelectorAll("nav button").length!==3 || !card.querySelector(".pin") ||
      !card.querySelector("vinea-light-slider")?.shadowRoot?.querySelector("input") ||
      main.getBoundingClientRect().height<=0)return false;
   nativeLayout(card);
   syncTab(card);
   if(panelReady)return true;
   const closeTools=readerTools();
   window.addEventListener("clara-kiosk-tab",e=>{
     if(!kioskPage() || ![0,1,2].includes(sectionFor(e.detail)))return;
     closeTools();
     rememberTab(sectionFor(e.detail));
     restorePanel();
   });
   window.addEventListener("clara-kiosk-resume",e=>{
     if(!kioskPage())return;
     rememberTab(sectionFor(e.detail));
     restorePanel();
   });
   window.addEventListener("pageshow",restorePanel);
   panelReady=true;
   uncover();
   notify("dashboard");
   return true;
 }
 // Warm wake keeps the same document. Reconcile once without reloading,
 // clicking a tab or registering a second set of tools and listeners.
 function restorePanel(){
   if(!panelReady || !kioskPage())return false;
   if(activeCard?.querySelector("main[popover]")?.matches(":popover-open") && activeCard.host.isConnected){
     nativeLayout(activeCard);
     syncTab(activeCard);
     return true;
   }
   const main=document.querySelector("home-assistant")?.shadowRoot?.querySelector("home-assistant-main");
   return locate(main?.shadowRoot,15);
 }
 function locate(root,depth){
   if(!root || !depth)return false;
   if(attachPanel(root.querySelector("vinea-kobo")?.shadowRoot))return true;
   for(const el of root.querySelectorAll("*"))
     if(el.shadowRoot && locate(el.shadowRoot,depth-1))return true;
   return false;
 }
 function check(){
   if(panelReady)return;
   if(!observed && window.hassConnection){
     observed=true;
     window.hassConnection.then(()=>notify("connected"),()=>notify("failed"));
   }
   const main=document.querySelector("home-assistant")?.shadowRoot?.querySelector("home-assistant-main");
   if(++attempts===10)notify(main?"main":"loading");
   if(activeCard?.host.isConnected){
     if(attachPanel(activeCard))return;
   }else if(attempts%3===0 && main && kioskPage() && locate(main.shadowRoot,15))return;
   if(attempts<180)setTimeout(check,500);
 }
 setTimeout(check,200);
