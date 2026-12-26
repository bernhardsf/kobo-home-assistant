#include "home.h"
#include <cassert>
using namespace Trial;
static void wait(int ms=25){
    QEventLoop loop;
    QTimer::singleShot(ms,&loop,&QEventLoop::quit);
    loop.exec();
}
int main(int argc,char **argv){
    QApplication app(argc,argv);
    QTemporaryDir tmp;
    const auto folder=tmp.path()+"/";
    QDir().mkpath(folder+"settings");
    QWidget root;root.resize(1072,1448);
    root.show();root.activateWindow();wait(80);
    auto home=new Home(&root,folder);wait();
    auto snap=[&](QString name){
        auto result=root.grab().toImage();
        assert(result.size()==root.size());
        auto path=qEnvironmentVariable("KOBO_SCREENS");
        if(!path.isEmpty())assert(result.save(path+"/"+name+".png"));
        return result;
    };
    auto tap=[&](int x,int y){
        for(auto kind:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
            QMouseEvent event(kind,QPointF(x,y),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
            QApplication::sendEvent(home,&event);
        }
        wait();
    };
    const auto empty=snap("welcome");
    // The primary button is nearly square, with only the very tip softened.
    assert(empty.pixelColor(62,896).lightness()<100);
    assert(empty.pixelColor(59,893).lightness()>200);
    tap(921,44);tap(210,740);tap(830,762);tap(331,1321);
    assert(snap("after-battery")==empty);
    tap(351,1091);auto rooms=snap("demo");
    tap(200,705);auto lamp=snap("light");assert(lamp!=rooms);
    tap(902,641);assert(snap("light-off")!=lamp);
    tap(500,312);tap(400,653);snap("scenes");
    tap(728,303);tap(791,988);snap("climate");
    tap(919,308);snap("energy");
    tap(101,167);assert(snap("again")==empty);
    tap(470,947);snap("connect");
    tap(201,332);snap("keyboard");
    tap(121,175);tap(121,175);
    tap(301,1250);snap("settings");
    tap(190,649);snap("display");
    tap(535,435);assert(preference(folder+"settings/front-light-level")=="49");
    tap(210,747);snap("timers");tap(700,795);
    assert(preference(folder+"settings/sleep-seconds")=="3600");
    assert(!QFile::exists(folder+"profile.json"));
    assert(!Panel::current());
    delete home;
    QJsonArray tabs;
    for(int i=0;i<6;i++)tabs.append(QJsonObject{{"name",QStringList{"Floor plan","Scenes","Tesla","Lighting","Energy","Climate"}[i]},
                                      {"path","/view/"+QString::number(i)}});
    auto profile=QJsonObject{{"mode","custom"},{"tabs",tabs},{"path","/"},{"first",3},{"boot",true},{"origin","https://homeassistant.local:8123"},
                             {"account","Living room display"},{"key",QString(32,'a')}};
    assert(Profile(folder).save(profile));
    assert(persist(folder+"session-"+QString(32,'a'),"fixture"));
    home=new Home(&root,folder);wait();
    assert(home->autoOpen());snap("home");
    tap(249,1083);tap(315,463);snap("tabs");
    tap(130,1321);tap(770,321);snap("more");
    tap(409,506);tap(122,173);tap(260,534);snap("edit-tab");
    tap(100,171);tap(846,1017);snap("more-links");
    tap(304,543);tap(201,967);tap(801,1337);
    assert(Profile(folder).data.value("tabs").toArray().size()==5);
    assert(localPath("https://house","https://house/rooms/2")=="/rooms/2");
    for(auto url:{"//other.example/x","https://another.test/dashboard","/a/../b","/%2fhost","/api/services","/x?token=bad","/x\\test"})
        assert(localPath("https://house",url).isEmpty());
    assert(originOf("https://user:pass@host").isEmpty());
    assert(originOf("https://house:443/")=="https://house");
    assert(!Panel::current());
    puts("Qt welcome, settings, timers, local demo, links, overflow and offline navigation passed.");
}
