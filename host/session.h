// No Qt, timers, or device reads here. Only this reducer admits input.
// Activation requires a fresh HA reply AND a frame from this browser.
#pragma once
#include <cstdint>

struct Session {
    enum Phase { Connecting, Active, Paused, Failed, Closed };
    Phase phase=Connecting;
    int tab=0, count=3;
    std::uint64_t epoch=1;
    bool frame=false, reply=false;

    bool awake() const { return phase==Connecting || phase==Active; }
    bool accepts() const { return phase==Active; }
    void pause() {
        if(!awake())return;
        phase=Paused;
        reply=false;
        ++epoch;
    }
    void resume() {
        if(phase==Paused)phase=Connecting;
    }
    void reconnect(bool discard=false) {
        if(!awake())return;
        if(discard)frame=false;
        pause();
        resume();
    }
    bool choose(int choice) {
        if(!accepts() || choice<0 || choice>=count)return false;
        tab=choice;
        return true;
    }
    void ready(std::uint64_t forEpoch,int forTab) {
        if(!awake() || forEpoch!=epoch || forTab!=tab)return;
        reply=true;
        if(frame)phase=Active;
    }
    void painted() {
        if(!awake())return;
        frame=true;
        if(reply)phase=Active;
    }
    void fail() { if(phase!=Closed)phase=Failed; }
    void retry() {
        if(phase!=Failed)return;
        ++epoch;
        frame=reply=false;
        phase=Connecting;
    }
    void close() { phase=Closed; }
};
