// V2 owns the Home child. Nickel retains its native USB, lock and power windows.
#include <QImageIOPlugin>
#include "home.h"
#include "primary.h"
namespace KoboHA {
bool enabled(){
    if(read(runtimeRoot+"enabled")!="native-1")return false;
    auto v=read("/mnt/onboard/.kobo/version").split(',');
    return v.size()>=4 && v.at(2)=="6.1.286258" && v.last().endsWith("0393")
        && read(base+"VERSION")=="0.1.0" && QFileInfo(base+"bin/content_shell").size()==121829916
        && QFileInfo(runtimeRoot+"panel").isExecutable() && QFileInfo(runtimeRoot+"private.so").isFile();
}
class Entry final : public QObject {
    OpenRequests requests{"/tmp/kobo-ha-open"};
    QPointer<Home> current;
    QTimer probe;
    QElapsedTimer first;
    bool joinRequested=false,cancelled=false,finished=false,manual=false;
    int attempts=0;
    static qint64 ms(){
        return qint64(read("/proc/uptime").split(' ').first().toDouble()*1000);
    }
    void find(){
        if(++attempts>90){probe.stop();manual=false;finished=true;return;}
        auto root=QApplication::activeWindow();
        if(!usable(root)||!enabled()||QFileInfo::exists("/tmp/kobrowser.state"))return;
        QWidget *page=nullptr;
        for(auto w:root->findChildren<QWidget*>()){
            if(w->inherits("HomePageView")&&w->isVisible()&&w->width()>=500&&w->height()>=700){page=w;break;}
        }
        if(!page)return;
        auto child=page->findChild<QWidget*>("koboHaWelcome",Qt::FindDirectChildrenOnly);
        if(child&&!child->property("koboNativeHome").toBool())return;
        if(!child){
            current=new Home(page);
            current->setProperty("koboNativeHome",true);
            if(!first.isValid())first.start();
        }else current=static_cast<Home*>(child);
        if(current->geometry()!=page->rect())current->setGeometry(page->rect());
        if(manual){
            manual=false;finished=true;
            current->show();current->raise();
        }
        if(Panel::current()){Panel::current()->restoreSoon();finished=true;}
        if(cancelled||finished||ms()<=0||ms()>120000||!current->autoOpen()||!current->isVisible()){
            finished=true;probe.stop();return;
        }
        if(!joinRequested && first.elapsed()>=3500 && !current->readyToOpen()){
            joinRequested=true;savedNetwork();
        }
        if(first.elapsed()>=7000 && current->readyToOpen()){
            finished=true;probe.stop();current->requestOpen();
        }
        if(first.elapsed()>45000){finished=true;probe.stop();}
    }
    void schedule(){
        if(!probe.isActive()){attempts=0;probe.start(550);QTimer::singleShot(50,this,[this]{if(probe.isActive())find();});}
    }
public:
    explicit Entry(QApplication *app):QObject(app){
        connect(&probe,&QTimer::timeout,this,[this]{find();});
        requests.listen([this]{
            if(!requests.take(ms()) || Panel::current() || QApplication::activeModalWidget())return;
            manual=true;schedule();
            QTimer::singleShot(1800,this,[this]{manual=false;});
        });
        app->installEventFilter(this);schedule();
    }
    bool eventFilter(QObject *target,QEvent *e)override{
        const auto type=e->type();
        if(!finished&&(type==QEvent::TouchBegin||type==QEvent::MouseButtonPress||type==QEvent::KeyPress))cancelled=true;
        if(type==QEvent::WindowActivate ||
           ((type==QEvent::Show||type==QEvent::Resize) && target->inherits("HomePageView")))schedule();
        if((type==QEvent::WindowActivate||type==QEvent::ZOrderChange)&&Panel::current()&&target->isWidgetType()){
            auto widget=static_cast<QWidget*>(target);
            if(widget->isWindow()||widget==current)Panel::current()->restoreSoon();
        }
        return false;
    }
};
}
class KoboHomeAssistantPlugin final : public QImageIOPlugin {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QImageIOHandlerFactoryInterface" FILE "v2.json")
public:
    KoboHomeAssistantPlugin(){
        auto app=QCoreApplication::instance();
        if(!app || KoboHA::read("/proc/self/comm")!="nickel")return;
        QTimer::singleShot(0,app,[]{
            auto gui=qobject_cast<QApplication*>(QCoreApplication::instance());
            if(!gui || gui->property("koboHaPlugin").toBool())return;
            gui->setProperty("koboHaPlugin",true);
            new KoboHA::Entry(gui);
        });
    }
    Capabilities capabilities(QIODevice*,const QByteArray&) const override{return {};}
    QImageIOHandler *create(QIODevice*,const QByteArray&) const override{return nullptr;}
};
#include "plugin.moc"
