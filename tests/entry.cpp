#include <cassert>
class HomePageView final: public QWidget {
    Q_OBJECT
public:
    using QWidget::QWidget;
};
#include "entry.moc"
static void wait(int n){
    QEventLoop loop;
    QTimer::singleShot(n,&loop,&QEventLoop::quit);
    loop.exec();
}
static void tap(QWidget *w,int x,int y){
    for(auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}){
        QMouseEvent event(type,QPointF(x,y),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(w,&event);
    }
    wait(150);
}
int main(int argc,char**argv){
    QApplication app(argc,argv);
    QWidget window;window.resize(1072,1448);
    HomePageView page(&window);page.setGeometry(window.rect());
    window.show();window.activateWindow();
    KoboHA::Entry entry(&app);
    wait(300);
    auto home=window.findChild<QWidget*>("koboHaWelcome");
    assert(KoboHA::enabled() && home && home->isVisible() && !KoboHA::Panel::current());
    tap(home,890,1250);
    assert(!home->isVisible());
    assert(QProcess::execute("/bin/sh",QStringList{KoboHA::runtimeRoot+"show-home.sh"})==0);
    wait(800);
    assert(home->isVisible() && !KoboHA::Panel::current());
    auto profile=KoboHA::Profile(KoboHA::runtimeRoot);
    QString id(32,'A');
    assert(KoboHA::persist(KoboHA::runtimeRoot+"session-"+id,"sample"));
    assert(profile.save({{"key",id},{"mode","standard"},{"path","/"},{"origin","https://house.test"}}));
    // Simulate returning from setup, then open and explicitly close twice.
    tap(home,250,1240);
    tap(home,102,162);
    for(int i=0;i<2;i++){
        tap(home,401,684);
        wait(450);
        auto panel=window.findChild<QWidget*>("koboHaPanel");
        assert(KoboHA::Panel::current() && panel && panel->isVisible());
        assert(KoboHA::read(KoboHA::runtimeRoot+"session.log").contains("verified"));
        if(i==1)assert(KoboHA::read(KoboHA::runtimeRoot+"session.1.log").contains("verified"));
        tap(panel,1022,45);
        // The test drives nested event loops, so flush deleteLater from the outer level.
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        wait(350);
        assert(!KoboHA::Panel::current() && home->isVisible());
    }
    assert(KoboHA::persist(KoboHA::runtimeRoot+"settings/power-mode","E1"));
    tap(home,401,684);
    wait(3000);
    auto panel=window.findChild<QWidget*>("koboHaPanel");
    assert(panel && KoboHA::read(KoboHA::runtimeRoot+"session.log").contains("eco idle"));
    // Capture the pause banner before the first tap resumes the dashboard.
    const auto paused=panel->grab(QRect(0,0,WIDTH,BAR)).toImage();
    assert(paused.pixelColor(10,10)==QColor(Qt::black));
    int white=0;
    for(int y=20;y<70;++y)for(int x=20;x<TABS-20;++x)
        if(paused.pixelColor(x,y).lightness()>220)++white;
    assert(white>500);
    const auto preview=qEnvironmentVariable("KOBO_HEADER_PREVIEW");
    if(!preview.isEmpty())assert(paused.save(preview+".paused.png"));
    // Two background wakes with no Qt handoff. Neither may re-open the
    // dashboard, replace the banner or admit a tap without verification.
    for(auto offset:{"1000","2000"}){
        assert(KoboHA::persist(KoboHA::runtimeRoot+"test-offset",offset));
        KoboHA::Panel::current()->restoreSoon();
        wait(160);
        assert(panel->grab(QRect(0,0,WIDTH,BAR)).toImage()==paused);
    }
    const auto gaps=KoboHA::read(KoboHA::runtimeRoot+"session.log");
    assert(gaps.count("eco background gap")==2 && gaps.count("verified")==1);
    assert(!gaps.contains("wake with") && !gaps.contains("eco resume"));
    tap(panel,406,501);
    wait(400);
    const auto log=KoboHA::read(KoboHA::runtimeRoot+"session.log");
    assert(log.contains("eco resume") && log.count("verified")==2);
    if(!preview.isEmpty())assert(panel->grab(QRect(0,0,WIDTH,BAR)).save(preview+".eco.png"));
    const auto events=KoboHA::read(KoboHA::runtimeRoot+"events");
    assert(events.contains("pace quiet") && events.contains("eco-idle") && events.contains("pace fast"));
    assert(!events.contains("down 406"));
    tap(panel,406,501);
    assert(KoboHA::read(KoboHA::runtimeRoot+"events").contains("down 406 411"));
    tap(panel,1022,45);
    if(qEnvironmentVariableIsSet("KOBO_TEST_IDLE")){
        // This fixture reaches Eco rest in 1.5 s. Leave the real sleep
        // countdown running and check that pausing does not cancel it.
        QCoreApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
        assert(!KoboHA::Panel::current());
        static int requests=0;
        KoboHA::NickelSleep power{[]()->void*{return &requests;},[](void *p){++*static_cast<int*>(p);}};
        assert(KoboHA::persist(KoboHA::runtimeRoot+"settings/sleep-seconds","15"));
        new KoboHA::Panel(home,KoboHA::runtimeRoot+"panel",power);
        wait(3500);
        assert(!requests && KoboHA::read(KoboHA::runtimeRoot+"session.log").contains("eco idle"));
        assert(KoboHA::persist(KoboHA::runtimeRoot+"test-offset","4000"));
        KoboHA::Panel::current()->restoreSoon();
        wait(11000);
        const auto sleepLog=KoboHA::read(KoboHA::runtimeRoot+"session.log");
        assert(requests==1 && sleepLog.count("idle sleep requested")==1);
        assert(!sleepLog.contains("eco resume"));
        tap(window.findChild<QWidget*>("koboHaPanel"),1022,45);
        puts("Eco pause preserved the independent sleep deadline and issued one native request.");
    }
    puts("Native launcher, stock Home, menu script, reopen and close passed without a v1 installation.");
}
