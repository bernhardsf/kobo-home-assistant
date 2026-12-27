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
    tap(panel,406,501);
    wait(400);
    const auto log=KoboHA::read(KoboHA::runtimeRoot+"session.log");
    assert(log.contains("eco resume") && log.count("verified")==2);
    const auto preview=qEnvironmentVariable("KOBO_HEADER_PREVIEW");
    if(!preview.isEmpty())assert(panel->grab(QRect(0,0,WIDTH,BAR)).save(preview+".eco.png"));
    const auto events=KoboHA::read(KoboHA::runtimeRoot+"events");
    assert(events.contains("pace quiet") && events.contains("eco-idle") && events.contains("pace fast"));
    assert(!events.contains("down 406"));
    tap(panel,406,501);
    assert(KoboHA::read(KoboHA::runtimeRoot+"events").contains("down 406 411"));
    tap(panel,1022,45);
    puts("Native launcher, stock Home, menu script, reopen and close passed without a v1 installation.");
}
