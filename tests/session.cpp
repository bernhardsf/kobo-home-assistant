#include "session.h"
#include <cassert>
#include <cstdio>

int main(){
    Session s;
    assert(!s.accepts() && !s.choose(2));
    s.ready(1,0);
    assert(!s.accepts());
    s.painted();
    assert(s.accepts());
    for(int i=0;i<100;++i){
        const int tab=(i+1)%3;
        assert(s.choose(tab));
        auto old=s.epoch;
        s.pause();s.pause();
        assert(s.epoch==old+1 && !s.accepts());
        s.ready(s.epoch,tab);s.painted();
        assert(!s.accepts());
        s.resume();s.resume();
        s.ready(old,tab);
        s.ready(s.epoch,(tab+1)%3);
        assert(!s.accepts() && !s.choose(0));
        if(i%2==0){
            s.reconnect();
            s.ready(old+1,tab);
            assert(!s.accepts());
        }
        s.ready(s.epoch,tab);
        assert(s.accepts() && s.tab==tab);
    }
    s.fail();
    s.ready(s.epoch,s.tab);s.resume();
    assert(s.phase==Session::Failed);
    s.retry();
    assert(!s.frame && !s.accepts());
    s.painted();
    assert(!s.accepts());
    s.ready(s.epoch,s.tab);
    assert(s.accepts());
    s.close();s.fail();s.retry();s.painted();s.resume();s.ready(s.epoch,s.tab);
    assert(s.phase==Session::Closed);
    puts("100 simulated wake cycles, stale messages, retry and X passed.");
}
