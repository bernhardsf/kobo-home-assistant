#pragma once
#include <QWidget>
#include <QFile>
#include <QFileInfo>
#include <QApplication>
#include <QDir>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPointer>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QTouchEvent>
#include <cstdio>
#include <ctime>
#include <cstring>
#include "session.h"
#include "profile.h"
#include "power.h"
#include "keys.h"
#include "sleep.h"
#include "wifi.h"
#include "labels.h"
#include "startup.h"

namespace KoboHA {
constexpr int widthPx=1072,heightPx=1448,bar=90,body=heightPx-bar;
// KOBrowser 0.1.0 paints 44 DIP of buttons and a one DIP bottom rule.
// Keep its full framebuffer, then display only the web viewport. DevTools
// touch coordinates already start at the top of that viewport.
constexpr int shellBar=(44+1)*2, stride=widthPx*2;
static_assert(shellBar+body==heightPx);
const QString base="/mnt/onboard/.adds/kobrowser/";
const QString runtimeRoot=base+"v2/";
QByteArray read(const QString &path){
    QFile f(path);
    return f.open(QIODevice::ReadOnly)?f.read(4096).trimmed():QByteArray{};
}

// On Linux, boottime includes time in suspend while monotonic excludes it.
// An observed suspend fence also invalidates taps if no Qt hide event arrived.
qint64 sleepOffset(){
#ifdef __linux__
    timespec mono{},boot{};
    if(clock_gettime(CLOCK_MONOTONIC,&mono)==0 && clock_gettime(CLOCK_BOOTTIME,&boot)==0)
        return (qint64(boot.tv_sec)-mono.tv_sec)*1000+(boot.tv_nsec-mono.tv_nsec)/1000000;
#endif
    return 0;
}
bool usable(QWidget *page){
    return page && page->isVisible() && !QApplication::activeModalWidget() &&
        !QApplication::activePopupWidget() && QApplication::activeWindow()==page->window() &&
        page->window()->size()==QSize(widthPx,heightPx);
}

// Use an allowlist. The process can never put arbitrary output on the screen.
inline const char *stopLabel(const QByteArray &reason){
    if(reason=="screen-lock")return "Screen lock is enabled";
    if(reason=="storage")return "Reader storage is unavailable";
    if(reason=="config-read")return "Cannot read Kobo settings";
    if(reason=="busy" || reason=="browser-pid" || reason=="browser-state")return "KOBrowser is busy";
    if(reason=="ram-fs")return "Temporary storage is not in RAM";
    if(reason=="ram-private")return "Temporary folder permissions failed";
    if(reason.startsWith("ram-") || reason=="getwd")return "Temporary folder check failed";
    if(reason=="isolation")return "Browser input isolation failed";
    if(reason=="renderer")return "KOBrowser exited";
    if(reason=="disconnected")return "Browser link closed";
    if(reason=="signed-out")return "Signed out of Home Assistant";
    if(reason=="page-timeout")return "Dashboard page did not open";
    if(reason=="startup-timeout")return "Browser startup timed out";
    if(reason=="display-version")return "Restart Kobo to finish updating";
    if(reason=="frame")return "Cannot read the display buffer";
    if(reason=="authorization")return "Sign in again from Settings";
    if(reason=="network")return "Could not reach the sign-in page";
    if(reason=="profile")return "Check your dashboard settings";
    if(reason=="profile")return "Check dashboard settings";
    if(reason=="prepare")return "Cannot prepare the display";
    if(reason=="start")return "Cannot start KOBrowser";
    return "Kobo v2 stopped";
}

// Do not wait on a child in Nickel's UI thread. Even if the view disappears,
// keep the directory until the helper has shut down the renderer group.
class Job final : public QObject {
public:
    QTemporaryDir ram{"/tmp/kobo-ha-XXXXXX"};
    QProcess process;
    QFileSystemWatcher monitor;
    explicit Job():QObject(qApp){}
    bool prepare(){
        if(!ram.isValid())return false;
        for(auto file:{"frame","isolated","panel.fb"}){
            QFile f(ram.filePath(file));
            if(!f.open(QIODevice::NewOnly|QIODevice::WriteOnly))return false;
            if(!strcmp(file,"panel.fb") && !f.resize(stride*heightPx))return false;
        }
        process.setWorkingDirectory(ram.path());
        process.setStandardErrorFile(QProcess::nullDevice());
        return monitor.addPath(ram.filePath("frame"));
    }
    void retire(){
        if(process.state()==QProcess::NotRunning){deleteLater();return;}
        connect(&process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),
                this,&QObject::deleteLater);
        process.write("quit\n");
        process.closeWriteChannel();
        QTimer::singleShot(1800,this,[this]{process.terminate();});
        QTimer::singleShot(3500,this,[this]{process.kill();});
    }
};

// Rotate only on a new dashboard, never on wake or a connection retry.
bool beginSessionLog(const QString &root){
    const QDir dir(root);
    QStringList paths{dir.filePath("session.log")};
    for(int i=1;i<=4;++i)paths << dir.filePath(QString("session.%1.log").arg(i));
    for(const auto &path:paths){
        const QFileInfo info(path);
        if(info.isSymLink() || (info.exists() && !info.isFile()))return false;
    }
    if(QFileInfo(paths.first()).size()>0){
        if(QFile::exists(paths.last()) && !QFile::remove(paths.last()))return false;
        for(int i=paths.size()-1;i>0;--i){
            if(QFile::exists(paths[i-1]) && !QFile::rename(paths[i-1],paths[i]))return false;
        }
    }
    QFile log(paths.first());
    if(!log.open(QIODevice::Append) || log.size()!=0)return false;
    const QByteArray header=QByteArray("0 session v" KOBO_RELEASE " ")+
        QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8()+"\n";
    return log.write(header)==header.size() && log.flush();
}

// Nickel can discard a whole window on wake. The application owns the
// session and its private renderer. Only the presentation belongs to Home.
class Panel final : public QObject {
    static bool readerRoute();
    bool (*hasRoute)();
    bool paintedRoute=false;
    QRect waitingWifi;
    QPointer<QWidget> home, surface;
    Job *job=nullptr;
    Session state;
    Navigation nav;
    int menuPage=0;
    Keyboard keys;
    QPoint pressAt;
    bool expanded=false,typing=false;
    bool authorizing() const{return !nav.auth.isEmpty();}
    Startup startup;
    IdleSleep idle;
    PowerPolicy policy;
    QElapsedTimer lastTouch,ecoGauge;
    bool resting=false,quiet=false;
    static bool onCharger();
    void sendPolicy(bool saved=true){
        send("policy "+policy.choice+" "+policy.active(charging)+(saved?" ok":" error"));
    }
    void pace(bool reduce){
        if(reduce==quiet)return;
        quiet=reduce;
        poll.setInterval(quiet?1000:400);
        send(quiet?"pace quiet":"pace fast");
    }
    void activeTouch(){
        lastTouch.start();
        pace(false);
    }
    void rest(){
        // Freeze the visible frame and close both input gates. Keep the
        // independently armed Nickel sleep deadline and the browser alive.
        resting=true;
        if(expanded){expanded=false;surface->update(210,90,540,530);}
        paintSoon.stop();
        state.pause();
        send("eco-idle");
        wifi.reset();
        ecoGauge.start();
        note("eco idle");
        top();
    }
    void leaveRest(){
        resting=false;
        activeTouch();
        idle.stop();
        note("eco resume");
        if(!hasRoute())connectWifi();
        resume();
        dirty=true;
    }
    WifiActivity wifi;
    QTimer poll,paintSoon,wakeCheck;
    QElapsedTimer sinceProbe,sinceLink,openingTime,clock;
    qint64 offset=sleepOffset();
    int gesture=-1,charge=-1;
    const ReaderLabels *labels=&readerLabels[0];
    bool charging=false,dirty=false,linked=false,dim=false,unavailable=false;
    bool disconnected=false,logging=false;
    QImage image{widthPx,body,QImage::Format_RGB16};
    QString program;
    QByteArray lastStop;
    bool canRetry() const {
        return state.phase==Session::Failed ||
            (state.phase==Session::Connecting && linked && unavailable);
    }
    void note(const char *message) const {
        // Fixed labels only. Never log input, URLs, credentials or page data.
        if(!logging)return;
        QFile f(runtimeRoot+"session.log");
        const QByteArray line=QByteArray::number(clock.elapsed())+" "+message+"\n";
        if(f.open(QIODevice::Append) && f.size()+line.size()<=32768)f.write(line);
    }
    void send(const QByteArray &line){
        if(job && job->process.state()!=QProcess::NotRunning)
            job->process.write(line+'\n');
    }
    void top(){if(surface)surface->update(0,0,widthPx,bar);}
    void repaintPanel(){if(surface)surface->update();}
    void showProgress(Startup::Stage next){
        if(startup.stage==next)return;
        startup.stage=next;
        if(surface && state.awake() && !state.frame && startup.route)
            surface->update(Startup::progress());
    }
    void loadLanguage(){
        const auto locale=read(runtimeRoot+"settings/language");
        for(const auto &entry:readerLabels)if(locale==entry.code)labels=&entry;
    }
    void releaseSurface(){
        if(!surface)return;
        surface->window()->removeEventFilter(this);
        surface->removeEventFilter(this);
        surface->hide();
        surface->deleteLater();
        surface.clear();
    }
    void bind(QWidget *page){
        if(!surface || surface->window()!=page->window()){
            releaseSurface();
            surface=new QWidget(page->window());
            surface->setObjectName("koboHaPanel");
            surface->setGeometry(page->window()->rect());
            surface->setAttribute(Qt::WA_OpaquePaintEvent);
            surface->setAttribute(Qt::WA_AcceptTouchEvents);
            surface->setFocusPolicy(Qt::NoFocus);
            surface->installEventFilter(this);
            page->window()->installEventFilter(this);
            note("surface attached");
        }
        home=page;
    }
    // QWidget::isVisible stays true when another sibling is on top.
    // Only reclaim our own launcher. Never overtake a dialog, screensaver,
    // unrelated view, USB prompt, or the lock screen.
    bool present(){
        if(!usable(home) || !surface || surface->window()!=home->window())return false;
        auto root=home->window();
        auto front=root->childAt(home->mapTo(root,home->rect().center()));
        if(front==surface && surface->isVisible())return true;
        if(!front || (front!=home && !home->isAncestorOf(front)))return false;
        if(!surface->isVisible())surface->show();
        surface->raise();
        surface->update();
        note("raised over welcome");
        return true;
    }
    bool inFront() const{
        if(!surface || !surface->isVisible() || !usable(home) ||
           surface->window()!=home->window())return false;
        return home->window()->childAt(home->mapTo(home->window(),home->rect().center()))==surface;
    }
    void cancel(){
        if(gesture==5)send("cancel 0 0");
        gesture=-1;
    }
    void resume(){
        if(nav.includeViews&&state.tab<nav.pins){
            nav.labels=nav.labels.mid(0,nav.pins);
            state.count=nav.count();
            if(expanded){expanded=false;surface->update(210,90,540,530);}
        }
        activeTouch();
        state.resume();
        send("resume "+QByteArray::number(qulonglong(state.epoch))+" "+QByteArray::number(state.tab));
        sinceProbe.start();
        openingTime.start();
        note("probe");
        top();
    }
    void pause(){
        if(resting){
            // Nickel has taken the foreground. Stop checking the Eco frontlight.
            resting=false;idle.stop();activeTouch();send("pause");note("eco hidden");return;
        }
        if(!state.awake())return;
        expanded=typing=false;
        wifi.reset();
        cancel();
        idle.stop();
        wakeCheck.stop();
        state.pause();
        send("pause");
        note("inactive");
    }
    void retire(){
        resting=false;activeTouch();
        wifi.reset();
        idle.stop();
        wakeCheck.stop();
        cancel();
        if(!job)return;
        disconnect(&job->process,nullptr,this,nullptr);
        disconnect(&job->monitor,nullptr,this,nullptr);
        job->retire();
        job=nullptr;
        dirty=false;
        paintSoon.stop();
    }
    void error(const QByteArray &reason="helper"){
        lastStop=reason;
        typing=expanded=false;
        retire();
        state.fail();
        image.fill(Qt::white);
        note("stopped");
        repaintPanel();
    }
    void connectWifi(){
        if(sinceLink.isValid() && sinceLink.elapsed()<10000)return;
        sinceLink.start();
        savedNetwork();
    }
    void ensureActive(){
        if(!inFront()){pause();return;}
        if(state.phase==Session::Failed || state.phase==Session::Closed)return;
        const auto now=sleepOffset();
        const auto gap=now-offset;
        offset=now;
        if(gap>=150){
            // A background suspend can end with the same Eco panel still
            // in front. The clock gap alone is not a request to reconnect.
            if(resting){
                note("eco background gap");
                send("eco-gap "+QByteArray::number(qulonglong(state.epoch)));
                idle.suspended(gap);
                top();
                return;
            }
            pause();
            note("suspend gap");
        }
        if(resting)return;
        if(state.phase==Session::Paused){
            activeTouch();
            if(!nav.resume||authorizing()){dismiss();return;}
            // A routine verification is not evidence of an outage. Keep the
            // previous header briefly. Input still requires the new reply.
            const bool link=hasRoute();
            note(link?"wake with route":"wake without route");
            if(!link)connectWifi();
            else if(state.frame && !disconnected && !unavailable)wakeCheck.start(1200);
            resume();
            dirty=true;
            repaintPanel();
        }
    }
    void check(){
        if(state.phase==Session::Closed)return;
        if(!usable(home) || !surface || surface->window()!=home->window()){
            pause();
            if(!home || !home->isVisible()){
                if(surface && surface->isVisible())surface->hide();
            }
            auto root=QApplication::activeWindow();
            if(!root || QApplication::activeModalWidget() || QApplication::activePopupWidget())return;
            QWidget *page=nullptr;
            for(auto candidate:root->findChildren<QWidget*>("koboHaWelcome")){
                if(usable(candidate)){page=candidate;break;}
            }
            if(!page)return;
            bind(page);
        }
        if(!inFront()){
            pause();
            if(!present())return;
        }
        ensureActive();
        if(resting){
            if(ecoGauge.elapsed()>=15000){
                ecoGauge.restart();
                if(policy.boost() && onCharger()){
                    charging=true;
                    sendPolicy();
                    leaveRest();
                }else if(hasRoute()!=paintedRoute)top();
            }
            return;
        }
        if(!state.awake())return;
        if(dirty && !paintSoon.isActive())flush();
        if(state.accepts()){
            if(!lastTouch.isValid())lastTouch.start();
            const auto next=policy.pace(charging,lastTouch.elapsed());
            if(!authorizing() && !idle.held && gesture<0){
                pace(next!=PowerPolicy::Fast);
                if(next==PowerPolicy::Rest){rest();return;}
            }
            const auto result=wifi.tick(clock.elapsed(),hasRoute);
            if(result==WifiActivity::Started)note("wifi activity started");
            if(result==WifiActivity::Unavailable)note("wifi activity unavailable");
            return;
        }
        if(state.phase!=Session::Connecting)return;
        // Local Wi-Fi can recover well before HA replies. Use the existing
        // foreground poll and leave the dashboard and touch gate alone.
        const bool link=hasRoute();
        if(!state.frame && startup.route!=link){
            startup.route=link;
            surface->update(Startup::progress());
            if(link)send("route-ready");
        }
        if(link!=paintedRoute){
            note(link?"route restored":"route lost");
            if(!link)wakeCheck.stop();
            if(!canRetry() && waitingWifi.isValid())surface->update(waitingWifi);
            else top();
        }
        // Before "attached" the helper cannot process reload. Do not
        // offer a dead Retry button while the browser is starting.
        if(!linked && openingTime.elapsed()>45000){
            note("startup timeout");
            error("startup-timeout");
            return;
        }
        if(!sinceProbe.isValid() || sinceProbe.elapsed()>=2000){
            sinceProbe.start();
            send("check");
            if(!link)connectWifi();
            if(linked && openingTime.elapsed()>20000 && !unavailable){
                unavailable=true;
                top();
            }
        }
    }
    void launch(){
        if(nav.includeViews){
            nav.labels=nav.labels.mid(0,nav.pins);
            state.count=nav.count();
            if(state.tab>=state.count)state.tab=nav.first;
        }
        state.retry();
        loadLanguage();
        startup={Startup::Opening,hasRoute()};
        lastStop.clear();
        image.fill(Qt::white);
        linked=unavailable=dim=disconnected=false;
        job=new Job();
        if(!job->prepare() || image.isNull()){error("prepare");return;}
        auto &p=job->process;
        connect(&job->monitor,&QFileSystemWatcher::fileChanged,this,[this]{
            dirty=true;
            if(state.awake() && !paintSoon.isActive())paintSoon.start(quiet?500:55);
        });
        connect(&p,&QProcess::started,this,[this]{
            note("started");
            if(!authorizing()){activeTouch();sendPolicy();}
            if(inFront() && state.awake())resume();
            else pause();
        });
        connect(&p,&QProcess::readyReadStandardOutput,this,[this]{
            while(job && job->process.canReadLine())output(job->process.readLine(32768).trimmed());
        });
        connect(&p,&QProcess::errorOccurred,this,[this](QProcess::ProcessError){error();});
        connect(&p,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[this]{error();});
        if(!startup.route)connectWifi();
        openingTime.start();
        QStringList args;
        if(authorizing())args<<"enroll"<<nav.auth<<(nav.auth.startsWith("http:")?"lan":"secure");
        p.start(program,args);
        repaintPanel();
    }
    void output(const QByteArray &line){
        if(resting && !line.startsWith("exit ")){
            if(line=="eco-key "+QByteArray::number(qulonglong(state.epoch)) && inFront()){
                note("eco power key");
                if(!nav.resume){dismiss();return;}
                leaveRest();
            }else if(line=="eco-dark")note("eco light off");
            return;
        }
        auto fields=line.split(' ');
        if(line.startsWith("views ")&&nav.includeViews&&state.accepts()&&state.tab<nav.pins){
            const auto entries=QJsonDocument::fromJson(line.mid(6));
            if(!entries.isArray()||entries.array().size()>maxPins)return;
            auto labels=nav.labels.mid(0,nav.pins);
            for(const auto &item:entries.array())labels<<item.toString();
            if(labels==nav.labels)return;
            cancel();nav.labels=labels;state.count=nav.count();
            if(expanded){expanded=false;surface->update(210,90,540,530);}
            top();
        }else if(fields.size()==2&&fields[0]=="fallback"&&state.tab>=nav.pins){
            int pin=fields[1].toInt();
            if(pin>=0&&pin<nav.pins){state.tab=pin;resume();}
        }else if(line.startsWith("trace ")){
            note(line.constData());
        }else if(line=="attached"){
            linked=true;
            openingTime.start();
            note("isolated input");
        }else if(line=="auth-page"&&authorizing()){
            state.ready(state.epoch,0);
            dirty=true;flush();top();
        }else if(line=="enrolled"&&authorizing()){
            dismiss(true);
        }else if(line=="network-wait"){
            note("waiting for network");
            if(state.awake())connectWifi();
        }else if(line=="signed-in"){
            if(startup.stage==Startup::SignIn)showProgress(Startup::Dashboard);
        }else if(line=="dashboard"){
            note("dashboard");
            loadLanguage();
            showProgress(Startup::Verify);
            dirty=true;
            top();
        }else if(line=="offline" || line=="loading" || line=="unavailable"){
            note(line.constData());
            wifi.reset();
            wakeCheck.stop();
            if(line=="offline")idle.disconnected();
            else idle.stop();
            if(line=="offline")disconnected=true;
            if(line=="unavailable")unavailable=true;
            // A page in progress supersedes any earlier network warning.
            if(line=="loading")unavailable=false;
            if(state.awake()){
                cancel();
                const bool replaceFrame=state.frame && line=="loading";
                state.reconnect(line=="loading");
                if(line=="loading"){
                    showProgress(Startup::SignIn);
                    if(replaceFrame)repaintPanel();
                }
                if(line=="offline" && !hasRoute()){
                    note("no network route");
                    connectWifi();
                }
                resume();
            }
        }else if(fields.size()==3 && fields[0]=="online"){
            const bool waiting=!state.accepts();
            state.ready(fields[1].toULongLong(),fields[2].toInt());
            if(waiting && state.accepts()){idle.arm();activeTouch();}
            if(state.reply){
                wakeCheck.stop();
                note("verified");
                unavailable=disconnected=false;
                dirty=true;
                flush();
                top();
            }
        }else if(fields.size()==2 && fields[0]=="power-set"){
            if(state.accepts() && inFront() && !authorizing()){
                sendPolicy(policy.save(fields[1]));
                activeTouch();
                top();
            }
        }else if(fields.size()==2 && fields[0]=="sleep-set"){
            const bool saved=state.accepts() && inFront() && idle.save(fields[1]);
            send("sleep-result "+QByteArray::number(idle.seconds)+(saved?" saved":" failed"));
        }else if(fields.size()==3 && fields[0]=="battery"){
            int pct=fields[1].toInt();
            bool plugged=fields[2]=="true";
            if(pct!=charge || plugged!=charging){
                charge=pct;
                if(charging!=plugged){
                    charging=plugged;
                    sendPolicy();
                    if(policy.active(charging)=='P')pace(false);
                }
                top();
            }
        }else if(line=="dim" || line=="lit"){
            dim=line=="dim";
        }else if(fields.size()==2 && fields[0]=="exit"){
            note(line.constData());
            error(fields[1]);
        }
    }
    // RAM is writable by the renderer. Copy only changed rows after its
    // completion notification, never map a child's memory in Nickel.
    void flush(){
        ensureActive();
        if(!dirty || !job || !state.awake() || !state.reply || !usable(home))return;
        if(QFileInfo(job->ram.filePath("frame")).size()!=1)return;
        QFile f(job->ram.filePath("panel.fb"));
        if(!f.open(QIODevice::ReadOnly) || f.size()!=stride*heightPx || !f.seek(stride*shellBar)){
            error("frame");return;
        }
        QByteArray pixels=f.read(stride*body);
        if(pixels.size()!=stride*body){error("frame");return;}
        dirty=false;
        int first=body,last=-1;
        for(int y=0;y<body;y++){
            auto row=image.scanLine(y);
            auto src=pixels.constData()+2*y*widthPx;
            if(std::memcmp(row,src,widthPx*2)==0)continue;
            first=qMin(first,y);
            last=y;
            std::memcpy(row,src,widthPx*2);
        }
        const bool initial=!state.accepts();
        state.painted();
        if(initial){idle.reset();note("interactive");repaintPanel();}
        else if(first<=last && surface){
            if(nav.refresh=="Every page")surface->update();
            else surface->update(0,bar+first,widthPx,last-first+1);
        }
    }
    int hit(QPoint p)const{
        if(!surface || !surface->rect().contains(p))return -1;
        if(expanded && p.y()>=bar){
            return nav.menuHit(p,menuPage,state.tab);
        }
        if(typing && p.y()>=988)return 23;
        if(p.y()>=bar)return state.accepts()?5:-1;
        if(p.x()>=968)return 4;
        if(!state.accepts())return p.x()>=744 && p.x()<951 &&
            canRetry()?6:-1;
        if(authorizing())return 22;
        return p.x()>=750?3:nav.hit(p.x(),state.tab);
    }
    void touch(const char *what,QPoint p){
        send(QByteArray(what)+" "+QByteArray::number(p.x())+" "+QByteArray::number(p.y()-bar));
    }
    void press(QPoint p){
        ensureActive();
        if(!inFront())return;
        cancel();
        if(resting){
            if(p.x()>=968 && p.y()<bar){gesture=4;return;}
            leaveRest();
            return;
        }
        activeTouch();
        idle.beginTouch();
        send("activity");
        if(dim && hit(p)!=4){dim=false;return;}
        pressAt=p;
        gesture=hit(p);
        if(gesture==5)touch("down",p);
    }
    void drag(QPoint p){
        if(!inFront() || hit(p)!=gesture){cancel();return;}
        if(gesture==5)touch("move",p);
    }
    void release(QPoint p){
        ensureActive();
        if(state.accepts())idle.endTouch();
        else idle.stop();
        if(!inFront() || hit(p)!=gesture){cancel();return;}
        const int action=gesture;
        gesture=-1;
        if(action==4){dismiss();return;}
        if(action==22){
            typing=!typing;repaintPanel();return;
        }
        if(action==23){
            if((p-pressAt).manhattanLength()>46)return;
            auto key=keys.tap(p,998);
            if(key=="Done"){typing=false;send("key Enter");}
            else if(!key.isEmpty())send("key "+key.toUtf8());
            repaintPanel();return;
        }
        if(action==20){
            expanded=!expanded;menuPage=0;
            top();surface->update(210,90,540,530);return;
        }
        if(expanded&&(action==24||action==25)){
            menuPage+=action==24?-1:1;
            surface->update(210,90,540,530);return;
        }
        if(expanded){expanded=false;top();surface->update(210,90,540,530);}
        if(action==21)return;
        if(action==6){
            if(state.phase==Session::Failed)launch();
            else if(state.awake()){
                if(authorizing()){retire();state.fail();launch();return;}
                unavailable=false;
                connectWifi();
                send("reload");
                openingTime.start();
                top();
            }
        }else if(action==5)touch("up",p);
        else if(action==3)send("tools "+QByteArray::number(idle.seconds));
        else if(action>=0){
            int next=action>=100?action-100:action;
            bool changed=state.tab!=next;
            const auto panel=nav.panels.value(state.tab);
            const bool samePanel=!panel.isEmpty()&&panel==nav.panels.value(next);
            if(!state.choose(next))return;
            if(!nav.legacy&&!samePanel&&changed){
                state.reconnect(true);idle.stop();startup.stage=Startup::Opening;
                unavailable=false;wakeCheck.stop();resume();repaintPanel();
            }else if(nav.legacy||samePanel){send("tab "+QByteArray::number(next));top();}
        }
    }
    void dismiss(bool success=false){
        state.close();
        poll.stop();
        retire();
        note("closed");
        releaseSurface();
        if(nav.done)nav.done(success);
        deleteLater();
    }
public:
    static void showDashboard(QWidget *home,Navigation config){
        if(!current())new Panel(home,runtimeRoot+"panel",NickelSleep::resolve(),runtimeRoot+"settings/sleep-seconds",
                               readerRoute,WifiActivity::resolve(),config);
    }
    static QPointer<Panel>& current(){
        static QPointer<Panel> instance;
        return instance;
    }
    void restoreSoon(){
        QTimer::singleShot(0,this,[this]{check();});
    }
    Panel(QWidget *welcome,const QString &executable=runtimeRoot+"panel",
          NickelSleep power=NickelSleep::resolve(),const QString &preference=runtimeRoot+"settings/sleep-seconds",
          bool (*route)()=readerRoute,WifiActivity activity=WifiActivity::resolve(),Navigation config={})
        :QObject(qApp), hasRoute(route), nav(config), idle(power,preference), policy(QFileInfo(preference).dir().filePath("power-mode")), wifi(activity), program(executable){
        current()=this;
        state.count=nav.count();state.tab=nav.first;
        clock.start();
        connect(&idle.timer,&QTimer::timeout,this,[this]{
            ensureActive();
            if((!state.accepts() && !resting) || !inFront() || idle.held || gesture>=0 || idle.seconds<=0)return;
            note("idle sleep requested");
            if(!idle.power.sleep())note("idle sleep unavailable");
        });
        logging=beginSessionLog(runtimeRoot);
        bind(welcome);
        image.fill(Qt::white);
        wakeCheck.setSingleShot(true);
        connect(&wakeCheck,&QTimer::timeout,this,[this]{
            if(state.phase==Session::Connecting){
                note("wake verification delayed");
                top();
            }
        });
        paintSoon.setSingleShot(true);
        connect(&paintSoon,&QTimer::timeout,this,[this]{flush();});
        connect(&poll,&QTimer::timeout,this,[this]{check();});
        poll.start(400);
        present();
        launch();
    }
    ~Panel() override {retire();releaseSurface();}
protected:
    bool eventFilter(QObject *target,QEvent *e) override{
        // Nickel can raise an ancestor of Welcome without raising Welcome
        // itself. Restore our existing surface before Qt flushes that frame.
        // Never change the stack inside a paint handler or consume the update.
        if(e->type()==QEvent::UpdateRequest && surface && target==surface->window() &&
           state.phase!=Session::Closed && usable(home) && !inFront()){
            pause();
            if(present()){
                note("restored before paint");
                ensureActive();
            }
        }
        if(target!=surface || !surface)return false;
        switch(e->type()){
        case QEvent::Paint:paintEvent(static_cast<QPaintEvent*>(e));return true;
        case QEvent::MouseButtonPress:case QEvent::MouseButtonDblClick:
            press(static_cast<QMouseEvent*>(e)->pos());e->accept();return true;
        case QEvent::MouseMove:drag(static_cast<QMouseEvent*>(e)->pos());e->accept();return true;
        case QEvent::MouseButtonRelease:release(static_cast<QMouseEvent*>(e)->pos());e->accept();return true;
        case QEvent::TouchBegin:case QEvent::TouchUpdate:case QEvent::TouchEnd:{
            auto t=static_cast<QTouchEvent*>(e);
#if QT_VERSION >= QT_VERSION_CHECK(6,0,0)
            const auto points=t->points();
            const auto p=points.size()==1?points.first().position().toPoint():QPoint{};
#else
            const auto points=t->touchPoints();
            const auto p=points.size()==1?points.first().pos().toPoint():QPoint{};
#endif
            if(points.size()!=1){
                cancel();
                if(e->type()==QEvent::TouchEnd && state.accepts())idle.endTouch();
                else idle.beginTouch();
            }
            else if(e->type()==QEvent::TouchBegin)press(p);
            else if(e->type()==QEvent::TouchUpdate)drag(p);
            else release(p);
            e->accept();return true;
        }
        case QEvent::TouchCancel:
            cancel();
            if(state.accepts())idle.endTouch();
            else idle.stop();
            break;
        case QEvent::Hide:case QEvent::WindowDeactivate:pause();break;
        default:break;
        }
        return false;
    }
    void paintEvent(QPaintEvent *);
};
}
