#pragma once
#include <QPainter>
#include "launch-image.h"

namespace KoboHA {
// The splash is visible only until the first verified frame. Native status
// and retry controls stay reachable if the page or Wi-Fi is unavailable.
struct Startup {
    enum Stage { Wifi, Opening, SignIn, Dashboard, Verify };
    Stage stage=Opening;
    bool route=false;

    static QRect progress(){return {200,936,672,110};}
    static QRect artwork(){return {56,306,960,540};}
    Stage visible() const {return route?stage:Wifi;}

    void paint(QPainter &p,const QRegion &damage,const ReaderLabels &labels) const {
        p.save();
        const QColor ink(16,46,61),blue(2,152,204);
        p.setPen(ink);
        if(damage.intersects(artwork())){
            static const auto logo=QImage::fromData(launchPng,sizeof(launchPng),"PNG");
            if(!logo.isNull())p.drawImage(artwork().topLeft(),logo);
            else{
                auto font=p.font();
                font.setPixelSize(52);
                font.setBold(true);
                p.setFont(font);
                p.drawText(artwork(),Qt::AlignCenter,"Home Assistant v2");
            }
        }
        if(damage.intersects(progress())){
            // The active segment names the current step, not elapsed time.
            const int step=visible();
            const auto bounds=progress();
            for(int i=0;i<5;++i){
                QRect segment(bounds.x()+i*136,bounds.y(),128,18);
                p.fillRect(segment,i==step?blue:ink);
                if(i>step)p.fillRect(segment.adjusted(2,2,-2,-2),Qt::white);
            }
            const char *captionText=labels.opening;
            switch(visible()){
            case Wifi: captionText=labels.wifi;break;
            case Opening: break;
            case SignIn: captionText=labels.signIn;break;
            case Dashboard: captionText=labels.dashboard;break;
            case Verify: captionText=labels.verify;break;
            }
            const auto label=QString::fromUtf8(captionText);
            auto font=p.font();
            font.setPixelSize(32);
            font.setBold(false);
            const auto caption=bounds.adjusted(0,29,-100,0);
            while(font.pixelSize()>18 && QFontMetrics(font).horizontalAdvance(label)>caption.width())
                font.setPixelSize(font.pixelSize()-1);
            p.setFont(font);
            p.drawText(caption,Qt::AlignLeft|Qt::AlignVCenter,label);
            font.setBold(true);
            font.setPixelSize(30);
            p.setFont(font);
            p.drawText(bounds.adjusted(0,29,0,0),Qt::AlignRight|Qt::AlignVCenter,QString("%1 / 5").arg(step+1));
        }
        p.restore();
    }
};
}
