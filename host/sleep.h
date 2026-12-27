#pragma once
#include <QElapsedTimer>
#include <QFile>
#include <QSaveFile>
#include <QTimer>
#ifdef __linux__
#include <dlfcn.h>
#endif

namespace KoboHA {
// Same native workflow as NickelMenu's power:sleep on the pinned firmware.
// No key injection or direct suspend. Missing symbols disable the option.
struct NickelSleep {
    using Manager=void *(*)();
    using Request=void (*)(void *);
    Manager instance=nullptr;
    Request request=nullptr;
    static NickelSleep resolve(){
#ifdef __linux__
        return {reinterpret_cast<Manager>(dlsym(RTLD_DEFAULT,"_ZN22N3PowerWorkflowManager14sharedInstanceEv")),
                reinterpret_cast<Request>(dlsym(RTLD_DEFAULT,"_ZN22N3PowerWorkflowManager12requestSleepEv"))};
#else
        return {};
#endif
    }
    bool available() const {return instance && request;}
    bool sleep() const {
        if(!available())return false;
        auto manager=instance();
        if(!manager)return false;
        request(manager);
        return true;
    }
};

inline int sleepDelay(const QByteArray &raw){
    for(int value:{0,15,30,60,120,300,600,1800,3600,10800,21600,43200,86400})
        if(raw==QByteArray::number(value))return value;
    return -1;
}

// Only the foreground Qt panel owns this clock. Rendering and server traffic
// never extend it. A timeout can make one request until wake or another touch.
struct IdleSleep {
    QTimer timer;
    QElapsedTimer inactivity;
    qint64 suspendedMs=0;
    NickelSleep power;
    QString file;
    int seconds=600;
    bool held=false;
    IdleSleep(NickelSleep native,const QString &path):power(native),file(path){
        timer.setSingleShot(true);
        timer.setTimerType(Qt::PreciseTimer);
        if(!power.available()){seconds=-1;return;}
        QFile f(file);
        if(f.open(QIODevice::ReadOnly) && f.size()<=8)
            seconds=qMax(0,sleepDelay(f.readAll().trimmed()));
    }
    // A network outage cannot put an unverified dashboard to sleep, but
    // reconnecting isn't a touch. Resume the original deadline on verification.
    void arm(){
        timer.stop();
        if(held || seconds<=0)return;
        if(!inactivity.isValid()){inactivity.start();suspendedMs=0;}
        timer.start(int(qMax<qint64>(1,seconds*1000-inactivity.elapsed()-suspendedMs)));
    }
    // While the panel stays in Eco the Qt timer counts awake time only.
    // Subtract the gap once, without rearming a disabled or fired timer.
    void suspended(qint64 gap){
        if(!timer.isActive() || gap<=0)return;
        suspendedMs+=gap;
        arm();
    }
    void reset(){inactivity.invalidate();arm();}
    void disconnected(){timer.stop();if(held)inactivity.invalidate();held=false;}
    void stop(){timer.stop();inactivity.invalidate();held=false;}
    void beginTouch(){stop();held=true;}
    void endTouch(){held=false;reset();}
    bool save(const QByteArray &raw){
        const int next=sleepDelay(raw);
        if(next<0 || !power.available())return false;
        if(next!=seconds){
            QSaveFile dest(file);
            const auto data=raw+'\n';
            if(!dest.open(QIODevice::WriteOnly) || dest.write(data)!=data.size() || !dest.commit())
                return false;
            seconds=next;
        }
        reset();
        return true;
    }
};
}
