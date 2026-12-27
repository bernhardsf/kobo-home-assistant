#pragma once
#include <QDir>
#include <QDateTime>
#include <algorithm>
#include <QImageReader>
#include <QSet>
#include <QVector>

namespace KoboHA {
// Nickel already chooses a random file from .kobo/screensaver. Switch
// membership only on Save. There is no timer or filesystem work at sleep.
struct Gallery {
    enum Mode { Default, Random, Single, Mixed };
    struct Item {
        QString name;
        bool active;
        qint64 size,stamp;
        QString prefix;
        bool operator==(const Item &b)const{
            return name==b.name&&active==b.active&&size==b.size&&stamp==b.stamp;
        }
        QString title()const{
            auto label=QFileInfo(name).completeBaseName();
            if(!prefix.isEmpty() && label.startsWith(prefix))label.remove(0,prefix.size());
            label.replace('-',' ').replace('_',' ');
            for(int i=0;i<label.size();++i)
                if(!i||label.at(i-1).isSpace())label[i]=label.at(i).toUpper();
            return label;
        }
    };
    QVector<Item> items;
    QString live,library,error;
    Mode mode=Default;
    int selected=-1;
    static constexpr int pageSize=6;
    QString path(const Item &item)const{return (item.active?live:library)+item.name;}
    QString summary()const{
        if(!error.isEmpty())return "Check files";
        if(mode==Single&&selected>=0)return items[selected].title();
        if(mode==Random)return QString("Random · %1").arg(items.size());
        if(mode==Mixed)return "Custom selection";
        return "Kobo default";
    }
    // No persisted file paths. Both directories belong to the same USB volume.
    void scan(const QString &root){
        *this=Gallery{};
        const auto base=QDir(root).canonicalPath()+"/";
        library=base+"sleep-images/";
        live=QDir::cleanPath(base+"../../../.kobo/screensaver")+"/";
        if(!base.endsWith("/.adds/kobrowser/v2/")||
           !QDir(QDir::cleanPath(live+"..")).exists()){
            error="Kobo storage is unavailable.";return;
        }
        const auto kobo=QDir::cleanPath(live+"..");
        if(QFileInfo(kobo).canonicalFilePath()!=kobo){
            error="Unexpected Kobo storage link.";return;
        }
        // Older installations used a shared prefix for custom artwork.
        QString prefix;
        QFile receipt(base+"queued.sha256");
        if(receipt.open(QIODevice::ReadOnly)){
            const auto slot=QString::fromLatin1(receipt.read(160)).trimmed().section("  ",1,1);
            if(slot.startsWith("lib") && slot.endsWith("-runtime-v2.so"))
                prefix=slot.mid(3).section('-',0,0)+"-";
        }
        int active=0;
        QSet<QString> names;
        for(const auto &folder:{live,library}){
            const auto dir=QDir(folder);
            QFileInfo info(dir.absolutePath());
            if(info.isSymLink()||(info.exists()&&(!dir.isReadable()||info.canonicalFilePath()!=dir.absolutePath()))){
                error="Cannot access the sleep image folders.";return;
            }
            const auto files=dir.entryInfoList(QDir::Files|QDir::System|QDir::NoDotAndDotDot);
            for(const auto &file:files){
                const auto name=file.fileName();
                const auto ext=file.suffix().toLower();
                if(name.startsWith('.'))continue;
                if(ext!="png"&&ext!="jpg"&&ext!="jpeg"){
                    if(folder==live&&QStringList{"gif","webp","bmp","tif","tiff"}.contains(ext)){
                        error="Move unsupported pictures out of .kobo/screensaver first.";return;
                    }
                    continue;
                }
                if(file.isSymLink()||!file.isFile()||names.contains(name.toCaseFolded())){
                    error="Check duplicate names or links in both folders.";return;
                }
                names.insert(name.toCaseFolded());
                items.append(Item{name,folder==live,file.size(),file.lastModified().toMSecsSinceEpoch(),prefix});
                if(folder==live)++active;
            }
        }
        std::sort(items.begin(),items.end(),[](const Item &a,const Item &b){
            return a.name.compare(b.name,Qt::CaseInsensitive)<0;
        });
        mode=!active?Default:active==1?Single:active==items.size()?Random:Mixed;
        if(mode==Single)for(int i=0;i<items.size();++i)if(items[i].active)selected=i;
    }
    QImage thumbnail(int index)const{
        const auto &item=items[index];
        if(item.size<=0||item.size>16*1024*1024)return {};
        QImageReader reader(path(item));
        reader.setAutoTransform(true);
        const auto size=reader.size();
        if(size.isEmpty()||qint64(size.width())*size.height()>12000000)return {};
        auto format=reader.format();
        if(format!="png"&&format!="jpeg"&&format!="jpg")return {};
        reader.setScaledSize(size.scaled(184,250,Qt::KeepAspectRatio));
        return reader.read();
    }
    bool wanted(int i)const{return mode==Random||(mode==Single&&i==selected);}
    // Recheck after any USB connection. A partial operation can be retried
    // from the actual files even if power failed before rollback.
    QString apply(const QString &root)const{
        Gallery now;now.scan(root);
        if(!error.isEmpty()||!now.error.isEmpty()||items!=now.items||
           live!=now.live||library!=now.library)return "Storage changed. Reopen the gallery.";
        if(mode==Mixed||(mode==Single&&(selected<0||selected>=items.size()))||
           (mode==Random&&items.isEmpty()))return "Choose a sleep screen first.";
        if(!QDir().mkpath(library)||!QDir().mkpath(live))return "Cannot create the sleep image folders.";
        QVector<int> moved;
        for(int i=0;i<items.size();++i){
            const auto &file=items[i];
            if(wanted(i)==file.active)continue;
            const auto target=(file.active?library:live)+file.name;
            if(!QFile::rename(path(file),target)){
                bool restored=true;
                while(!moved.isEmpty()){
                    const auto &old=items[moved.takeLast()];
                    if(!QFile::rename((old.active?library:live)+old.name,path(old)))restored=false;
                }
                return restored?"Could not move images. Check storage.":"Move interrupted. Reopen the gallery and save again.";
            }
            moved.append(i);
        }
        return {};
    }
};
}
