"""A recovered link can leave the pre-sleep WebSocket apparently open."""
def stale_socket(page, connection, tab):
    page.evaluate("""async ([conn,tab])=>{
      const check=(epoch,resuming=true)=>dispatchEvent(
        new CustomEvent('clara-check',{detail:{epoch,tab,resuming}}));
      const wait=()=>new Promise(done=>setTimeout(done,0));
      const assert=(ok,message)=>{if(!ok)throw Error(message)};
      const verified=epoch=>ops.includes('NONCE:online:'+epoch+':'+tab);
      const prior=Object.getOwnPropertyDescriptors(conn);
      const pending=[], attempts=[];
      let now=10000;
      Object.defineProperty(performance,'now',{configurable:true,value:()=>now});
      try{
        Object.assign(conn,{
          connected:true, socket:{},
          ping:()=>new Promise(resolve=>pending.push(resolve)),
          reconnect:force=>attempts.push(force)
        });
        check(30,false);pending.shift()();await wait();
        assert(verified(30),'missing initial verification');
        check(31);now+=2200;check(31);
        assert(!attempts.length,'forced a reconnect without losing Wi-Fi');
        pending.shift()();await wait();
        assert(verified(31),'healthy wake failed');
        dispatchEvent(new Event('offline'));
        check(32);now+=2500;check(32);
        assert(!attempts.length,'retried while offline');
        dispatchEvent(new Event('online'));
        pending.shift()();await wait();
        assert(!verified(32),'pre-link response unlocked controls');
        check(32);now+=1900;check(32);
        assert(!attempts.length,'retried too early');
        now+=150;check(32,false);
        assert(!attempts.length,'retried outside resume');
        check(32);check(32);now+=2500;check(32);
        assert(attempts.length===1 && attempts[0]===true,'expected exactly one forced reconnect');
        assert(ops.filter(x=>x==='NONCE:wake-socket-retry').length===1,'missing recovery log');
        conn.dispatchEvent(new Event('disconnected'));
        conn.socket={};
        conn.dispatchEvent(new Event('ready'));
        pending.splice(0).forEach(resolve=>resolve());await wait();
        assert(!verified(32),'late response unlocked controls');
        check(33);pending.shift()();await wait();
        assert(verified(33),'fresh authenticated response failed');
        dispatchEvent(new Event('offline'));dispatchEvent(new Event('online'));
        check(34);conn.socket={};now+=2500;check(34);pending.shift()();await wait();
        assert(attempts.length===1 && !verified(34),'replaced socket was disturbed');
      }finally{
        delete performance.now;
        for(const k of Object.keys(conn))if(!(k in prior))delete conn[k];
        Object.defineProperties(conn,prior);
      }
    }""", [page.evaluate_handle(connection),tab])
    print("Healthy wake, lost link, one stale socket retry and fresh verification passed.")
