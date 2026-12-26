#pragma once
#include <QPainter>
#include "launch-image.h"

namespace Trial {
// The splash is visible only until the first verified frame. Native status
// and retry controls stay reachable if the page or Wi-Fi is unavailable.
struct Startup {
    enum Stage { Wifi, Opening, SignIn, Dashboard, Verify };
    Stage stage=Opening;
    bool route=false;

    static QRect progress(){return {200,936,672,110};}
    static QRect artwork(){return {56,306,960,540};}
    Stage visible() const {return route?stage:Wifi;}

    void paint(QPainter &p,const QRegion &damage,int language) const {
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
            static const char *const labels[][5]={
                {"Connecting to Wi-Fi…","Opening Home Assistant…","Signing in…","Loading dashboard…","Checking connection…"},
                {"WLAN wird verbunden…","Home Assistant wird geöffnet…","Anmeldung läuft…","Dashboard wird geladen…","Verbindung wird geprüft…"},
                {"Conectando al wifi…","Abriendo Home Assistant…","Iniciando sesión…","Cargando panel…","Comprobando conexión…"},
                {"Wi-Fi に接続中…","Home Assistant を起動中…","ログイン中…","ダッシュボードを読み込み中…","接続を確認中…"},
                {"Connexion au Wi-Fi…","Ouverture de Home Assistant…","Identification…","Chargement du tableau de bord…","Vérification de la connexion…"},
                {"Connessione al Wi-Fi…","Apertura di Home Assistant…","Accesso in corso…","Caricamento della plancia…","Verifica della connessione…"}
            };
            const int step=visible();
            const auto bounds=progress();
            for(int i=0;i<5;++i){
                QRect segment(bounds.x()+i*136,bounds.y(),128,18);
                p.fillRect(segment,i==step?blue:ink);
                if(i>step)p.fillRect(segment.adjusted(2,2,-2,-2),Qt::white);
            }
            const auto label=QString::fromUtf8(labels[language][step]);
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
