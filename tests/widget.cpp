#include "toolbar.h"
#include "entry.h"
#include "primary.h"
#include <cassert>
#include <cstdio>
using namespace Trial;

static void wait(int ms){
    QEventLoop loop;
    QTimer::singleShot(ms,Qt::PreciseTimer,&loop,&QEventLoop::quit);
    loop.exec();
}
static void tap(QWidget *panel,int x,int y){
    QMouseEvent down(QEvent::MouseButtonPress,QPointF(x,y),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(panel,&down);
    QMouseEvent up(QEvent::MouseButtonRelease,QPointF(x,y),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
    QApplication::sendEvent(panel,&up);
}
// Compare the actual composited Qt header against a v1 framebuffer.
static void compareHeader(const QImage &screen,int tab){
    QImage reference(WIDTH,BAR,QImage::Format_Grayscale8);
    bar_language=0;
    title({reference.bits(),int(reference.bytesPerLine()),1},tab,{56,0},1,false);
    // Only the status area changes. Preserve every tab and exit pixel.
    for(int y=0;y<BAR;++y)for(int x=0;x<WIDTH;++x)
        if(x<TABS || x>=WIDTH-EXIT_SIZE)assert(screen.pixel(x,y)==reference.pixel(x,y));
    assert(screen.pixelColor(MODE_X,38).lightness()<128);
    // Both icons retain their original pixels. Only their centers move.
    for(int y=16;y<72;++y){
        for(int x=-17;x<=17;++x)
            assert(screen.pixel(WIFI_CENTER+x,y)==reference.pixel(TABS+WIFI/2+x,y));
        for(int x=0;x<50;++x)
            assert(screen.pixel(TABS+85+x,y)==reference.pixel(METER_X+12+x,y));
        for(int x=WIDTH-EXIT_SIZE-72;x<WIDTH-EXIT_SIZE;++x)
            assert(screen.pixel(x,y)==reference.pixel(x,y));
    }
    const auto preview=qEnvironmentVariable("KOBO_HEADER_PREVIEW");
    if(!preview.isEmpty() && tab==1){
        assert(screen.copy(0,0,WIDTH,BAR).save(preview));
        assert(reference.save(preview+".v1.png"));
    }
}
class Welcome : public QWidget {
public:
    using QWidget::QWidget;
    int paints=0;
    void paintEvent(QPaintEvent *) override { ++paints; }
};
class PaintWatch : public QObject {
public:
    QRect area;
    QRegion damage;
    bool eventFilter(QObject *,QEvent *event) override{
        if(event->type()==QEvent::Paint){
            area|=static_cast<QPaintEvent*>(event)->rect();
            damage|=static_cast<QPaintEvent*>(event)->region();
        }
        return false;
    }
};
static void checkLogHistory(){
    QTemporaryDir temp;
    assert(temp.isValid());
    const QString root=temp.path()+"/";
    QFile current(root+"session.log");
    assert(current.open(QIODevice::WriteOnly));
    current.close();
    for(int i=1;i<=7;++i){
        assert(beginSessionLog(root));
        assert(read(current.fileName()).startsWith("0 session v" KOBO_RELEASE " "));
        assert(current.open(QIODevice::Append));
        assert(current.write(QByteArray::number(i))==1);
        current.close();
        for(int n=1;n<=4;++n){
            const auto path=root+QString("session.%1.log").arg(n);
            assert(QFile::exists(path)==(i>n));
            if(i>n)assert(read(path).endsWith("\n"+QByteArray::number(i-n)));
        }
        assert(!QFile::exists(root+"session.5.log"));
    }
    const auto blocker=root+"session.2.log";
    assert(QFile::remove(blocker) && QDir().mkdir(blocker));
    assert(!beginSessionLog(root));
    assert(read(current.fileName()).endsWith("\n7"));
    assert(read(root+"session.4.log").endsWith("\n3"));
}
int main(int argc,char **argv){
    QApplication app(argc,argv);
    checkLogHistory();
    for(int percent:{-1,0,7,56,99,100})for(int charging:{0,1})for(int online:{0,1}){
        QImage original(WIDTH,BAR,QImage::Format_Grayscale8),current(WIDTH,BAR,QImage::Format_Grayscale8);
        for(auto im:{&original,&current})
            title({im->bits(),int(im->bytesPerLine()),1},0,{percent,charging},online,im==&current);
        for(int y=16;y<72;++y){
            for(int x=-17;x<=17;++x)
                assert(current.pixel(WIFI_CENTER+x,y)==original.pixel(TABS+WIFI/2+x,y));
            for(int x=0;x<50;++x)
                assert(current.pixel(TABS+85+x,y)==original.pixel(METER_X+12+x,y));
            for(int x=WIDTH-EXIT_SIZE-(percent==100?86:72);x<WIDTH-EXIT_SIZE-12;++x)
                assert(current.pixel(x+(percent==100?6:0),y)==original.pixel(x,y));
            for(int x:{TABS+42,TABS+81,TABS+136,WIDTH-EXIT_SIZE-2})
                assert(current.pixelColor(x,y)==Qt::white);
        }
    }
    {
        QTemporaryDir dir;
        PowerPolicy mode(dir.filePath("power-mode"));
        assert(mode.choice=="B1" && mode.active(true)=='P');
        assert(mode.pace(false,29999)==PowerPolicy::Fast);
        assert(mode.pace(false,30000)==PowerPolicy::Quiet);
        assert(mode.pace(false,600000)==PowerPolicy::Quiet);
        assert(mode.save("E1") && mode.pace(true,300000)==PowerPolicy::Fast);
        assert(mode.pace(false,299999)==PowerPolicy::Quiet);
        assert(mode.pace(false,300000)==PowerPolicy::Rest);
        assert(mode.save("E0") && mode.pace(true,300000)==PowerPolicy::Rest);
        assert(!mode.save("X0") && PowerPolicy(mode.path).choice=="E0");
        assert(mode.save("P0") && mode.pace(false,600000)==PowerPolicy::Fast);
    }
    QWidget root;
    root.resize(1072,1448);
    // The real Welcome lives inside Nickel's HomePageView.
    QWidget home(&root);
    home.setGeometry(root.rect());
    Welcome welcome(&home);
    welcome.setObjectName("vineaWelcome");
    welcome.setGeometry(root.rect());
    root.show();
    root.activateWindow();
    wait(55);
    assert(usable(&welcome));
    // Check the same visibility/USB guard as the shared launcher.
    welcome.hide();
    assert(launchPage()==&welcome && welcome.isVisible());
    home.hide();
    assert(!launchPage());
    home.show();
    {
        QWidget usb(&root,Qt::Dialog);
        usb.setWindowModality(Qt::ApplicationModal);
        usb.show();
        wait(30);
        assert(!launchPage());
    }
    root.activateWindow();
    wait(50);
    assert(launchPage()==&welcome);
    {
        QTemporaryDir tmp;
        assert(tmp.isValid());
        const auto path=tmp.path()+"/requests";
        OpenRequests requests(path);
        int launches=0;
        assert(requests.listen([&]{if(requests.take(42000))++launches;}));
        QDir dir(path);
        assert(dir.mkdir("open-10000") && dir.mkdir("open-45000") && dir.mkdir("open-invalid"));
        // macOS can coalesce notifications. Observe the stale batch being
        // consumed before creating the fresh requests. Keep simulated time fixed.
        for(int i=0;i<60 && dir.exists("open-invalid");i++)wait(50);
        assert(!dir.exists("open-invalid") && launches==0);
        assert(dir.mkdir("open-41900") && dir.mkdir("open-42000"));
        for(int i=0;i<60 && launches==0;i++)wait(50);
        assert(launches==1 && !requests.take(42000));
        const auto link=tmp.path()+"/unsafe";
        assert(QFile::link(path,link));
        OpenRequests unsafe(link);
        assert(!unsafe.listen([]{}));
    }
    static bool linked=true;
    auto route=[](){return linked;};
    static int updates=0;
    WifiActivity wifi{[]()->void*{return &updates;},[](void *p){++*static_cast<int*>(p);}};
    assert(WifiActivity{}.tick(0,route)==WifiActivity::Unavailable);
    auto missing=wifi;
    missing.instance=[]()->void*{return nullptr;};
    assert(missing.tick(0,route)==WifiActivity::Unavailable);
    auto timer=wifi;
    for(int ms=0;ms<=360000;ms+=400){
        timer.tick(ms,route);
        assert(updates==1+ms/45200);
    }
    linked=false;
    assert(timer.tick(410000,route)==WifiActivity::Waiting && updates==8);
    linked=true;
    assert(timer.tick(412000,route)==WifiActivity::Renewed && updates==9);
    timer.reset();
    assert(timer.tick(412001,route)==WifiActivity::Started && updates==10);
    updates=0;
    QPointer<Panel> owner=new Panel(&welcome,QString::fromLocal8Bit(argv[1]),{},"sleep-seconds",route,wifi);
    QPointer<QWidget> panel=root.findChild<QWidget*>("vineaV2");
    assert(panel);
    for(int i=0;i<60 && !read("events").contains("resume 1 0");i++)wait(50);
    wait(150);
    owner->restoreSoon();
    wait(50);
    assert(updates==1);
    auto snap=root.grab().toImage();
    compareHeader(snap,0);
    tap(panel,375,40);
    compareHeader(root.grab().toImage(),1);
    assert(snap.pixelColor(51,200)==QColor::fromRgb(82,170,173));
    assert(snap.pixelColor(51,90)==QColor(Qt::red));
    assert(snap.pixelColor(51,1447)==QColor(Qt::green));
    tap(panel,51,90);
    tap(panel,51,1447);
    wait(80);
    assert(read("events").contains("down 51 0\nup 51 0"));
    assert(read("events").contains("down 51 1357\nup 51 1357"));
    tap(panel,650,40);
    compareHeader(root.grab().toImage(),2);
    tap(panel,576,222);
    wait(80);
    assert(read("events").contains("tab 2\nactivity\ndown 576 132\nup 576 132"));
    // Raising HomePageView leaves the v2 sibling visible but underneath it.
    // Drain the *first* pending screen update before any timer can run.
    QFile delay("delay-wake");
    assert(delay.open(QIODevice::WriteOnly));
    delay.close();
    welcome.paints=0;
    home.raise();
    QCoreApplication::sendPostedEvents(&root,QEvent::UpdateRequest);
    assert(welcome.paints==0 && root.childAt(520,650)==panel);
    // Keep the selected tab through a routine wake check. A delayed reply
    // must expose the warning even without a fresh frame from the browser.
    wait(100);
    compareHeader(root.grab().toImage(),2);
    tap(panel,456,420);
    wait(1300);
    assert(root.grab().toImage().pixelColor(600,86)==QColor(Qt::white));
    // A Wi-Fi transition must repaint only the status icon while the HA
    // response is held. Grabbing the window alone would force a new paint.
    const auto waiting=root.grab().toImage().copy(0,0,WIDTH,BAR);
    PaintWatch watcher;
    panel->installEventFilter(&watcher);
    linked=false;
    wait(550);
    const auto icon=watcher.area;
    assert(icon.size()==QSize(WIFI,56) && icon.x()>0 && icon.right()<WIDTH-EXIT_SIZE);
    const auto offline=root.grab().toImage().copy(0,0,WIDTH,BAR);
    assert(offline!=waiting);
    for(int y=0;y<BAR;++y)for(int x=0;x<WIDTH;++x){
        if(waiting.pixel(x,y)!=offline.pixel(x,y))assert(icon.contains(x,y));
    }
    watcher.area=QRect();
    linked=true;
    wait(550);
    assert(watcher.area==icon);
    panel->removeEventFilter(&watcher);
    assert(root.grab().toImage().copy(0,0,WIDTH,BAR)==waiting);
    const auto preview=qEnvironmentVariable("KOBO_HEADER_PREVIEW");
    if(!preview.isEmpty()){
        assert(waiting.save(preview+".connected.png"));
        assert(offline.save(preview+".offline.png"));
    }
    tap(panel,456,420);
    assert(updates==1); // A restored route alone cannot renew during verification.
    assert(delay.remove());
    wait(250);
    owner->restoreSoon();
    wait(50);
    assert(updates==2);
    compareHeader(root.grab().toImage(),2);
    assert(!read("events").contains("down 456"));
    assert(read("events").contains("resume 2 2"));
    // Simulate the native host hiding while the same job stays alive.
    for(int i=0;i<3;++i){
        panel->hide();
        wait(540);
        assert(panel && panel->isVisible());
        wait(90);
    }
    auto log=read("events");
    assert(log.count("started")==1 && log.count("pause")==4 && log.endsWith("resume 5 2"));
    // Nickel can replace its HomePageView during wake. Preserve the
    // session on the containing window and reattach when a new one shows.
    welcome.hide();
    wait(520);
    assert(panel && !panel->isVisible());
    QWidget replacement(&root);
    replacement.setObjectName("vineaWelcome");
    replacement.setGeometry(root.rect());
    replacement.show();
    wait(580);
    assert(panel && panel->isVisible());
    assert(read("events").count("started")==1 && read("events").endsWith("resume 6 2"));
    // No wake repair may expose the panel on top of a system prompt.
    QWidget prompt(&root);
    prompt.setGeometry(root.rect());
    const int beforePrompt=updates;
    prompt.show();prompt.raise();
    wait(530);
    assert(root.childAt(520,650)==&prompt && updates==beforePrompt);
    prompt.hide();
    wait(550);
    owner->restoreSoon();
    wait(50);
    assert(updates==beforePrompt+1);
    // A new top-level Nickel window must inherit the original session.
    root.hide();
    QWidget next;
    next.resize(1072,1448);
    QWidget nextWelcome(&next);
    nextWelcome.setObjectName("vineaWelcome");
    nextWelcome.setGeometry(next.rect());
    next.show();next.activateWindow();
    wait(670);
    panel=next.findChild<QWidget*>("vineaV2");
    assert(panel && next.childAt(520,650)==panel);
    assert(read("events").count("started")==1 && read("events").endsWith(" 2"));
    // An explicit disconnection during wake overrides the brief grace period.
    QFile lost("lose-link");
    assert(lost.open(QIODevice::WriteOnly));
    lost.close();
    nextWelcome.raise();
    QCoreApplication::sendPostedEvents(&next,QEvent::UpdateRequest);
    wait(180);
    assert(next.grab().toImage().pixelColor(600,86)==QColor(Qt::white));
    tap(panel,456,420);
    assert(lost.remove());
    wait(280);
    compareHeader(next.grab().toImage(),2);
    assert(!read("events").contains("down 456"));
    // A renderer crash should leave retry and X rather than full-screen Home.
    tap(panel,870,45);
    wait(120);
    assert(panel && panel->isVisible());
    tap(panel,544,980);
    tap(panel,1022,45);
    wait(80);
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    assert(!owner && !panel && nextWelcome.isVisible() && !read("events").contains("down 544"));
    puts("Foreground Wi-Fi passed: six minutes of simulated time, missing API, no route, delayed verification, prompt and resume.");
    // A late attachment must not expose a dead Reload. On a local exit
    // the same area should start a fresh helper, retaining X throughout.
    assert(QByteArray(stopLabel("ram-private")).contains("permissions"));
    assert(QByteArray(stopLabel("renderer")).contains("KOBrowser"));
    assert(QByteArray(stopLabel("unexpected"))=="Kobo v2 stopped");
    QFile marker("hold-startup");
    assert(marker.open(QIODevice::WriteOnly));
    marker.close();
    owner=new Panel(&nextWelcome,QString::fromLocal8Bit(argv[1]));
    panel=next.findChild<QWidget*>("vineaV2");
    for(int i=0;i<60 && read("events").count("started")<2;++i)wait(50);
    wait(150);
    auto retryButton=[&](){return next.grab().toImage().pixelColor(755,14)==QColor(Qt::black);};
    assert(!retryButton());
    tap(panel,820,45);
    for(int i=0;i<60 && !retryButton();++i)wait(50);
    assert(retryButton() && !read("events").contains("reload"));
    tap(panel,820,45);
    for(int i=0;i<60 && read("events").count("started")<3;++i)wait(50);
    wait(150);
    assert(read("events").count("started")==3 && !retryButton());
    assert(next.grab().toImage().pixelColor(51,200)==QColor::fromRgb(82,170,173));
    tap(panel,1022,45);
    wait(90);
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    assert(!owner && !panel && nextWelcome.isVisible());
    // A real 15 second countdown against a dummy Nickel manager. No real
    // device calls. A drag spanning a deadline must postpone the request.
    static int sleeps=0;
    NickelSleep power{[]()->void*{return &sleeps;},[](void *p){++*static_cast<int*>(p);}};
    assert(!NickelSleep{}.sleep());
    IdleSleep settings(power,"sleep-seconds");
    assert(settings.seconds==600 && !settings.timer.isActive());
    assert(!IdleSleep({},"sleep-seconds").save("30"));
    assert(!IdleSleep(power,"missing/pref").save("30"));
    assert(!settings.save("-1") && !settings.save("1") && !settings.save("0015"));
    assert(!settings.save("86401") && !settings.save("900"));
    for(int seconds:{15,30,60,120,300,600,1800,3600,10800,21600,43200,86400}){
        assert(settings.save(QByteArray::number(seconds)));
        assert(settings.timer.isActive() && settings.timer.interval()==seconds*1000);
        assert(IdleSleep(power,"sleep-seconds").seconds==seconds);
    }
    settings.disconnected();
    wait(100);
    assert(!settings.timer.isActive());
    settings.arm();
    assert(settings.timer.isActive() && settings.timer.interval()<=86400000-90);
    settings.stop();
    settings.arm();
    assert(settings.timer.interval()==86400000);
    assert(settings.save("0") && !settings.timer.isActive());
    assert(IdleSleep(power,"sleep-seconds").seconds==0);
    owner=new Panel(&nextWelcome,QString::fromLocal8Bit(argv[1]),power,"sleep-seconds");
    panel=next.findChild<QWidget*>("vineaV2");
    for(int i=0;i<60 && read("events").count("started")<4;++i)wait(50);
    wait(150);
    tap(panel,MODE_X+15,45);
    wait(200);
    assert(read("sleep-seconds")=="15" && read("events").contains("sleep-result 15 saved"));
    if(qEnvironmentVariableIsSet("KOBO_TEST_IDLE")){
        wait(13600);
        QMouseEvent down(QEvent::MouseButtonPress,QPointF(375,40),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(panel,&down);
        wait(1450);
        assert(!sleeps);
        QMouseEvent up(QEvent::MouseButtonRelease,QPointF(375,40),Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(panel,&up);
        wait(15150);
        assert(sleeps==1);
        QWidget usb(&next);
        usb.setGeometry(next.rect());
        usb.show();usb.raise();
        wait(600);
        assert(next.childAt(520,650)==&usb);
        usb.hide();
        wait(700);
        compareHeader(next.grab().toImage(),1);
        wait(14200);
        usb.show();usb.raise();
        wait(1300);
        assert(sleeps==1);
        usb.hide();
        wait(650);
        puts("Real time Qt countdown passed: held touch, one native request, wake on Scenes and prompt exclusion.");
    }
    tap(panel,870,45);
    wait(180);
    assert(read("sleep-seconds")=="0" && read("events").contains("sleep-result 0 saved"));
    tap(panel,1022,45);
    wait(120);
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    assert(!owner && !panel);
    // Drive the cold splash independently of the renderer. A route change
    // must advance the first check, but no step may unlock the dashboard.
    QFile stepFile("startup-step");
    auto setStep=[&](int n){
        assert(stepFile.open(QIODevice::WriteOnly|QIODevice::Truncate));
        assert(stepFile.write(QByteArray::number(n))==1);
        stepFile.close();
    };
    setStep(1);
    linked=false;
    owner=new Panel(&nextWelcome,QString::fromLocal8Bit(argv[1]),{},"sleep-seconds",route,wifi);
    panel=next.findChild<QWidget*>("vineaV2");
    wait(300);
    auto readStep=[&](int n){
        const auto screen=next.grab().toImage();
        const auto bounds=Startup::progress();
        for(int i=0;i<5;i++){
            auto color=screen.pixelColor(bounds.x()+i*136+40,bounds.y()+8);
            assert(color==(i<n-1?QColor(16,46,61):i==n-1?QColor(2,152,204):QColor(Qt::white)));
        }
        auto destination=qEnvironmentVariable("KOBO_LAUNCH_PREVIEW");
        if(!destination.isEmpty())assert(screen.save(destination+QString::number(n)+".png"));
        if(!destination.isEmpty() && n==4)assert(screen.scaledToWidth(420,Qt::SmoothTransformation).save(destination+"preview.png"));
        return screen.copy(Startup::artwork());
    };
    const auto mark=readStep(1);
    assert(mark.pixelColor(395,150)==QColor(2,152,204));
    linked=true;
    owner->restoreSoon();
    wait(130);
    assert(readStep(2)==mark);
    for(int i=3;i<=5;i++){
        // The top bar and progress can arrive together in a disjoint region.
        watcher.damage=QRegion();
        panel->installEventFilter(&watcher);
        setStep(i);
        wait(200);
        panel->removeEventFilter(&watcher);
        assert(watcher.damage.intersects(Startup::progress()) && !watcher.damage.intersects(Startup::artwork()));
        assert(readStep(i)==mark);
        tap(panel,321,744);
    }
    assert(read("events").contains("route-ready") && !read("events").contains("down 321"));
    tap(panel,1022,45);
    wait(120);
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    assert(!owner && !panel && stepFile.remove());
    puts("Launch artwork, five real startup states, partial updates, blocked controls and X passed.");
    // Open a fourth view from the actual dashboard toolbar. The tap must
    // switch documents without leaking a click through the menu.
    const auto beforeCustom=read("events").size();
    auto customLog=[&](){return read("events").mid(beforeCustom);};
    Navigation custom;
    custom.legacy=false;
    custom.labels=QStringList{"Ground floor","Lighting","Library","Kitchen","Deck"};
    custom.first=1;
    // Every destination has exactly one tap target, even for indices that
    // also have a meaning as panel actions (tools, exit, page touch, etc.).
    for(int pins:{1,2,3,9,64}){
        Navigation many;
        many.legacy=false;many.pins=pins;
        for(int i=0;i<pins+64;++i)many.labels<<QString::number(i);
        for(int active=0;active<many.count();++active){
            const int visible=many.visible();
            assert(many.hit(705,active)==20);
            assert(many.hit((visible-1)*many.span()+5,active)==100+qMax(visible-1,active));
            int ordered=0;
            for(int slot=0;slot<many.count();++slot){
                const int offset=slot-visible;
                const int target=offset<0?many.hit(slot*many.span()+5,active):
                    many.menuHit(many.row(offset%4).center(),offset/4,active);
                if(active>=visible&&slot==visible-1)continue;
                if(active>=visible&&ordered==active)++ordered;
                assert(target==100+ordered++);
            }
        }
    }
    QFont original=app.font();
    const QString name="Living room";
    auto normal=Navigation::labelFont(original,name,500);
    assert(normal.pixelSize()==29);
    int limit=QFontMetrics(normal).horizontalAdvance(name)-1;
    auto fitted=Navigation::labelFont(original,name,limit);
    assert(fitted.pixelSize()<29 && QFontMetrics(fitted).horizontalAdvance(name)<=limit);
    assert(Navigation::labelFont(original,QString(24,'W'),160).pixelSize()==25);
    owner=new Panel(&nextWelcome,QString::fromLocal8Bit(argv[1]),{},"sleep-seconds",route,wifi,custom);
    panel=next.findChild<QWidget*>("vineaV2");
    wait(430);
    tap(panel,700,42);
    wait(50);
    const auto popup=next.grab().toImage();
    assert(popup.pixelColor(316,120)==QColor(Qt::white));
    tap(panel,316,120);
    wait(460);
    assert(customLog().contains("resume 2 3")&&!customLog().contains("down 316 "));
    const auto promoted=next.grab().toImage();
    assert(promoted.pixelColor(450,10).lightness()<50);
    assert(promoted.pixelColor(670,10)==QColor(Qt::white));
    tap(panel,540,42);wait(80);
    assert(!customLog().contains("resume 3 "));
    tap(panel,700,42);wait(50);
    tap(panel,316,120);wait(460);
    assert(customLog().contains("resume 3 2"));
    tap(panel,1022,45);wait(120);
    QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
    assert(!owner && !panel);
    TrialButton button(&nextWelcome);
    int launches=0;
    QObject::connect(&button,&QPushButton::clicked,[&]{++launches;});
    QTouchDevice device;
    device.setType(QTouchDevice::TouchScreen);
    auto touch=[&](QEvent::Type type,int x){
        auto action=type==QEvent::TouchBegin?Qt::TouchPointPressed:Qt::TouchPointReleased;
        QTouchEvent::TouchPoint point(1);
        point.setState(action);point.setPos(QPointF(x,25));
        QTouchEvent ev(type,&device,Qt::NoModifier,action,{point});
        QApplication::sendEvent(&button,&ev);
    };
    touch(QEvent::TouchBegin,25);touch(QEvent::TouchEnd,300);
    assert(launches==0);
    touch(QEvent::TouchBegin,25);touch(QEvent::TouchEnd,25);
    assert(launches==1);
    puts("Qt offscreen passed: v1 header pixels on three tabs, direct launch touch, stacked welcome, prompt, window replacement, RAM paint, tab, touch offset, warm restores, early retry blocked, local stop, retry, crash and exit.");
}
