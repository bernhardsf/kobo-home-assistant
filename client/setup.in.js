(()=>{
 const config=PROFILE_CONFIG;
 if (self!==top || location.origin!==config.origin || !config.views.includes(location.href)) return;
 const initialURL=location.href;
 const sectionFor=i=>config.sections ? (config.views[i]===initialURL ? config.sections[i]-1 : -1) : i;
 if(config.sections)config.private=sectionFor(config.views.indexOf(initialURL))>=0;
 const emit=window.claraAppRequest;
 const notify=(op)=>emit("NONCE:"+op);
 const parse=(payload,cb)=>{try{return JSON.parse(payload).callback===cb}catch{return false}};
 window.externalApp=Object.freeze({
 getExternalAuth(payload){
   if(location.origin!==config.origin || !parse(payload,"externalAuthSetToken"))return;
   notify(JSON.parse(payload).force?"force":"get");
 },
 revokeExternalAuth(payload){
   if(parse(payload,"externalAuthRevokeToken"))notify("revoke");
 }
 });
 // A socket may still look open long after Wi-Fi drops in suspend.
 // Only consider the exact socket that previously answered a check.
 let verifiedSocket, lostSocket, restored=false;
 window.addEventListener("offline",()=>{
   lostSocket=verifiedSocket;
   restored=false;
 });
 window.addEventListener("online",()=>{restored=true});
 // Use only the current dashboard's rendered view tabs. Never query the
 // registry or infer permissions from the complete Lovelace configuration.
 function viewList(){
   const views=[];
   const base=location.pathname.split("/")[1];
   if(!base)return views;
   let root=document.querySelector("home-assistant");
   for(const tag of ["home-assistant-main","ha-panel-lovelace","hui-root"]){
     root=root?.shadowRoot?.querySelector(tag);
   }
   if(!root?.shadowRoot || root.lovelace?.editMode)return views;
   for(const tab of root.shadowRoot.querySelectorAll("ha-tab-group-tab[data-path]")){
     if(tab.hidden || tab.disabled || tab.hasAttribute("disabled") || tab.classList.contains("hide-tab") ||
        tab.getAttribute("aria-hidden")==="true" || tab.getAttribute("aria-disabled")==="true" ||
        tab.hasAttribute("aria-keyshortcuts"))continue;
     const id=tab.dataset.path;
     if(!id || /[\\/?#%]/.test(id) || id==="." || id==="..")continue;
     const name=(tab.getAttribute("aria-label")||tab.textContent||id).trim().slice(0,24);
     views.push({name,path:"/"+base+"/"+encodeURIComponent(id)});
     if(views.length===128)break;
   }
   return views;
 }
 function verified(ticket){
   verifiedSocket=ticket.socket;
   lostSocket=undefined;
   notify("online:"+ticket.epoch+":"+ticket.tab);
   if(config.includeViews){
     const report=()=>{
       if(verifiedSocket!==ticket.socket || !ticket.connection.connected)return;
       try{notify("views:"+ticket.epoch+":"+ticket.tab+":"+JSON.stringify(viewList()))}catch{}
     };
     report();
     setTimeout(report,1200);
   }
 }
 function retryStale(ticket,detail){
   const {connection,socket}=ticket;
   // Only the existing foreground polls can act. No timers during sleep.
   if(!detail.resuming || !restored || !socket || socket!==lostSocket ||
      socket!==connection.socket || !connection.connected || connection.closeRequested ||
      connection.suspendReconnectPromise || typeof connection.reconnect!=="function" ||
      ticket.answered || performance.now()-ticket.sent<2000)return false;
   lostSocket=verifiedSocket=undefined;
   notify("wake-socket-retry");
   try { connection.reconnect(true) } catch { /* Leave further retries to HA. */ }
   return true;
 }
 // CATALOG_AND_PANEL
 if(!config.private){
   // STANDARD_VIEW
   return;
 }
 // PRIVATE_VIEW
 // A cached picture is never proof that Home Assistant is reachable.
 // Confirm the selected view, then send a read-only request over HA's
 // authenticated WebSocket. Ignore replies for an older document or wake.
 let generation=0, pending, observedConnection;
 // HA can replace the socket inside the same connection object. Retire
 // the old attempt before the helper reacts to the readiness signal.
 function linkChanged(event){
   pending=undefined;
   notify(event);
 }
 window.addEventListener("clara-check", async ({detail})=>{
   if (!kioskPage() || !panelReady || !Number.isSafeInteger(detail?.epoch) ||
       detail.epoch<generation || ![0,1,2].includes(sectionFor(detail.tab))) return;
   if (generation===detail.epoch && pending && pending.card===activeCard?.host &&
       pending.connection===pending.card.h?.connection && pending.tab===detail.tab) {
     const ticket=pending;
     if(retryStale(ticket,detail) && pending===ticket)pending=undefined;
     return;
   }
   generation=detail.epoch;
   pending=undefined;
   let attempt;
   try {
     rememberTab(sectionFor(detail.tab));
     if (!restorePanel()) return;
     const card=activeCard.host, connection=card.h?.connection;
     if (connection && connection!==observedConnection) {
       observedConnection=connection;
       connection.addEventListener?.("reconnect-error",(_,code)=>{
         if(observedConnection===connection && code===2)notify("wake-auth-rejected");
       });
       connection.addEventListener?.("disconnected",()=>{
         if (observedConnection===connection) linkChanged("socket-down");
       });
       connection.addEventListener?.("ready",()=>{
         if (observedConnection===connection) linkChanged("socket-ready");
       });
     }
     if (!connection || connection.connected===false ||
         (!card.h.connected && connection.connected!==true)) return;
     attempt=pending={card,connection,socket:connection.socket,epoch:generation,tab:detail.tab,sent:performance.now()};
     const current=()=>pending===attempt && card===activeCard?.host && card.isConnected &&
       card.h?.connection===connection && connection.socket===attempt.socket &&
       connection.connected!==false && desiredTab===sectionFor(attempt.tab);
     let limit;
     try {
       await Promise.race([
         typeof connection.ping==="function" ? connection.ping() :
           connection.sendMessagePromise({type:"get_config"}),
         new Promise((_,reject)=>{limit=setTimeout(reject,4500)})
       ]);
     } finally { clearTimeout(limit) }
     attempt.answered=true;
     // The authenticated socket can answer before HA publishes its new
     // connected state to the card. Wait locally without sending more pings.
     for(const delay of [50,100,200,400]){
       if (!current() || card.h.connected) break;
       await new Promise(done=>setTimeout(done,delay));
     }
     if (current() && card.h.connected) verified(attempt);
   } catch { /* Qt retries without navigating away */ }
   finally { if (pending===attempt) pending=undefined }
 });
 window.addEventListener("offline",()=>linkChanged("network-down"));
 window.addEventListener("online",()=>linkChanged("network-ready"));
 notify("ready");
})()
