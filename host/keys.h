#pragma once
#include "style.h"
#include <QStringList>

namespace KoboHA {
// The keyboard sends one key at a time. It has no history or clipboard.
struct Keyboard {
    bool shift=false,symbols=false;
    template<class Fn> void each(int y,Fn fn)const{
        QStringList lines=symbols?QStringList{"1234567890","!@#$%^&*()","-_=+[]{}~",";:'\",<>?\\|`"}:
                                  QStringList{"1234567890","qwertyuiop","asdfghjkl","zxcvbnm./:"};
        for(int r=0;r<4;++r){
            const auto line=shift?lines[r].toUpper():lines[r];
            int w=1056/line.size();
            for(int i=0;i<line.size();++i)fn(QRect(8+i*w,y+90*r,w-5,84),QString(line[i]));
        }
        QStringList keys{shift?"abc":"Shift",symbols?"ABC":"#+=","Space","Tab","Delete","Done"};
        for(int i=0;i<6;++i)fn(QRect(8+i*176,y+360,171,84),keys[i]);
    }
    void paint(QPainter &p,int y)const{
        p.fillRect(0,y-10,1072,460,Qt::white);
        auto f=p.font();f.setPixelSize(34);f.setBold(true);p.setFont(f);
        p.setPen(QPen(QColor("#122d38"),2));
        p.setBrush(Qt::white);
        each(y,[&](QRect r,QString k){drawControlFrame(p,r);p.drawText(r,Qt::AlignCenter,k);});
    }
    QString tap(QPoint pos,int y){
        QString k;
        each(y,[&](QRect r,QString key){if(r.contains(pos))k=key;});
        if(k=="Shift"||k=="abc"){shift=!shift;return {};}
        if(k=="#+="||k=="ABC"){symbols=!symbols;return {};}
        if(k=="Space")return " ";
        if(k=="Delete")return "Backspace";
        if(k.size()==1)shift=false;
        return k;
    }
};
}
