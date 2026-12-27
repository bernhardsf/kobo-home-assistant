#pragma once
#include "panel.h"

// V1 owns the artwork. Qt owns input and receives battery samples from the
// v2 helper, so the two standalone v1 device functions stay unused here.
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "header.h"
#include "wifi_status.h"
#pragma GCC diagnostic pop

namespace KoboHA {
static_assert(WIDTH==widthPx && BAR==bar);
static_assert(sizeof(bar_codes)/sizeof(*bar_codes)==sizeof(readerLabels)/sizeof(*readerLabels));

inline bool Panel::onCharger(){
    return battery_read("/sys/class/power_supply").charging;
}
inline bool Panel::readerRoute(){
#ifdef __linux__
    return wifi_connected("/proc/net/route","/sys/class/net");
#else
    return true;
#endif
}

inline void Panel::paintEvent(QPaintEvent *event){
    QPainter p(surface);
    p.fillRect(event->rect(),Qt::white);
    p.setRenderHint(QPainter::Antialiasing);
    const auto text=[&](QRect area,const QString &label,int size,bool bold,const QImage *status=nullptr){
        if(status)area.adjust(WIFI,0,0,0);
        auto type=surface->font();
        type.setBold(bold);
        type.setPixelSize(size);
        while(size>18 && QFontMetrics(type).horizontalAdvance(label)>area.width()-10)
            type.setPixelSize(--size);
        p.setFont(type);
        if(status){
            // Center the original 24px icon and the translated label as one unit.
            const int x=area.x()+(area.width()-QFontMetrics(type).horizontalAdvance(label))/2-WIFI;
            waitingWifi=QRect(x,16,WIFI,56);
            p.drawImage(waitingWifi,*status,QRect(TABS,16,WIFI,56));
        }
        p.drawText(area,Qt::AlignCenter,label);
    };
    p.setPen(Qt::black);
    if(state.phase==Session::Failed){
        text({50,580,972,90},"Home Assistant",55,true);
        text({50,682,972,64},QString::fromUtf8(stopLabel(lastStop)),35,false);
        text({50,760,972,60},"Tap Retry or close with ×.",29,false);
    }else if(state.frame)p.drawImage(0,bar,image);
    else startup.paint(p,event->region(),*labels);
    if(typing)keys.paint(p,998);
    if(event->rect().y()>=bar&&!expanded)return;
    // Draw into a private strip. Never access the reader framebuffer.
    QImage strip(widthPx,bar,QImage::Format_Grayscale8);
    if(strip.isNull())return;
    bar_language=labels-readerLabels;
    paintedRoute=hasRoute();
    waitingWifi=QRect();
    const bool showTabs=!canRetry() && (state.accepts() || state.phase==Session::Paused || wakeCheck.isActive());
    const bool starting=!state.frame && state.phase==Session::Connecting;
    const bool withBadge=!authorizing() && (showTabs || (starting && !canRetry()));
    title({strip.bits(),int(strip.bytesPerLine()),1},state.frame?state.tab:-1,{charge,charging},paintedRoute,withBadge);
    p.drawImage(0,0,strip);
    const auto badge=[&](int x){
        p.save();
        p.setPen(QPen(Qt::black,2));
        p.setBrush(Qt::white);
        p.drawRect(x,29,30,30);
        text({x,27,31,34},QString(QChar::fromLatin1(policy.active(charging))),23,true);
        p.restore();
    };
    if(withBadge)badge(MODE_X);
    if(resting){
        p.fillRect(0,0,TABS,88,Qt::black);
        p.setPen(Qt::white);
        text({0,0,TABS,88},"Eco · Paused · Tap to reconnect",31,true);
        return;
    }
    if(showTabs){
        if(authorizing()){
            p.fillRect(0,0,968,88,Qt::white);
            text({10,0,660,88},nav.auth,30,true);
            text({680,0,280,88},typing?"Hide keyboard":"Keyboard",29,true);
            return;
        }
        if(!nav.legacy)nav.paint(p,surface->font(),state.tab,expanded,menuPage);
        return;
    }
    if(starting){
        // The logo and step label live below the bar. Leave room for the
        // original Wi-Fi and exit icons, even when retry becomes available.
        p.fillRect(0,0,TABS,BAR-2,Qt::white);
        if(canRetry()){
            p.fillRect(680,0,WIDTH-EXIT_SIZE-680,BAR-2,Qt::white);
            badge(696);
            p.drawImage(QRect(629,16,WIFI,56),strip,QRect(TABS,16,WIFI,56));
            p.fillRect(744,9,207,70,Qt::black);
            p.setPen(Qt::white);
            text({744,9,207,70},"Retry",32,true);
        }
        return;
    }
    // Keep the original close button and divider during loading or retry.
    p.fillRect(0,0,WIDTH-EXIT_SIZE,BAR-2,Qt::white);
    if(canRetry()){
        const char *label=state.phase==Session::Failed?"Kobo v2 paused":
            state.reply?"Waiting for display":!paintedRoute?"Waiting for Wi-Fi":"Waiting for Home Assistant";
        badge(12);
        text({64,0,650,bar-2},QString::fromUtf8(label),34,true,state.phase==Session::Failed?nullptr:&strip);
        p.fillRect(744,9,207,70,Qt::black);
        p.setPen(Qt::white);
        text({744,9,207,70},"Retry",32,true);
    }else{
        badge(12);
        text({64,0,890,bar-2},QString::fromUtf8(state.frame?labels->reconnecting:labels->opening),32,true,&strip);
    }
}
}
