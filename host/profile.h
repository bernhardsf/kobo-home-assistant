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
#include "welcome-art.h"
#ifdef __linux__
#include <dlfcn.h>
#endif

namespace KoboHA {
inline QByteArray preference(const QString &path){
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)||f.size()>65536)return {};
    return f.read(65536).trimmed();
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
    if(u.hasQuery()&&(u.query().isEmpty()||u.query().contains(';')))return {};
    for(auto pair:QUrlQuery(u).queryItems(QUrl::FullyDecoded))
        if(QStringList{"external_auth","token","access_token","refresh_token","code","authsig","password"}.contains(pair.first.toLower()))return {};
    const auto path=u.toEncoded(QUrl::RemoveScheme|QUrl::RemoveAuthority);
    return path.size()>512?QString():QString::fromLatin1(path);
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
        const auto raw=QJsonDocument(updates).toJson(QJsonDocument::Compact);
        if(raw.size()>65536||!persist(root+"profile.json",raw))return false;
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
inline void drawGlyph(QPainter &p,QRect r,QString name,bool inverse=false){
    static const auto img=[](){
        auto i=QImage::fromData(symbols,sizeof(symbols),"PNG").convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter brush(&i);
        brush.setCompositionMode(QPainter::CompositionMode_SourceIn);
        brush.fillRect(i.rect(),Qt::black);
        brush.end();
        return i;
    }();
    static const auto light=[](){auto i=img.copy();i.invertPixels();return i;}();
    int i=0;
    for(auto key:iconKeys){
        if(name==key){p.drawImage(r,inverse?light:img,QRect(i*48,0,48,48));return;}
        ++i;
    }
}
const QStringList tabIcons{"home","floor-plan","scenes","car","light","energy","climate","grid","sun","moon","link","none"};
const QStringList iconTitles{"Home","Floor plan","Scenes","Car","Light","Energy","Climate","Grid","Sun","Moon","Link","No icon"};
constexpr int maxPins=64;

// Construct a new allowlisted document, never merge a USB object into a profile.
inline QJsonObject tabFile(const QJsonObject &input,const QString &server){
    auto items=input.value("tabs").toArray();
    int first=input.value("first").toInt(input.contains("first")?-1:0);
    if(input.value("version").toInt()!=1||items.size()>maxPins||first<0||first>=items.size()||
       (input.contains("includeViews")&&!input.value("includeViews").isBool()))return {};
    QJsonArray clean;
    QStringList names,targets;
    for(const auto &entry:items){
        auto t=entry.toObject();
        auto name=t.value("name").toString().trimmed();
        auto path=localPath(server,t.value("path").toString());
        auto icon=t.contains("icon")?t.value("icon").toString():QString("link");
        int section=t.value("section").toInt(t.contains("section")?-1:0);
        auto target=QString::number(section)+":"+path;
        if(name.isEmpty()||name.size()>24||name.contains(QRegularExpression("[\\x00-\\x1f]"))||
           names.contains(name,Qt::CaseInsensitive)||path.isEmpty()||targets.contains(target)||
           !tabIcons.contains(icon)||section<0||section>3||(t.contains("section")&&!section))return {};
        names<<name;targets<<target;
        QJsonObject item{{"name",name},{"icon",icon},{"path",path}};
        if(section)item["section"]=section;
        clean.append(item);
    }
    return {{"version",1},{"tabs",clean},{"first",first},{"includeViews",input.value("includeViews").toBool()}};
}
inline QJsonObject tabDraft(QJsonObject profile){
    if(profile.value("mode")=="private"){
        const QStringList names{"Floor plan","Scenes","Tesla"};
        QJsonArray list;
        for(int i=0;i<3;++i)list.append(QJsonObject{{"name",names[i]},{"icon",tabIcons[i+1]},
            {"path",profile.value("path")},{"section",i+1}});
        if(profile.value("first").toInt()<0||profile.value("first").toInt()>2)profile["first"]=0;
        profile["mode"]="custom";profile["tabs"]=list;profile["includeViews"]=true;
    }
    return profile;
}
struct Navigation {
    bool legacy=true;
    QStringList labels,icons,panels;
    int first=0,pins=0;
    bool resume=true,includeViews=false;
    QString refresh="Changes";
    QString auth;
    std::function<void(bool)> done;
    static Navigation from(const QJsonObject &cfg){
        Navigation n;
        const auto mode=cfg.value("mode").toString();
        n.legacy=mode=="private";
        if(mode=="custom"){
            n.includeViews=cfg.value("includeViews").toBool();
            for(const auto &tab:cfg.value("tabs").toArray()){
                if(n.pins==maxPins)break;
                n.labels<<tab.toObject().value("name").toString();
                n.icons<<tab.toObject().value("icon").toString("link");
                const auto t=tab.toObject();
                n.panels<<(t.contains("section")?t.value("path").toString():QString());
                ++n.pins;
            }
        }
        n.first=qBound(0,cfg.value("first").toInt(),n.count()-1);
        n.resume=cfg.value("resume").toBool(true);
        n.refresh=cfg.value("refresh").toString("Changes");
        return n;
    }
    int count()const{return legacy?3:qMax(1,int(labels.size()));}
    int visible()const{return qMin(3,pins?pins:int(labels.size()));}
    bool more()const{return labels.size()>visible();}
    int span()const{return (more()?660:750)/qMax(1,visible());}
    // Move the active overflow tab into the last header slot. Keep saved
    // indices stable for commands, discovered views and wake verification.
    int tabAt(int slot,int active)const{
        const int last=visible()-1;
        if(last<0||active<=last||active>=labels.size()||slot<last||slot>active)return slot;
        return slot==last?active:slot-1;
    }
    int hit(int x,int active)const{
        if(legacy)return x/250;
        if(labels.isEmpty())return -1;
        if(more()&&x>=660)return 20;
        return 100+tabAt(qMin(x/span(),visible()-1),active);
    }
    int pages()const{return qMax(1,(int(labels.size())-visible()+3)/4);}
    int pageFor(int tab)const{return qBound(0,(tab-visible())/4,pages()-1);}
    QRect row(int slot)const{return {210,90+slot*106,540,106};}
    int pageRows(int page)const{return qBound(0,int(labels.size())-visible()-page*4,4);}
    QRect pager(int side,int page)const{return row(pageRows(page)).adjusted(180*side,0,-180*(2-side),0);}
    int menuHit(QPoint pt,int page,int active)const{
        for(int k=0;k<4;++k){
            int i=visible()+page*4+k;
            if(i<labels.size()&&row(k).contains(pt))return 100+tabAt(i,active);
        }
        if(page>0&&pager(0,page).contains(pt))return 24;
        if(page+1<pages()&&pager(2,page).contains(pt))return 25;
        return 21;
    }
    static QFont labelFont(QFont f,const QString &name,int width){
        f.setBold(true);
        for(int size=29;size>=25;--size){
            f.setPixelSize(size);
            if(QFontMetrics(f).horizontalAdvance(name)<=width)break;
        }
        return f;
    }
    void paint(QPainter &p,const QFont &original,int tab,bool expanded,int page=0,bool editing=false)const{
        const int active=editing?-1:tab;
        p.save();
        const QColor ink("#141414");
        p.fillRect(0,0,750,88,Qt::white);
        auto label=[&](QRect rect,QString name,bool selected,QString icon={}){
            p.fillRect(rect,selected?ink:QColor(Qt::white));
            p.setPen(selected?QColor(Qt::white):ink);
            bool glyph=!icon.isEmpty()&&icon!="none";
            const int width=rect.width()-(glyph?60:18);
            const auto f=labelFont(original,name,width);
            p.setFont(f);
            const auto fm=QFontMetrics(f);
            const auto t=fm.elidedText(name,Qt::ElideRight,width);
            if(glyph){
                int left=rect.x()+(rect.width()-fm.horizontalAdvance(t)-42)/2;
                drawGlyph(p,{left,rect.center().y()-16,32,32},icon,selected);
                rect.adjust(42,0,0,0);
            }
            p.drawText(rect,Qt::AlignCenter,t);
        };
        if(labels.isEmpty())label({0,0,732,88},"Home Assistant",false);
        for(int slot=0;slot<visible();++slot){
            const int i=tabAt(slot,active);
            label({slot*span(),0,span(),88},labels[i],tab==i,icons.value(i));
        }
        if(more()){
            label({660,0,90,88},"",expanded);
            p.setBrush(p.pen().color());for(int y:{28,44,60})p.drawEllipse(QPoint(705,y),4,4);
            p.setBrush(Qt::NoBrush);
            if(expanded){
                for(int k=0;k<4;++k){
                    int i=tabAt(visible()+4*page+k,active);
                    if(i>=labels.size())break;
                    label(row(k),labels[i],tab==i,icons.value(i));
                    p.setPen(ink);p.drawRect(row(k).adjusted(0,0,-1,-1));
                }
                if(pages()>1){
                    label(pager(0,page),page?"Previous":"",false);
                    label(pager(1,page),QString("%1 / %2").arg(page+1).arg(pages()),false);
                    label(pager(2,page),page+1<pages()?"Next":"",false);
                    p.drawRect(row(pageRows(page)).adjusted(0,0,-1,-1));
                }
            }
        }
        p.restore();
    }
};
}
