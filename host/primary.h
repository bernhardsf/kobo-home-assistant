#pragma once
#include "panel.h"
#include <QFileSystemWatcher>
#include <QDir>
#include <QFileInfo>
#include <QApplication>
#include <QWidget>
#include <sys/stat.h>
#include <unistd.h>

namespace KoboHA {
// NickelMenu requests the native Home screen through a fixed script.
// Watch a private RAM directory, never the USB volume. Coalesce duplicate
// requests and remove expired ones, including those delayed by suspend.
class OpenRequests {
    QFileSystemWatcher watcher;
    QDir dir;
public:
    explicit OpenRequests(const QString &path):dir(path){}
    template<class Notify> bool listen(Notify notify){
        const auto path=QFile::encodeName(dir.path());
        ::mkdir(path.constData(),0700);
        struct stat info{};
        if(::lstat(path.constData(),&info)!=0 || !S_ISDIR(info.st_mode) ||
           info.st_uid!=geteuid() || (info.st_mode&077)!=0)return false;
        QObject::connect(&watcher,&QFileSystemWatcher::directoryChanged,&watcher,notify);
        return watcher.addPath(dir.path());
    }
    bool take(qint64 now){
        bool fresh=false;
        const auto names=dir.entryList({"open-*"},QDir::Dirs|QDir::NoSymLinks);
        for(const auto &name:names){
            bool ok=false;
            const auto sent=name.mid(5).toLongLong(&ok);
            if(dir.rmdir(name) && ok && sent>0 && now>0 && sent<=now+15 && now-sent<2000)
                fresh=true;
        }
        return fresh;
    }
};

// Never bring the app above a USB prompt, lock screen, or another page.
// The existing Welcome can be hidden after choosing Kobo Home explicitly.
inline QWidget *launchPage(){
    auto root=QApplication::activeWindow();
    if(!usable(root))return nullptr;
    for(auto page:root->findChildren<QWidget*>("koboHaWelcome")){
        if(!usable(page->parentWidget()))continue;
        if(page->isHidden())page->show();
        if(usable(page))return page;
    }
    return nullptr;
}
}
