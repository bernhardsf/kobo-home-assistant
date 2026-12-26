(()=>{
 const config=PROFILE_CONFIG;
 if (self!==top || location.origin!==config.origin || !config.views.includes(location.href)) return;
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
 function verified(ticket){
   verifiedSocket=ticket.socket;
   lostSocket=undefined;
   notify("online:"+ticket.epoch+":"+ticket.tab);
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
       detail.epoch<generation || ![0,1,2].includes(detail.tab)) return;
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
     rememberTab(detail.tab);
     if (!restorePanel()) return;
     const card=activeCard.host, connection=card.h?.connection;
     if (connection && connection!==observedConnection) {
       observedConnection=connection;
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
       connection.connected!==false && desiredTab===attempt.tab;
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
