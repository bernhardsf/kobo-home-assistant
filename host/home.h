#pragma once
#include "toolbar.h"
#include "style.h"
#include "gallery.h"
#include <QDateTime>
#include <QTimeZone>

namespace KoboHA {
// Coordinates match the reviewed Clara artwork. The same rectangles are
// painted and hit-tested, including when Nickel reserves its navigation row.
class Home final : public QWidget {
    struct Target {QRect rect;QString action;};
    QList<Target> targets;
    QPainter *pen=nullptr;
    const QColor ink{"#141414"},muted{"#505050"},rule{"#bababa"},paper{Qt::white};
    Profile config;
    Keyboard keys;
    QString batteryReturn="home",page="home",from="home",field,edit,previous,pressed,notice,verified,server;
    QJsonObject draft,link;
    int index=0,position=0,offset=0,choice=0;
    QTimer timer;
    QPointer<QProcess> task;
    bool checking=false,available=false,connected=false;
    int batteryPct=-1;
    bool charging=false;
    static QStringList locales(bool names){
        QStringList result;
        for(const auto &item:readerLabels)result<<QString::fromUtf8(names?item.name:item.code);
        return result;
    }
    const QStringList langs=locales(true);
    const QStringList zones{"Local time","America/Los_Angeles","Europe/Berlin","Asia/Tokyo"};
    const QStringList languages=locales(false);
    const QList<int> delays{15,30,60,120,300,600,1800,3600,10800,21600,43200,86400,0};
    const QStringList refresh{"Changes","Every page"};
    const QStringList types{"standard","custom","demo"};
    const QStringList modes{"Standard","Custom tabs","Demo"};
    static QString delay(int value){
        if(value==0)return "Never";
        if(value<60)return QString::number(value)+" s";
        if(value<3600)return QString::number(value/60)+" min";
        return QString::number(value/3600)+" h";
    }
    QString dashboardSummary()const{
        if(config.mode()=="demo")return "Demo";
        if(config.mode()=="standard")return "Standard";
        const int count=Navigation::from(config.data).count();
        return count==1?"1 tab":QString::number(count)+" tabs";
    }
    QString connectionStatus()const{
        if(offlineDemo())return "Local demo";
        if(!connected)return "Wi-Fi offline";
        if(checking)return "Checking server…";
        return available?"Server reachable":"Server unavailable";
    }
    QString version()const{return "Kobo Home Assistant  ·  v" KOBO_RELEASE;}
    void hit(QRect r,QString a){if(!a.isEmpty())targets.append({r,a});}
    void text(QRect r,QString t,int size=36,bool bold=false,int align=Qt::AlignLeft|Qt::AlignVCenter,QColor color={}){
        auto f=font();f.setPixelSize(size);f.setBold(bold);
        while(size>24&&!(align&Qt::TextWordWrap)&&QFontMetrics(f).horizontalAdvance(t)>r.width())f.setPixelSize(--size);
        pen->setFont(f);pen->setPen(color.isValid()?color:ink);
        pen->drawText(r,align,align&Qt::TextWordWrap?t:QFontMetrics(f).elidedText(t,Qt::ElideRight,r.width()));
    }
    void title(QRect r,QString label,int size,int align=Qt::AlignLeft|Qt::AlignVCenter){
        QFont f("Georgia");
        f.setStyleHint(QFont::Serif);f.setPixelSize(size);f.setBold(true);
        while(size>32&&QFontMetrics(f).horizontalAdvance(label)>r.width())f.setPixelSize(--size);
        pen->setFont(f);pen->setPen(ink);
        pen->drawText(r,align,label);
    }
    void icon(QRect r,QString name,bool inverse=false){
        drawGlyph(*pen,r,name,inverse);
    }
    void line(int y,bool strong=false){pen->fillRect(60,y,952,strong?3:2,strong?ink:rule);}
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
    void heading(QString label,QString back="settings"){
        const bool overview=page=="settings";
        hit({60,101,overview?234:96,134},back);
        pen->save();
        pen->translate(82,168);pen->rotate(180);
        icon({-24,-24,48,48},"next");
        pen->restore();
        if(overview){
            text({112,101,174,134},"Home",37);
            text({294,101,484,134},label,55,true,Qt::AlignCenter);
        }else text({159,101,853,134},label,55,true);
        line(235,true);
    }
    void note(int y,QString label,int h=114){
        text({62,y,948,h},label,33,false,Qt::AlignVCenter|Qt::TextWordWrap,muted);
    }
    // Reserve the value column for short summaries. URLs and long labels
    // use the full width on a second line, in the same touch rectangle.
    void row(int y,QString label,QString value,QString action={},int height=138){
        hit({60,y,952,height},action);
        const int space=action.isEmpty()?952:887;
        auto f=font();f.setBold(false);f.setPixelSize(40);
        const int left=QFontMetrics(f).horizontalAdvance(label)+32;
        f.setPixelSize(35);
        if(left+QFontMetrics(f).horizontalAdvance(value)>space){
            text({60,y+height/2-51,space,54},label,39);
            text({60,y+height/2+3,space,48},value,33,false,Qt::AlignVCenter|Qt::AlignLeft,muted);
        }else{
            text({60,y,left,height},label,40);
            text({60+left,y,space-left,height},value,35,false,Qt::AlignVCenter|Qt::AlignRight,muted);
        }
        if(!action.isEmpty()){
            const bool choice=action.startsWith("choose:");
            pen->save();pen->translate(992,y+height/2);
            if(choice)pen->rotate(90);
            icon({-19,-19,38,38},"next");pen->restore();
        }
        line(y+height-2);
    }
    void toggle(int y,QString title,QString key,bool fallback=true){
        hit({60,y,952,115},"toggle:"+key);
        text({60,y,850,115},title,40);
        const bool on=key=="chargeBoost"?powerPolicy().boost():key=="includeViews"?draft.value(key).toBool():config.option(key,fallback);
        pen->setPen(QPen(ink,3));pen->setBrush(on?ink:paper);drawControlFrame(*pen,QRect(948,y+27,57,57));
        if(on)icon({954,y+33,45,45},"check",true);
        line(y+114);
    }
    void top(){
        auto time=QDateTime::currentDateTime();
        QTimeZone zone(config.value("zone").toUtf8());
        if(zone.isValid())time=time.toTimeZone(zone);
        text({60,0,400,96},time.toString("HH:mm"),35,true);
        icon({740,24,48,48},connected?"wifi":"offline");icon({824,24,48,48},"battery");
        text({880,0,145,96},(charging?"+ ":"")+ (batteryPct>=0?QString::number(batteryPct)+"%":QString("—")),35);
        if(page=="home"||page=="settings"){
            pen->setPen(QPen(ink,2));pen->setBrush(paper);
            pen->drawRect(634,26,44,44);
            text({634,25,45,46},QString(QChar::fromLatin1(powerPolicy().active(charging))),31,true,Qt::AlignCenter);
            hit({602,0,108,96},"battery");
            hit({806,0,260,96},"battery");
        }
    }
    void homeAction(int y,QString label,QString action,QString glyph){
        hit({60,y,952,128},action);
        icon({60,y+40,48,48},glyph);
        text({132,y,810,128},label,41);
        icon({973,y+45,38,38},"next");
        if(action!="power")line(y+126);
    }
    void welcome(){
        static const auto image=QImage::fromData(hills,sizeof(hills),"PNG").convertToFormat(QImage::Format_Grayscale8);
        if(!config.linked()){
            pen->drawImage(64,160,image);
            title({60,566,952,106},"Home Assistant",72,Qt::AlignCenter);
            text({100,685,872,135},"Connect to your home or explore a sample apartment on your Kobo.",39,false,Qt::AlignCenter|Qt::TextWordWrap,muted);
            full(894,"Connect Home Assistant","connect",true,"arrow");
            full(1036,"Try the demo","demo",false,"demo");
            pair(1178,"Device settings","settings","Kobo Home","reader","settings","book");
        }else{
            static const auto banner=image.scaledToWidth(780,Qt::SmoothTransformation);
            pen->drawImage(146,109,banner);
            title({60,432,952,95},"Home Assistant",73,Qt::AlignCenter);
            QString status=connectionStatus();
            const QString account=config.value("account");
            if(!offlineDemo()&&!account.isEmpty())status+=" · "+account;
            auto f=font();f.setPixelSize(35);f.setBold(false);
            const int w=qMin(880,QFontMetrics(f).horizontalAdvance(status)+6);
            icon({(1072-w-56)/2,542,40,40},connected&&available&&!offlineDemo()?"success":"info");
            text({(1072-w+56)/2,529,w,66},status,35,false,Qt::AlignCenter);
            full(628,offlineDemo()?"Open demo":"Open Home Assistant","open",true,"arrow");
            homeAction(770,"Settings","settings","settings");
            homeAction(898,"Try the demo","demo","demo");
            homeAction(1026,"Kobo Home","reader","book");
            homeAction(1154,"Power off","power","power");
        }
        text({50,1330,972,92},version(),29,false,Qt::AlignCenter,muted);
    }
    void overview(){
        heading("Settings","home");
        const bool linked=config.linked();
        title({60,294,952,81},"Home Assistant",52);line(394,true);
        row(397,"Connection",linked?connectionStatus():"Set up","connect",122);
        row(519,"Dashboard & tabs",linked?dashboardSummary():"Sign in first",linked?"dashboard":"",122);
        row(641,"Startup",config.option("boot",false)?"Auto-open":"Home","startup",122);
        title({60,797,952,81},"Device",52);line(897,true);
        row(900,"Display",config.pref("front-light-level","15")+"% brightness","display",122);
        row(1022,"Sleep & power",delay(config.pref("sleep-seconds","600").toInt()),"sleep",122);
        row(1144,"Language & time",langs.value(languages.indexOf(config.pref("language","en"))),"locale",122);
        row(1266,"System","v" KOBO_RELEASE,"system",122);
    }
    void connection(){
        heading("Home Assistant",from);
        row(275,"Server address",server,"address");
        const bool lan=server.startsWith("http:");
        bool same=config.linked()&&config.value("origin")==server;
        full(454,checking?"Testing…":"Test connection",checking?"":"probe",false,"wifi");
        note(587,lan?"HTTP is unencrypted. Only use it on a trusted local network.":"Enter the server address without a dashboard path.");
        if(same){
            row(730,"Account label",config.value("account","Home Assistant"),"account");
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
        for(int i=0;i<3;++i)button({60+318*i,267,314,96},modes[i],"mode:"+types[i],type==types[i]);
        bool ready=true;
        if(type=="custom"){
            const auto nav=Navigation::from(draft);
            ready=!nav.labels.isEmpty();
            title({60,397,580,96},"Header tabs",46);
            button({718,397,294,94},"Add tab",nav.pins<maxPins?"add":"",false,"plus");
            if(previewMore){draftHeader(522,true);return;}
            if(ready){
                note(629,"Tap a tab to edit it. The first three appear by default.",76);
                row(712,"Default tab",nav.labels[nav.first],nav.pins>1?"choose:first":"",112);
            }else{
                text({60,518,952,123},"No tabs yet",41,true,Qt::AlignCenter);
                note(662,"Add a tab or import tabs.json from the USB app folder.");
            }
            toggle(830,"Include Home Assistant views","includeViews",false);
            pair(976,"Import JSON","import","Export JSON",ready?"export":"","upload","download");
            note(1102,"USB folder   .adds/kobrowser/v2/",82);
        }else if(type=="standard"){
            note(405,"Home Assistant supplies the dashboard and its navigation.");
            row(572,"Dashboard URL",draft.value("path").toString("/"),"path");
        }else note(420,"Try eight lights, four scenes, climate and energy offline. The demo never sends a command to your home.");
        button({60,1278,356,107},"Preview",ready?"preview":"",false,"demo");
        button({444,1278,568,107},"Save dashboard",ready?"save":"",true,"check");
        if(type=="custom"&&ready)draftHeader(522,true);
    }
    void editTab(){
        const auto list=draft.value("tabs").toArray();
        heading(index<list.size()?"Edit tab":"Add tab","return-draft");
        row(255,"Name",link.value("name").toString("Enter a name"),"name",119);
        row(375,"Home Assistant URL",link.value("path").toString("Enter a path"),"url",119);
        row(495,"Icon",iconTitles.value(tabIcons.indexOf(link.value("icon").toString("link"))),"choose:icon",119);
        row(615,"Open",link.contains("section")?"Section "+QString::number(link.value("section").toInt()):QString("Whole page"),"choose:section",119);
        note(748,"Use sections only for a compatible single-page dashboard.",90);
        row(850,"Position",positionLabel(position),"choose:position",118);
        if(index<list.size())full(1000,"Remove tab","remove");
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
    PowerPolicy powerPolicy()const{return PowerPolicy(config.root+"settings/power-mode");}
    int lightDefault()const{return powerPolicy().active(charging)=='P'?30:15;}
    int lightSeconds()const{
        const int n=config.pref("front-light-seconds","").toInt();
        return n>0?n:lightDefault();
    }
    void options(){
        if(page=="display"||page=="battery"){
            heading(page=="battery"?"Battery":"Display",page=="battery"?batteryReturn:"settings");
            text({60,277,700,85},"Brightness",41,true);
            text({760,277,250,85},config.pref("front-light-level","15")+"%",41,true,Qt::AlignVCenter|Qt::AlignRight);
            slider(382,qBound(1,config.pref("front-light-level","15").toInt(),100),"brightness");
            row(535,"Light off after",delay(lightSeconds()),"choose:front-light-seconds");
            row(696,"Sleep after",delay(config.pref("sleep-seconds","600").toInt()),"choose:sleep-seconds");
            row(866,"Screen redraw",config.value("refresh","Changes"),"choose:refresh");
            const auto power=powerPolicy();
            const QStringList modes{"Performance","Balanced","Eco"};
            for(int i=0;i<3;i++){
                const auto code=QString("PBE").mid(i,1);
                button({60+i*319,1030,314,96},modes[i],"profile:"+code,power.choice.left(1)==code.toLatin1());
            }
            toggle(1135,"Use Performance while charging","chargeBoost");
        }else if(page=="sleep"){
            heading("Sleep & power");
            row(280,"Sleep after",delay(config.pref("sleep-seconds","600").toInt()),"choose:sleep-seconds");
            toggle(463,"Resume dashboard on wake","resume");
            toggle(590,"Warn below 10% battery","warning");
            row(756,"Sleep screen",gallery.summary(),"gallery");
            note(930,"Choose one picture or let Kobo pick at random. Turning off resume returns you to Home after sleep.");
        }else if(page=="startup"){
            heading("Startup");toggle(300,"Open Home Assistant on boot","boot",false);
            note(465,"Tap during startup to stay on Home. Opening the dashboard requires a signed-in account and Wi-Fi.");
        }else if(page=="locale"){
            heading("Language & time");
            row(310,"Dashboard language",langs.value(languages.indexOf(config.pref("language","en"))),"choose:language");
            row(480,"Home clock",config.value("zone","Local time"),"choose:zone");
            note(654,"The launcher uses English. The language setting applies to reader controls and supported dashboards.");
        }else{
            heading("System");
            row(280,"Software",version(),"");
            row(425,"Wi-Fi",connected?"Network route available":"No network route","wifi");
            row(570,"Account",config.linked()?"Session saved":"Signed out","");
            row(715,"Recovery","Return to Kobo Home","reader");
            row(860,"Reset preferences","Keep your connection and sign-in","reset");
        }
        full(1275,"Done",page=="battery"?batteryReturn:"settings",true);
    }
    QString positionLabel(int i)const{
        return QString::number(i+1)+(i<3?" · Header":" · More tabs");
    }
    QStringList choices()const{
        if(field=="position"){
            QStringList positions;
            int n=qMax(index+1,int(draft.value("tabs").toArray().size()));
            for(int i=0;i<n;++i)positions<<positionLabel(i);
            return positions;
        }
        if(field=="language")return langs;
        if(field=="zone")return zones;
        if(field=="refresh")return refresh;
        if(field=="icon")return iconTitles;
        if(field=="section")return {"Whole page","Section 1","Section 2","Section 3"};
        if(field=="first")return Navigation::from(draft).labels;
        QStringList list;
        for(auto t:delays){list<<delay(t);if(field=="front-light-seconds"&&t==600)break;}
        return list;
    }
    void choose(){
        heading("Choose an option",previous);
        auto list=choices();int cols=list.size()>7?2:1;
        bool paged=list.size()>14;
        int start=paged?offset:0;
        for(int i=start;i<list.size()&&i<start+(paged?12:14);++i)
            button({60+(i-start)%cols*486,296+(i-start)/cols*149,cols==2?465:950,108},list[i],"pick:"+QString::number(i),choice==i,field=="icon"?tabIcons[i]:QString());
        if(paged)pair(1245,"Previous",offset?"prev":"","Next",offset+12<list.size()?"next":"");
    }
    void confirmation(){
        bool power=page=="power",reset=page=="reset",http=page=="http";
        heading(power?"Power off":reset?"Reset preferences":http?"Unencrypted connection":"Sign out",power?"home":reset?"system":"connect");
        note(327,power?"Shut down this Kobo? Use the power button to start it again.":reset?"Restore the display, language, sleep and startup defaults?":http?"HTTP exposes sign-in and session traffic to anyone who can intercept it. Continue only on a trusted home network.":"Revoke this reader’s Home Assistant session? You will need to sign in again.",206);
        full(931,power?"Power off":reset?"Reset":http?"Continue on this network":"Sign out",power?"shutdown":reset?"defaults":http?"authorize":"revoke",true);
        full(1082,"Cancel",power?"home":reset?"system":"connect");
    }
    // Nickel can reserve part of HomePageView for its own navigation.
    // Use the same centered canvas for painting, hit tests and partial updates.
    static constexpr int canvasWidth=1072,canvasHeight=1448;
    QTransform canvasTransform() const {
        const qreal scale=qMin(qreal(width())/canvasWidth,qreal(height())/canvasHeight);
        return QTransform(scale,0,0,scale,(width()-canvasWidth*scale)/2,
                          (height()-canvasHeight*scale)/2);
    }
    void updateCanvas(QRect area){
        update(canvasTransform().mapRect(QRectF(area)).toAlignedRect());
    }
    #include "gallery.inc"
    #include "demo.inc"
    #include "actions.inc"
protected:
    void paintEvent(QPaintEvent*)override{
        QPainter p(this);pen=&p;
        p.fillRect(rect(),paper);
        p.setWorldTransform(canvasTransform());
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        targets.clear();top();
        if(page=="home")welcome();
        else if(page=="settings")overview();
        else if(page=="gallery"||page=="art-help")artwork();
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
    explicit Home(QWidget *parent,QString root=runtimeRoot):QWidget(parent),config(root){
        setObjectName("koboHaWelcome");setAttribute(Qt::WA_AcceptTouchEvents);setAttribute(Qt::WA_OpaquePaintEvent);
        setGeometry(parent->rect());show();raise();
        connect(&timer,&QTimer::timeout,this,[this]{sample();});
        artTimer.setSingleShot(true);
        connect(&artTimer,&QTimer::timeout,this,[this]{artStep();});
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
