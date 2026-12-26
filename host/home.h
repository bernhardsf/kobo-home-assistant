#pragma once
#include "toolbar.h"
#include "style.h"
#include "welcome-art.h"
#include <QDateTime>
#include <QTimeZone>

namespace Trial {
// Coordinates match the reviewed Clara artwork. The same rectangles are
// painted and hit-tested, including when Nickel reserves its navigation row.
class Home final : public QWidget {
    struct Target {QRect rect;QString action;};
    QList<Target> targets;
    QPainter *pen=nullptr;
    const QColor ink{"#122d38"},muted{"#49636b"},rule{"#a5b6b9"},paper{Qt::white};
    Profile config;
    Keyboard keys;
    QString batteryReturn="home",page="home",from="home",field,edit,previous,pressed,notice,verified,server;
    QJsonObject draft,link;
    int index=0,offset=0,choice=0;
    QTimer timer;
    QPointer<QProcess> task;
    bool checking=false,available=false,connected=false;
    int batteryPct=-1;
    bool charging=false;
    const QStringList langs{"English","Deutsch","Español","日本語","Français","Italiano"};
    const QStringList zones{"Local time","America/Los_Angeles","Europe/Berlin","Asia/Tokyo"};
    const QStringList languages{"en","de","es","ja","fr","it"};
    const QList<int> delays{15,30,60,120,300,600,1800,3600,10800,21600,43200,86400,0};
    const QStringList refresh{"Changes","Every page"};
    const QStringList types{"standard","custom","demo","private"};
    const QStringList modes{"Standard","Custom tabs","Demo","Reader"};
    static QString delay(int value){
        if(value==0)return "Never";
        if(value<60)return QString::number(value)+" s";
        if(value<3600)return QString::number(value/60)+" min";
        return QString::number(value/3600)+" h";
    }
    QString dashboard()const{
        if(config.mode()=="demo")return "Demo apartment";
        if(config.mode()=="private")return "Floor plan · Scenes · Tesla";
        if(config.mode()=="custom")return Navigation::from(config.data).labels.value(config.data.value("first").toInt());
        return config.value("path","/");
    }
    QString version()const{return "Kobo Home Assistant  ·  v" KOBO_RELEASE;}
    void hit(QRect r,QString a){if(!a.isEmpty())targets.append({r,a});}
    void text(QRect r,QString t,int size=36,bool bold=false,int align=Qt::AlignLeft|Qt::AlignVCenter,QColor color={}){
        auto f=font();f.setPixelSize(size);f.setBold(bold);
        while(size>24&&!(align&Qt::TextWordWrap)&&QFontMetrics(f).horizontalAdvance(t)>r.width())f.setPixelSize(--size);
        pen->setFont(f);pen->setPen(color.isValid()?color:ink);
        pen->drawText(r,align,align&Qt::TextWordWrap?t:QFontMetrics(f).elidedText(t,Qt::ElideRight,r.width()));
    }
    void icon(QRect r,QString name,bool inverse=false){
        static const auto img=QImage::fromData(symbols,sizeof(symbols),"PNG");
        static const auto light=[](){auto i=img.copy();i.invertPixels();return i;}();
        int i=0;
        for(auto key:iconKeys){
            if(name==key){pen->drawImage(r,inverse?light:img,QRect(i*48,0,48,48));return;}
            ++i;
        }
    }
    void line(int y){pen->fillRect(60,y,952,2,rule);}
    void button(QRect r,QString label,QString action,bool dark=false,QString glyph={}){
        hit(r,action);
        pen->setPen(QPen(action.isEmpty()?rule:ink,3));
        pen->setBrush(dark&&!action.isEmpty()?ink:paper);
        drawControlFrame(*pen,r);
        auto f=font();f.setPixelSize(39);f.setBold(true);
        int width=QFontMetrics(f).horizontalAdvance(label);
        if(!glyph.isEmpty() && width+90<r.width()){
            icon({r.center().x()-width/2-28,r.center().y()-21,42,42},glyph,dark);
            r.adjust(56,0,0,0);
        }
        text(r.adjusted(10,0,-10,0),label,39,true,Qt::AlignCenter,action.isEmpty()?muted:dark?paper:ink);
    }
    void full(int y,QString label,QString action,bool dark=false,QString glyph={}){
        button({60,y,952,112},label,action,dark,glyph);
    }
    void pair(int y,QString l,QString a,QString r,QString b,QString left={},QString right={}){
        button({60,y,462,112},l,a,false,left);
        button({550,y,462,112},r,b,false,right);
    }
    void heading(QString title,QString back="settings"){
        button({60,126,96,94},"",back);icon({82,147,52,52},"back");
        text({185,113,825,114},title,56,true);
    }
    void note(int y,QString label,int h=114){
        text({62,y,948,h},label,33,false,Qt::AlignVCenter|Qt::TextWordWrap,muted);
    }
    void row(int y,QString title,QString subtitle,QString action={},QString symbol={},int height=138){
        hit({60,y,952,height},action);
        int x=60;
        if(!symbol.isEmpty()){icon({60,y+height/2-23,46,46},symbol);x+=75;}
        text({x,y+height/2-52,913-x,54},title,39,true);
        text({x,y+height/2+2,917-x,52},subtitle,31,false,Qt::AlignVCenter|Qt::AlignLeft,muted);
        if(!action.isEmpty())icon({967,y+height/2-20,40,40},"next");
        line(y+height-1);
    }
    void toggle(int y,QString title,QString key,bool fallback=true){
        hit({60,y,952,115},"toggle:"+key);
        text({60,y,815,115},title,37,true);
        const bool on=config.option(key,fallback);
        pen->setPen(QPen(ink,3));pen->setBrush(on?ink:paper);drawControlFrame(*pen,QRect(948,y+27,57,57));
        if(on)icon({954,y+33,45,45},"check",true);
        line(y+114);
    }
    void top(){
        auto time=QDateTime::currentDateTime();
        QTimeZone zone(config.value("zone").toUtf8());
        if(zone.isValid())time=time.toTimeZone(zone);
        text({52,0,400,88},time.toString("HH:mm"),37,true);
        icon({740,20,48,48},connected?"wifi":"offline");icon({824,21,47,47},"battery");
        text({880,0,145,88},(charging?"+ ":"")+ (batteryPct>=0?QString::number(batteryPct)+"%":QString("—")),36,true);
        hit({806,0,260,88},"battery");pen->fillRect(0,88,1072,2,rule);
    }
    void welcome(){
        if(!config.linked()){
            static const auto image=QImage::fromData(hills,sizeof(hills),"PNG");
            pen->drawImage(64,160,image);
            text({60,566,952,106},"Home Assistant",72,true,Qt::AlignCenter);
            text({100,685,872,135},"Connect to your home or explore a sample apartment on your Kobo.",39,false,Qt::AlignCenter|Qt::TextWordWrap,muted);
            full(894,"Connect Home Assistant","connect",true,"arrow");
            full(1036,"Try the demo","demo",false,"demo");
            pair(1178,"Device settings","settings","Kobo Home","reader","settings","book");
        }else{
            static const auto logo=QImage::fromData(launchPng,sizeof(launchPng),"PNG");
            pen->drawImage(QRect(62,167,199,199),logo,QRect(318,0,324,324));
            text({301,174,708,100},"Home Assistant",62,true);
            QString status=offlineDemo()?"Local demo":!connected?"Wi-Fi offline":checking?"Checking server…":available?"Server reachable":"Server unavailable";
            icon({304,291,41,41},available&&connected?"success":"info");
            text({365,274,640,74},status,35,true);line(423);
            const QStringList labels{"Server","Account","Dashboard"},icons{"server","user","grid"};
            const QStringList vals{config.value("origin"),config.value("account","Home Assistant"),dashboard()};
            for(int i=0;i<3;++i){
                int y=425+i*122;
                icon({60,y+39,44,44},icons[i]);text({131,y,270,121},labels[i],37,true);
                text({414,y,590,121},vals[i],34,false,Qt::AlignVCenter|Qt::AlignRight);
                line(y+121);
            }
            if(!offlineDemo()&&(!available||!connected))note(795,"Settings and the demo work offline.",81);
            full(894,config.mode()=="demo"?"Open demo":"Open Home Assistant","open",true,"arrow");
            pair(1036,"Settings","settings","Demo","demo","settings","demo");
            pair(1178,"Kobo Home","reader","Power off","power","book","power");
        }
        text({50,1330,972,92},version(),29,false,Qt::AlignCenter,muted);
    }
    void overview(){
        heading("Settings","home");
        row(272,"Home Assistant",config.linked()?config.value("origin"):"Set up a connection","connect","server",152);
        row(424,"Dashboard & tabs",config.linked()?dashboard():"Choose views after sign-in",config.linked()?"dashboard":"","grid",152);
        row(576,"Display",config.pref("front-light-level","15")+"% brightness","display","sun",152);
        row(728,"Sleep & power","Sleep after "+delay(config.pref("sleep-seconds","600").toInt()),"sleep","moon",152);
        row(880,"Language & time",langs.value(languages.indexOf(config.pref("language","en"))),"locale","globe",152);
        row(1032,"Startup",config.option("boot",false)?"Open automatically":"Show Home first","startup","power",152);
        row(1184,"System","Version, recovery and reset","system","info",152);
    }
    void connection(){
        heading("Home Assistant",from);
        row(275,"Server address",server,"address","server");
        const bool lan=server.startsWith("http:");
        bool same=config.linked()&&config.value("origin")==server;
        full(454,checking?"Testing…":"Test connection",checking?"":"probe",false,"wifi");
        note(587,lan?"HTTP is unencrypted. Only use it on a trusted local network.":"Enter the server address without a dashboard path.");
        if(same){
            row(730,"Account label",config.value("account","Home Assistant"),"account","user");
            pair(914,"Sign out","signout","Sign in again",verified==server?"sign":"", "user","lock");
        }else{
            note(713,"Home Assistant handles your password and verification. Your current setup stays in place until sign-in succeeds.",159);
            full(914,"Sign in to Home Assistant",!verified.isEmpty()&&verified==server?"sign":"",true,"lock");
        }
        full(1270,same?"Choose dashboard":"Cancel",same?"dashboard":from,same);
    }
    void dashboardPage(){
        heading("Dashboard & tabs","settings");
        auto type=draft.value("mode").toString();
        int n=config.option("reader",false)?4:3;
        for(int i=0;i<n;++i)button({60+952*i/n,274,952/n-4,96},modes[i],"mode:"+types[i],type==types[i]);
        if(type=="custom"){
            const auto items=draft.value("tabs").toArray();
            note(388,"First three tabs stay visible. Find the rest under ⋮.",83);
            for(int i=0;i<4&&offset+i<items.size();++i){
                auto item=items[offset+i].toObject();
                row(483+i*122,QString::number(offset+i+1)+"   "+item.value("name").toString(),item.value("path").toString(),"edit:"+QString::number(offset+i),"edit",121);
            }
            button({60,984,330,94},"+ Add tab",items.size()<10?"add":"");
            button({410,984,283,94},"Previous",offset>0?"prev":"");
            button({715,984,297,94},"Next",offset+4<items.size()?"next":"");
            row(1085,"Default tab",items.isEmpty()?QString("Add a tab"):items.at(draft.value("first").toInt()).toObject().value("name").toString(),items.size()>1?"choose:first":"","grid",122);
        }else if(type=="standard"){
            note(405,"Home Assistant supplies the dashboard and its navigation.");
            row(572,"Dashboard URL",draft.value("path").toString("/"),"path","link");
        }else if(type=="private"){
            note(410,"Use this reader’s existing single-page dashboard and its three built-in controls.");
            row(570,"Dashboard URL",draft.value("reader_path").toString(),"","link");
        }else note(420,"Try eight lights, four scenes, climate and energy offline. The demo never sends a command to your home.");
        button({60,1278,356,107},"Preview","preview",false,"demo");
        button({444,1278,568,107},"Save dashboard","save",true,"check");
    }
    void editTab(){
        heading("Edit tab","return-draft");
        row(302,"Name",link.value("name").toString("Enter a name"),"name","edit");
        row(462,"Home Assistant URL",link.value("path").toString("Enter a path"),"url","link");
        note(626,"Use a path or a full address on the same Home Assistant server.");
        const auto list=draft.value("tabs").toArray();
        if(index<list.size()){
            pair(785,"Move earlier",index>0?"earlier":"","Move later",index+1<list.size()?"later":"");
            full(934,"Remove tab","remove");
        }
        full(1270,"Done","save-link",true,"check");
    }
    void editPage(){
        heading("Edit "+field,previous);
        text({60,278,950,120},edit.right(50)+"│",39,true);line(407);
        note(434,"Use Delete to erase a character or Clear to start again.");
        pair(770,"Clear","clear","Apply","apply");
        keys.paint(*pen,985);
    }
    void slider(int y, int value,QString action){
        hit({61,y,950,92},action);
        pen->fillRect(75,y+36,922,18,rule);
        pen->fillRect(75,y+36,922*value/100,18,ink);
        pen->setPen(QPen(ink,4));pen->setBrush(paper);pen->drawEllipse(QPoint(75+922*value/100,y+45),25,25);
    }
    void options(){
        if(page=="display"||page=="battery"){
            heading(page=="battery"?"Battery":"Display",page=="battery"?batteryReturn:"settings");
            text({60,277,950,85},"Brightness   "+config.pref("front-light-level","15")+"%",41,true);
            slider(382,qBound(1,config.pref("front-light-level","15").toInt(),100),"brightness");
            row(535,"Light off after",delay(config.pref("front-light-seconds","30").toInt()),"choose:front-light-seconds","sun");
            row(696,"Sleep after",delay(config.pref("sleep-seconds","600").toInt()),"choose:sleep-seconds","moon");
            row(866,"Screen redraw",config.value("refresh","Changes"),"choose:refresh","demo");
            note(1013,"Brightness applies when you open the dashboard. Battery and Display share the same settings.");
        }else if(page=="sleep"){
            heading("Sleep & power");
            row(280,"Sleep after",delay(config.pref("sleep-seconds","600").toInt()),"choose:sleep-seconds","moon");
            toggle(463,"Resume dashboard on wake","resume");
            toggle(590,"Warn below 10% battery","warning");
            row(756,"Sleep screen","Kobo default","","moon");
            note(930,"Your Kobo handles sleep and keeps its current artwork. Turning off resume returns you to Home after sleep.");
        }else if(page=="startup"){
            heading("Startup");toggle(300,"Open Home Assistant on boot","boot",false);
            note(465,"Tap during startup to stay on Home. Opening the dashboard requires a signed-in account and Wi-Fi.");
        }else if(page=="locale"){
            heading("Language & time");
            row(310,"Dashboard language",langs.value(languages.indexOf(config.pref("language","en"))),"choose:language","globe");
            row(480,"Home clock",config.value("zone","Local time"),"choose:zone","globe");
            note(654,"The launcher uses English. The language setting applies to reader controls and supported dashboards.");
        }else{
            heading("System");
            row(280,"Software",version(),"","info");
            row(425,"Wi-Fi",connected?"Network route available":"No network route","wifi","wifi");
            row(570,"Account",config.linked()?"Session saved":"Signed out","","user");
            row(715,"Recovery","Return to Kobo Home","reader","book");
            row(860,"Reset preferences","Keep your connection and sign-in","reset","reset");
        }
        full(1275,"Done",page=="battery"?batteryReturn:"settings",true,"check");
    }
    QStringList choices()const{
        if(field=="language")return langs;
        if(field=="zone")return zones;
        if(field=="refresh")return refresh;
        if(field=="first")return Navigation::from(draft).labels;
        QStringList list;
        for(auto t:delays){list<<delay(t);if(field=="front-light-seconds"&&t==600)break;}
        return list;
    }
    void choose(){
        heading("Choose an option",previous);
        auto list=choices();int cols=list.size()>7?2:1;
        for(int i=0;i<list.size();++i)button({60+i%cols*486,296+i/cols*149,cols==2?465:950,108},list[i],"pick:"+QString::number(i),choice==i);
    }
    void confirmation(){
        bool power=page=="power",reset=page=="reset",http=page=="http";
        heading(power?"Power off":reset?"Reset preferences":http?"Unencrypted connection":"Sign out",power?"home":reset?"system":"connect");
        note(327,power?"Shut down this Kobo? Use the power button to start it again.":reset?"Restore the display, language, sleep and startup defaults?":http?"HTTP exposes sign-in and session traffic to anyone who can intercept it. Continue only on a trusted home network.":"Revoke this reader’s Home Assistant session? You will need to sign in again.",206);
        full(931,power?"Power off":reset?"Reset":http?"Continue on this network":"Sign out",power?"shutdown":reset?"defaults":http?"authorize":"revoke",true);
        full(1082,"Cancel",power?"home":reset?"system":"connect");
    }
    #include "demo.inc"
    #include "actions.inc"
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);pen=&p;p.scale(width()/1072.,height()/1448.);p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(0,0,1072,1448,paper);targets.clear();top();
        if(page=="home")welcome();
        else if(page=="settings")overview();
        else if(page=="connect")connection();
        else if(page=="dashboard")dashboardPage();
        else if(page=="link")editTab();
        else if(page=="edit")editPage();
        else if(page=="choose")choose();
        else if(page=="demo"||page=="preview")example();
        else if(QStringList{"power","signout","reset","http"}.contains(page))confirmation();
        else options();
        if(!notice.isEmpty()){
            p.fillRect(49,1151,976,103,paper);text({55,1151,958,103},notice,33,true,Qt::AlignCenter|Qt::TextWordWrap);
        }
        pen=nullptr;
    }
    bool event(QEvent *e)override{
        switch(e->type()){
        case QEvent::TouchBegin:case QEvent::TouchUpdate:case QEvent::TouchEnd:{
            auto t=static_cast<QTouchEvent*>(e);
#if QT_VERSION >= QT_VERSION_CHECK(6,0,0)
            auto points=t->points();
            auto pos=points.size()==1?points.first().position().toPoint():QPoint(-99,-99);
#else
            auto points=t->touchPoints();
            auto pos=points.size()==1?points.first().pos().toPoint():QPoint(-99,-99);
#endif
            if(e->type()!=QEvent::TouchBegin&&e->type()!=QEvent::TouchEnd&&points.size()>1)pressed.clear();
            if(e->type()!=QEvent::TouchUpdate)touch(pos,e->type()==QEvent::TouchBegin);
            e->accept();return true;
        }
        case QEvent::MouseButtonPress:case QEvent::MouseButtonRelease:
            touch(static_cast<QMouseEvent*>(e)->pos(),e->type()==QEvent::MouseButtonPress);e->accept();return true;
        case QEvent::WindowDeactivate:case QEvent::TouchCancel:case QEvent::Hide:
            pressed.clear();if(page=="power")page="home";break;
        default:break;
        }
        return QWidget::event(e);
    }
public:
    explicit Home(QWidget *parent,QString root=trial):QWidget(parent),config(root){
        setObjectName("vineaWelcome");setAttribute(Qt::WA_AcceptTouchEvents);setAttribute(Qt::WA_OpaquePaintEvent);
        setGeometry(parent->rect());show();raise();
        connect(&timer,&QTimer::timeout,this,[this]{sample();});
        timer.start(15000);
        sample();
        if(!config.readable)notice="Unrecognized configuration. Restore the previous package.";
    }
    bool autoOpen()const{return config.option("boot",false)&&config.linked();}
    bool offlineDemo()const{return config.mode()=="demo";}
    bool readyToOpen()const{
        if(offlineDemo())return true;
#ifdef __linux__
        return wifi_connected("/proc/net/route","/sys/class/net");
#else
        return connected;
#endif
    }
    void requestOpen(){
        if(!config.linked()||Panel::current())return;
        if(config.mode()=="demo"){from="home";view=0;go("demo");return;}
        if(!hasSession())return;
        if(!connected)savedNetwork();
        go("home");Panel::showDashboard(this,Navigation::from(config.data));
    }
};
}
