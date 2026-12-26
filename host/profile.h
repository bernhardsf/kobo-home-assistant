#pragma once
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUrl>
#include <QUrlQuery>
#include <QRegularExpression>
#include <QDir>
#include <QPainter>
#include <QFileInfo>
#include <functional>
#include "release.h"
#ifdef __linux__
#include <dlfcn.h>
#endif

namespace Trial {
inline QByteArray preference(const QString &path){
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)||f.size()>32768)return {};
    return f.read(32768).trimmed();
}
inline bool persist(const QString &path,const QByteArray &value){
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly)&&f.write(value)==value.size()&&f.commit();
}
inline bool savedNetwork(){
#ifdef __linux__
    auto get=reinterpret_cast<void*(*)()>(dlsym(RTLD_DEFAULT,"_ZN23WirelessWorkflowManager14sharedInstanceEv"));
    auto join=reinterpret_cast<void(*)(void*)>(dlsym(RTLD_DEFAULT,"_ZN23WirelessWorkflowManager23connectWirelessSilentlyEv"));
    if(!get||!join)return false;
    auto manager=get();
    if(!manager)return false;
    join(manager);
#endif
    return true;
}
inline QString originOf(QString raw){
    raw=raw.trimmed();
    if(raw.contains(QRegularExpression("[\\\\@\\s%?#]")) || raw.size()>180)return {};
    QUrl url(raw,QUrl::StrictMode);
    if(!url.isValid() || url.host().isEmpty() || (url.scheme()!="http"&&url.scheme()!="https") ||
       (url.path()!="/"&&!url.path().isEmpty()) || url.port()==0)return {};
    if(url.port()==(url.scheme()=="https"?443:80))url.setPort(-1);
    url.setPath("");
    return QString::fromLatin1(url.toEncoded());
}
inline QString localPath(const QString &server,QString value){
    value=value.trimmed();
    if(value.isEmpty()||value.size()>512||value.contains(QRegularExpression("[\\\\\\s]"))||value.startsWith("//"))return {};
    QUrl u(value,QUrl::StrictMode);
    if(!u.isValid()||!u.userInfo().isEmpty()||!u.path().startsWith("/")||u.path().startsWith("//"))return {};
    if(!u.isRelative()){
        const auto origin=originOf(u.adjusted(QUrl::RemovePath|QUrl::RemoveQuery|QUrl::RemoveFragment).toString());
        if(origin.isEmpty()||origin!=server)return {};
    }
    if(u.path().contains(QRegularExpression("(^|/)\\.{1,2}(/|$)|[\\\\%]"))||
       u.path().contains(QRegularExpression("^/(auth|api|local|static)(/|$)")))return {};
    for(auto pair:QUrlQuery(u).queryItems())
        if(QStringList{"external_auth","token","access_token","refresh_token","code","authsig","password"}.contains(pair.first.toLower()))return {};
    return QString::fromLatin1(u.toEncoded(QUrl::RemoveScheme|QUrl::RemoveAuthority));
}
struct Profile {
    QString root;
    QJsonObject data;
    bool readable=true;
    explicit Profile(const QString &folder):root(folder){reload();}
    void reload(){
        const auto path=root+"profile.json";
        data=QJsonDocument::fromJson(preference(path)).object();
        readable=!QFileInfo::exists(path)||data.value("schema").toInt()==1;
    }
    bool save(QJsonObject updates){
        if(!readable)return false;
        updates.insert("schema",1);
        if(!persist(root+"profile.json",QJsonDocument(updates).toJson(QJsonDocument::Compact)))return false;
        data=updates;
        return true;
    }
    bool set(const QString &key,QJsonValue value){
        auto next=data;next.insert(key,value);return save(next);
    }
    QString value(const QString &key,const QString &fallback={})const{return data.value(key).toString(fallback);}
    bool option(const QString &key,bool fallback=true)const{return data.value(key).toBool(fallback);}
    QString mode()const{return value("mode","standard");}
    QString pref(const QString &key,const QString &fallback)const{
        const auto v=preference(root+"settings/"+key);
        return v.isEmpty()?fallback:QString::fromUtf8(v);
    }
    bool write(const QString &key,const QString &v){return persist(root+"settings/"+key,v.toUtf8()+'\n');}
    bool linked()const{
        const QString key=value("key");
        if(!readable||value("origin").isEmpty()||originOf(value("origin"))!=value("origin"))return false;
        if(key=="legacy")return preference(root+"legacy-origin")==value("origin").toUtf8()&&QFileInfo(root+"../ha-profile/.clara-grant").size()>0;
        return QRegularExpression("^[A-Za-z0-9_-]{32}$").match(key).hasMatch()&&QFileInfo(root+"session-"+key).size()>0;
    }
};
struct Navigation {
    bool legacy=true;
    QStringList labels;
    int first=0;
    bool resume=true;
    QString refresh="Changes";
    QString auth;
    std::function<void(bool)> done;
    static Navigation from(const QJsonObject &cfg){
        Navigation n;
        const auto mode=cfg.value("mode").toString();
        n.legacy=mode=="private";
        if(mode=="custom"){
            for(const auto &tab:cfg.value("tabs").toArray()){
                if(n.labels.size()==10)break;
                n.labels<<tab.toObject().value("name").toString();
            }
        }
        n.first=qBound(0,cfg.value("first").toInt(),n.count()-1);
        n.resume=cfg.value("resume").toBool(true);
        n.refresh=cfg.value("refresh").toString("Changes");
        return n;
    }
    int count()const{return legacy?3:qMax(1,int(labels.size()));}
    bool more()const{return labels.size()>3;}
    int span()const{return (more()?660:750)/qBound(1,int(labels.size()),3);}
    int hit(int x)const{
        if(legacy)return x/250;
        if(labels.isEmpty())return -1;
        if(more()&&x>=660)return 20;
        return qMin(x/span(),count()-1);
    }
    QRect row(int index)const{return {295,90+(index-3)*106,455,106};}
    void paint(QPainter &p,const QFont &original,int tab,bool expanded)const{
        p.save();
        const QColor ink("#122d38");
        QFont f=original;f.setPixelSize(29);f.setBold(true);
        p.setFont(f);p.fillRect(0,0,750,88,Qt::white);
        auto label=[&](QRect rect,QString name,bool selected){
            p.fillRect(rect,selected?ink:QColor(Qt::white));
            p.setPen(selected?QColor(Qt::white):ink);
            p.drawText(rect,Qt::AlignCenter,QFontMetrics(f).elidedText(name,Qt::ElideRight,rect.width()-22));
        };
        if(labels.isEmpty())label({0,0,732,88},"Home Assistant",false);
        for(int i=0;i<qMin(3,int(labels.size()));++i)
            label({i*span(),0,span(),88},labels[i],tab==i);
        if(more()){
            label({660,0,90,88},"",expanded||tab>=3);
            p.setBrush(p.pen().color());for(int y:{28,44,60})p.drawEllipse(QPoint(705,y),4,4);
            p.setBrush(Qt::NoBrush);
            if(expanded)for(int i=3;i<labels.size();++i){
                label(row(i),labels[i],tab==i);p.setPen(ink);p.drawRect(row(i).adjusted(0,0,-1,-1));
            }
        }
        p.restore();
    }
};
}
