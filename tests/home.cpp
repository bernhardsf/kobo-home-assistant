#include "home.h"
#include <cassert>
using namespace KoboHA;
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
    // Ignore the clock when comparing screens after navigation.
    auto body=[](const QImage &img){return img.copy(0,100,1072,1348);};
    const auto empty=snap("welcome");
    // The primary button is nearly square, with only the very tip softened.
    assert(empty.pixelColor(62,896).lightness()<100);
    assert(empty.pixelColor(59,893).lightness()>200);
    tap(921,44);tap(210,740);tap(830,762);tap(331,1321);
    assert(body(snap("after-battery"))==body(empty));
    tap(351,1091);auto rooms=snap("demo");
    tap(200,705);auto lamp=snap("light");assert(lamp!=rooms);
    tap(902,641);assert(snap("light-off")!=lamp);
    tap(500,312);tap(400,653);snap("scenes");
    tap(728,303);tap(791,988);snap("climate");
    tap(919,308);snap("energy");
    tap(101,167);assert(body(snap("again"))==body(empty));
    tap(470,947);snap("connect");
    tap(201,332);snap("keyboard");
    tap(121,175);tap(121,175);
    tap(301,1250);snap("settings");
    tap(190,960);snap("display");
    tap(535,435);assert(preference(folder+"settings/front-light-level")=="49");
    tap(210,747);snap("timers");tap(700,795);
    assert(preference(folder+"settings/sleep-seconds")=="3600");
    assert(!QFile::exists(folder+"profile.json"));
    assert(!Panel::current());
    delete home;
    // Existing Nickel artwork and USB additions share one gallery. Only
    // Save may change the live set. No personal artwork is used here.
    const auto local=folder+"reader/.adds/kobrowser/v2/";
    const auto library=local+"sleep-images/";
    const auto live=folder+"reader/.kobo/screensaver/";
    assert(QDir().mkpath(live)&&QDir().mkpath(library));
    QImage picture(107,144,QImage::Format_RGB32);
    for(int i=0;i<7;++i){
        picture.fill(QColor(20*i,120,160));
        assert(picture.save((i?library:live)+QString::number(i)+(i==6?".jpg":".png")));
    }
    assert(persist(live+"other.txt","keep"));
    assert(persist(library+"._1.png","ignore"));
    assert(persist(local+"queued.sha256",QByteArray(64,'a')+"  libsample-runtime-v2.so\n"));
    assert(picture.save(library+"sample-sunset.jpg"));
    Gallery gallery;gallery.scan(local);
    assert(gallery.items.last().title()=="Sunset");
    assert(QFile::remove(library+"sample-sunset.jpg"));
    gallery.scan(local);
    assert(gallery.items.size()==7&&gallery.mode==Gallery::Single&&gallery.selected==0);
    assert(!gallery.thumbnail(6).isNull());
    home=new Home(&root,local);wait();
    tap(301,1250);tap(310,1082);tap(300,809);wait(146);snap("gallery");
    tap(824,1206);tap(196,601);snap("gallery-selected");tap(100,170);
    gallery.scan(local);assert(gallery.selected==0);
    tap(300,809);tap(824,1206);tap(196,601);tap(770,1340);wait(210);
    gallery.scan(local);assert(gallery.selected==6&&QFile::exists(live+"6.jpg"));
    tap(300,809);tap(505,324);tap(770,1340);wait(300);
    gallery.scan(local);assert(gallery.mode==Gallery::Random&&gallery.items.size()==7);
    tap(300,809);tap(150,324);tap(770,1340);wait(200);
    gallery.scan(local);assert(gallery.mode==Gallery::Default&&gallery.items.size()==7);
    assert(preference(live+"other.txt")=="keep"&&preference(library+"._1.png")=="ignore");
    // Invalid files cannot be enabled, and stale scans cannot overwrite a different file.
    assert(persist(library+"bad.png","not a picture"));
    tap(300,809);tap(505,324);tap(770,1340);wait(310);
    gallery.scan(local);assert(gallery.mode==Gallery::Default&&gallery.thumbnail(7).isNull());
    assert(persist(live+"0.png","different"));
    gallery.mode=Gallery::Random;
    assert(!gallery.apply(local).isEmpty()&&preference(live+"0.png")=="different");
    gallery.scan(local);assert(!gallery.error.isEmpty());
    delete home;
    QJsonArray tabs;
    for(int i=0;i<6;i++)tabs.append(QJsonObject{{"name",QStringList{"Floor plan","Scenes","Tesla","Lighting","Energy","Climate"}[i]},
                                      {"path","/view/"+QString::number(i)}});
    auto profile=QJsonObject{{"mode","custom"},{"tabs",tabs},{"path","/"},{"first",3},{"boot",true},{"origin","https://homeassistant.local:8123"},
                             {"account","Living room display"},{"key",QString(32,'a')}};
    assert(Profile(folder).save(profile));
    assert(persist(folder+"session-"+QString(32,'a'),"fixture"));
    home=new Home(&root,folder);wait();
    assert(home->autoOpen());const auto linked=snap("home");
    // Simulate Nickel's bottom navigation and a narrower portrait host.
    // The dark open button must keep equal scales, with tappable edges
    // that agree with the paint, even after restoring the full display.
    for(const QSize size:{QSize(1072,1336),QSize(940,1448)}){
        root.resize(size);home->setGeometry(root.rect());wait();
        const auto fitted=snap(size.width()==1072?"home-short":"home-narrow");
        const auto scale=qMin(size.width()/1072.,size.height()/1448.);
        const auto dx=(size.width()-1072*scale)/2,dy=(size.height()-1448*scale)/2;
        const int left=qRound(dx+60*scale),mid=qRound(dy+684*scale);
        assert(fitted.pixelColor(left-5,mid).lightness()>240);
        assert(fitted.pixelColor(left+5,mid).lightness()<100);
        assert(fitted.pixelColor(size.width()-left-5,mid).lightness()<100);
        assert(fitted.pixelColor(size.width()-left+5,mid).lightness()>240);
        // The previous independent X/Y mapping would open Settings here.
        const int row=qRound(dy+834*scale);
        if(size.width()==1072){
            tap(left-10,row);
            assert(body(root.grab().toImage())==body(fitted));
        }
        tap(left+5,row);
        assert(body(root.grab().toImage())!=body(fitted));
        tap(qRound(dx+100*scale),qRound(dy+164*scale));
        assert(body(root.grab().toImage())==body(fitted));
    }
    root.resize(1072,1448);home->setGeometry(root.rect());wait();
    assert(body(root.grab().toImage())==body(linked));
    tap(935,1200);assert(body(snap("power"))!=body(linked));
    tap(500,1146);assert(body(snap("cancel-power"))==body(linked));
    tap(200,956);assert(body(snap("launched-demo"))==body(rooms));
    tap(101,167);assert(body(snap("return-home"))==body(linked));
    tap(249,835);const auto settings=snap("connected-settings");
    assert(body(settings)!=body(linked));
    for(auto y:{397,519,641,900,1022,1144,1266,1388}){
        assert(settings.pixelColor(72,y-1).lightness()<210);
    }
    tap(655,48);auto battery=snap("brightness");
    tap(864,1070);
    assert(preference(folder+"settings/power-mode")=="E1");
    tap(800,1190);
    assert(preference(folder+"settings/power-mode")=="E0");
    tap(800,1190);tap(525,1070);
    assert(preference(folder+"settings/power-mode")=="B1");
    tap(490,1328);assert(body(snap("after-brightness"))==body(settings));
    tap(935,48);assert(body(snap("battery"))==body(battery));tap(100,164);
    tap(970,455);snap("connection");tap(100,164);
    tap(960,700);snap("startup");tap(501,340);assert(!home->autoOpen());
    tap(500,340);assert(home->autoOpen());tap(100,164);
    tap(310,1082);snap("sleep");tap(490,510);assert(!Profile(folder).option("resume"));
    tap(490,510);tap(100,164);
    tap(190,1210);snap("language");tap(100,164);
    tap(190,1322);snap("system");tap(100,164);
    assert(body(snap("after-options"))==body(settings));
    tap(315,574);snap("tabs");
    tap(130,1321);tap(865,321);snap("more");
    tap(409,506);tap(122,173);tap(260,554);snap("edit-tab");
    tap(100,171);tap(864,561);snap("more-links");
    tap(407,657);tap(201,1040);tap(801,1337);
    assert(Profile(folder).data.value("tabs").toArray().size()==5);
    delete home;
    profile["mode"]="private";profile["first"]=0;profile["reader"]=true;
    profile["account"]="Kobo";
    profile["origin"]="https://a-long-server-address-for-the-test.example.test:8123";
    assert(Profile(folder).save(profile));
    home=new Home(&root,folder);wait();
    snap("reader-home");
    tap(210,835);snap("reader-settings");
    tap(200,455);const auto longServer=snap("long-address");
    // On a two-line row the value starts below the label.
    bool secondLine=false;
    for(int y=352;y<392;y++)for(int x=60;x<280;x++)
        if(longServer.pixelColor(x,y).lightness()<150)secondLine=true;
    assert(secondLine);
    tap(100,164);tap(140,164);
    tap(200,835);tap(212,586);snap("reader-draft");
    tap(712,1034);
    auto exported=QJsonDocument::fromJson(preference(folder+"tabs-export.json")).object();
    assert(exported.size()==4&&exported["version"].toInt()==1&&exported["tabs"].toArray().size()==3);
    assert(exported["tabs"].toArray().at(2).toObject()["section"].toInt()==3);
    assert(!exported.contains("key")&&!exported.contains("origin"));
    assert(Profile(folder).mode()=="private");
    auto bad=exported;
    bad["tabs"]=QJsonArray{QJsonObject{{"name","Unsafe"},{"path","//another.test"}}};
    bad["first"]=0;
    assert(tabFile(bad,"https://home.test").isEmpty());
    auto saved=preference(folder+"profile.json");
    assert(persist(folder+"tabs.json","{"));
    tap(231,1040);assert(preference(folder+"profile.json")==saved);
    auto rows=exported["tabs"].toArray();
    for(int i=3;i<64;++i)rows.append(QJsonObject{{"name","Tab "+QString::number(i)},{"path","/dashboard/"+QString::number(i)}});
    exported["tabs"]=rows;exported["first"]=63;
    exported["key"]="ignore";
    assert(persist(folder+"tabs.json",QJsonDocument(exported).toJson()));
    tap(244,1030);tap(830,552);snap("last-page");
    tap(460,772);snap("previous-page");tap(240,1100);
    tap(910,769);tap(252,1303);tap(103,343); // Previous, then index 48
    tap(710,1335);
    auto after=Profile(folder);
    assert(after.data["tabs"].toArray().size()==64 && after.data["first"].toInt()==48);
    assert(after.linked()&&after.mode()=="custom");
    tap(235,837);tap(213,572);tap(212,551);tap(863,566);tap(715,490);
    tap(610,916);tap(744,488); // Move from 1 to 4, preserving the default.
    tap(719,1320);tap(755,1330);
    assert(Profile(folder).data["tabs"].toArray().at(3).toObject()["icon"]=="car");
    tap(300,1082);assert(!home->isVisible());
    assert(localPath("https://house","https://house/rooms/2")=="/rooms/2");
    for(auto url:{"//other.example/x","https://another.test/dashboard","/a/../b","/%2fhost","/api/services","/x?token=bad","/x?%74oken=bad","/x\\test"})
        assert(localPath("https://house",url).isEmpty());
    assert(originOf("https://user:pass@host").isEmpty());
    assert(originOf("https://house:443/")=="https://house");
    assert(!Panel::current());
    puts("Qt welcome, settings, timers, local demo, links, overflow and offline navigation passed.");
}
