#pragma once
#include <QtGlobal>
#ifdef __linux__
#include <dlfcn.h>
#endif

namespace KoboHA {
// Report the private browser's Wi-Fi use to Nickel's dedicated clock on
// 6.1.286258. Never synthesize input, block suspend, change reader settings
// or start a network request.
struct WifiActivity {
    using Instance=void *(*)();
    using Refresh=void (*)(void *);
    Instance instance=nullptr;
    Refresh refresh=nullptr;
    static WifiActivity resolve(){
#ifdef __linux__
        return {reinterpret_cast<Instance>(dlsym(RTLD_DEFAULT,"_ZN12WifiWatchdog14sharedInstanceEv")),
                reinterpret_cast<Refresh>(dlsym(RTLD_DEFAULT,"_ZN12WifiWatchdog23updateLastActivityToNowEv"))};
#else
        return {};
#endif
    }

    // Called on the Qt thread by the existing visible, verified panel poll.
    // One renewal after a delay is sufficient. Never queue catch-up work.
    enum Result { Waiting, Started, Renewed, Unavailable };
    qint64 next=0;
    bool started=false;
    void reset(){next=0;started=false;}
    Result tick(qint64 now,bool (*route)()){
        if(next<0 || now<next)return Waiting;
        if(!instance || !refresh){next=-1;return Unavailable;}
        if(!route()){next=now+2000;return Waiting;}
        next=now+45000;
        auto manager=instance();
        if(!manager)return Unavailable;
        refresh(manager);
        if(started)return Renewed;
        started=true;
        return Started;
    }
};
}
