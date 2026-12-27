// Native custom tabs use a new top-level document. The usual HA navigation
// inside a view can keep using its own history and WebSocket.
const selected=config.views.indexOf(location.href);
let installed=false, generation=0, pending, socket;
const instance=()=>document.querySelector("home-assistant");
const invalidate=signal=>{pending=null;notify(signal)};
function watchSocket(connection){
  if(socket===connection)return;
  socket=connection;
  connection.addEventListener?.("reconnect-error",(_,code)=>{
    if(socket===connection && code===2)notify("wake-auth-rejected");
  });
  for(const [name,label] of [["ready","socket-ready"],["disconnected","socket-down"]]){
    connection.addEventListener?.(name,()=>{if(socket===connection)invalidate(label)});
  }
}
function rendered(root){
  const main=root?.shadowRoot?.querySelector("home-assistant-main");
  return main?.isConnected && (main.getBoundingClientRect().height>0 || root.getBoundingClientRect().height>0 || main.shadowRoot?.firstElementChild?.getBoundingClientRect().height>0) && root.hass?.connection;
}
let attempts=0;
function locate(){
  const root=instance();
  if(rendered(root)){
    watchSocket(root.hass.connection);
    if(!installed){
      installed=true;
      readerTools();
      notify("connected");
      requestAnimationFrame(()=>requestAnimationFrame(()=>notify("dashboard")));
    }
  }else if(++attempts<200)setTimeout(locate,300);
  else notify("failed");
}
window.addEventListener("clara-check",async({detail})=>{
  if(!kioskPage() || !installed || detail?.tab!==selected ||
     !Number.isSafeInteger(detail.epoch)||detail.epoch<generation)return;
  const root=instance(), connection=root?.hass?.connection;
  if(!rendered(root)||!connection||connection.connected===false)return;
  watchSocket(connection);
  if(pending?.epoch===detail.epoch&&pending.connection===connection){
    const ticket=pending;
    if(retryStale(ticket,detail) && pending===ticket)pending=null;
    return;
  }
  generation=detail.epoch;
  const ticket=pending={epoch:generation,tab:selected,connection,socket:connection.socket,sent:performance.now()};
  let timeout;
  try{
    await Promise.race([
      connection.ping ? connection.ping() : connection.sendMessagePromise({type:"get_config"}),
      new Promise((_,reject)=>{timeout=setTimeout(reject,4500)})
    ]);
    if(ticket===pending && root===instance() && rendered(root) && root.hass.connection===connection &&
       connection.socket===ticket.socket && connection.connected!==false && (root.hass.connected||connection.connected===true))
      verified(ticket);
  }catch{}finally{clearTimeout(timeout);if(ticket===pending)pending=null}
});
addEventListener("offline",()=>invalidate("network-down"));
addEventListener("online",()=>invalidate("network-ready"));
notify("ready");
setTimeout(locate,100);
