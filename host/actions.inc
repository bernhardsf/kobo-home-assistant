    bool hasSession()const{return !QFileInfo::exists("/tmp/kobrowser.state")&&!QFileInfo::exists("/tmp/clara-handoff.lock");}
    void sample(){
        if(!isVisible()||Panel::current())return;
#ifdef __linux__
        auto level=battery_read("/sys/class/power_supply");
        batteryPct=level.percent;charging=level.charging;
        bool linkUp=wifi_connected("/proc/net/route","/sys/class/net");
#else
        batteryPct=78;
        bool linkUp=false;
#endif
        if(linkUp!=connected){
            connected=linkUp;available=false;
            if(connected&&config.linked()&&config.mode()!="demo"&&page=="home")probe(true);
            update();
        }else updateCanvas({0,0,canvasWidth,120});
    }
    void go(QString next){
        if(next=="sleep")gallery.scan(config.root);
        if(page=="gallery"){artTimer.stop();thumbs.clear();}
        if(next=="home"){config.reload();if(!config.linked())available=false;}
        if(next=="connect"&&page!="signout"&&page!="http"){
            from=page=="home"?"home":"settings";server=config.value("origin","https://homeassistant.local:8123");verified.clear();
        }
        if(next=="dashboard"){
            draft=tabDraft(config.data);offset=0;previewMore=false;
        }
        page=next;pressed.clear();notice.clear();update();
    }
    void utility(QStringList args,std::function<void(QString)> callback){
        if(task)return;
        auto child=new QProcess(this);task=child;
        child->setStandardErrorFile(QProcess::nullDevice());
        auto finish=[this,child,callback](bool ok){
            if(task!=child)return;
            task=nullptr;checking=false;
            callback(ok?QString::fromUtf8(child->readAllStandardOutput()).trimmed():QString());
            child->deleteLater();update();
        };
        connect(child,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),this,[finish](int code,QProcess::ExitStatus status){finish(code==0&&status==QProcess::NormalExit);});
        connect(child,&QProcess::errorOccurred,this,[finish](QProcess::ProcessError error){if(error==QProcess::FailedToStart)finish(false);});
        QTimer::singleShot(14000,child,[child]{child->kill();});
        child->start(config.root+"panel",args);
    }
    void probe(bool background){
        auto address=background?config.value("origin"):server;
        if(task||address.isEmpty())return;
        checking=true;
        if(!background){verified.clear();if(!connected)savedNetwork();}
        utility({"probe",address,address.startsWith("http:")?"lan":"secure"},[this,address,background](QString result){
            const bool ok=result=="reachable";
            if(address==config.value("origin"))available=ok;
            if(!background&&page=="connect"&&address==server){
                verified=ok?address:QString();
                notice=ok?"Home Assistant is reachable.":"Cannot reach Home Assistant. Check Wi-Fi, address and HTTPS.";
            }
        });
    }
    void authorize(){
        if(server.isEmpty()||server!=verified||!hasSession()||Panel::current())return;
        Navigation nav;nav.legacy=false;nav.auth=server;
        QPointer<Home> owner(this);
        nav.done=[owner](bool success){
            if(!owner)return;
            owner->config.reload();owner->verified.clear();
            owner->go(success?"dashboard":"home");
            if(success)owner->available=true;
        };
        go("home");
        Panel::showDashboard(this,nav);
    }
    void touch(QPoint pt,bool down){
        if(width()<1||height()<1||!isVisible()||Panel::current())return;
        const QPointF local=canvasTransform().inverted().map(QPointF(pt));
        if(local.x()<0 || local.y()<0 || local.x()>=canvasWidth || local.y()>=canvasHeight){
            pressed.clear();return;
        }
        pt=QPoint(int(local.x()),int(local.y()));
        QString a;
        for(const auto &t:targets)if(t.rect.contains(pt))a=t.action;
        if(page=="edit"&&pt.y()>=985)a="key";
        if(down){pressed=a;return;}
        if(a.isEmpty()||a!=pressed){pressed.clear();return;}
        pressed.clear();
        if(a=="battery"&&page!="home"&&page!="settings")return;
        notice.clear();
        act(a,pt);
        if(a=="key")updateCanvas({0,240,canvasWidth,canvasHeight-240});
        else update();
    }
    void applyEdit(){
        auto value=edit.trimmed();
        if(field=="address"){
            auto address=originOf(value);
            if(address.isEmpty()){notice="Enter a server address without a path.";return;}
            server=address;verified.clear();
        }else if(field=="name"||field=="account"){
            if(value.isEmpty()||value.size()>(field=="name"?24:30)){notice="Use a shorter, non-empty name.";return;}
            if(field=="account"){
                if(!config.set("account",value)){notice="Could not save the label.";return;}
            }else link["name"]=value;
        }else{
            QString path=localPath(config.value("origin"),value);
            if(path.isEmpty()){notice="Use a dashboard path on this server.";return;}
            if(field=="url")link["path"]=path;else draft["path"]=path;
        }
        page=previous;edit.clear();
    }
    void applyLink(QString op){
        QJsonArray items=draft.value("tabs").toArray();
        int first=draft.value("first").toInt();
        if(op=="remove"){
            items.removeAt(index);
            if(first==index)first=0;else if(first>index)--first;
        }else{
            if(link.value("name").toString().isEmpty()||link.value("path").toString().isEmpty()){notice="Add a name and a URL.";return;}
            for(int j=0;j<items.size();++j)if(j!=index){
                auto other=items[j].toObject();
                if(!other.value("name").toString().compare(link.value("name").toString(),Qt::CaseInsensitive)){notice="Choose a unique name.";return;}
                if(other.value("path")==link.value("path")&&other.value("section")==link.value("section")){notice="That view already has a tab.";return;}
            }
            if(index<items.size())items.removeAt(index);
            items.insert(position,link);
            if(first==index)first=position;
            else if(index<first&&position>=first)--first;
            else if(index>first&&position<=first)++first;
        }
        draft["tabs"]=items;draft["first"]=first;page="dashboard";
    }
    void pick(int i){
        bool ok=true;
        if(field=="first")draft["first"]=i;
        else if(field=="position")position=i;
        else if(field=="icon")link["icon"]=tabIcons[i];
        else if(field=="section"){if(i)link["section"]=i;else link.remove("section");}
        else if(field=="language")ok=config.write("language",languages[i]);
        else if(field=="refresh"||field=="zone")ok=config.set(field,choices()[i]);
        else ok=config.write(field,QString::number(delays[i]));
        page=previous;if(!ok)notice="Could not save the setting.";
    }
    void act(const QString &action,QPoint pt){
        QString op=action.section(':',0,0),arg=action.section(':',1);
        int i=arg.toInt(),pct=qBound(0,(pt.x()-75)*100/922,100);
        if(artAction(op,i))return;
        if((page=="demo"||page=="preview"||page=="dashboard")&&exampleAction(op,i,pct))return;
        if(op=="reader"){go("home");hide();return;}
        if(op=="open"){requestOpen();return;}
        if(op=="demo"){from="home";view=0;go("demo");return;}
        if(op=="wifi"){notice=savedNetwork()?"Requested saved Wi-Fi.":"Wi-Fi control unavailable.";return;}
        if(op=="probe"){probe(false);return;}
        if(op=="sign"){if(server.startsWith("http:"))go("http");else authorize();return;}
        if(op=="authorize"){authorize();return;}
        if(op=="revoke"){
            if(task)return;
            notice="Signing out…";
            utility({"revoke"},[this](QString result){
                if(result!="revoked"){notice="Could not revoke the session. Reconnect and retry.";return;}
                auto cfg=config.data;for(auto k:{"key","origin","account","path","tabs","first","includeViews","reader","reader_path","mode","allow_http"})cfg.remove(k);
                cfg["boot"]=false;config.save(cfg);go("home");
            });return;
        }
        if(op=="shutdown"){
#ifdef __linux__
            auto instance=reinterpret_cast<void*(*)()>(dlsym(RTLD_DEFAULT,"_ZN22N3PowerWorkflowManager14sharedInstanceEv"));
            auto shutdown=reinterpret_cast<void(*)(void*,bool)>(dlsym(RTLD_DEFAULT,"_ZN22N3PowerWorkflowManager8powerOffEb"));
            auto manager=instance?instance():nullptr;
            if(manager&&shutdown&&usable(this)){shutdown(manager,false);return;}
#endif
            notice="Shutdown is unavailable.";return;
        }
        if(op=="defaults"){
            auto data=config.data;for(auto k:{"zone","refresh","boot","warning","resume"})data.remove(k);
            if(config.save(data)&&config.write("front-light-level","15")&&config.write("power-mode","B1")&&config.write("front-light-seconds","auto")&&
               config.write("sleep-seconds","600")&&config.write("language","en"))go("settings");
            else notice="Could not restore all preferences.";
            return;
        }
        if(op=="battery"){batteryReturn=page;go("battery");return;}
        if(op=="brightness"){if(!config.write("front-light-level",QString::number(qMax(1,pct))))notice="Could not save brightness.";return;}
        if(op=="profile"||(op=="toggle"&&arg=="chargeBoost")){
            auto power=powerPolicy();
            auto value=power.choice;
            if(op=="profile")value[0]=arg.at(0).toLatin1();
            else value[1]=power.boost()?'0':'1';
            if(!power.save(value))notice="Could not save power mode.";
            return;
        }
        if(op=="toggle"&&arg=="includeViews"){draft[arg]=!draft.value(arg).toBool();return;}
        if(op=="toggle"){if(!config.set(arg,!config.option(arg,arg!="boot")))notice="Could not save the setting.";return;}
        if(op=="choose"){
            previous=page;field=arg;
            if(arg=="position")choice=position;
            else if(arg=="icon")choice=tabIcons.indexOf(link.value("icon").toString("link"));
            else if(arg=="section")choice=link.value("section").toInt();
            else if(arg=="first")choice=draft.value("first").toInt();
            else if(arg=="language")choice=languages.indexOf(config.pref(arg,"en"));
            else if(arg=="zone"||arg=="refresh")choice=choices().indexOf(config.value(arg,choices().first()));
            else if(arg=="front-light-seconds")choice=delays.indexOf(lightSeconds());
            else choice=delays.indexOf(config.pref(arg,"600").toInt());
            offset=choice/12*12;go("choose");return;
        }
        if(op=="pick"){pick(i);return;}
        if(op=="mode"){draft["mode"]=arg;return;}
        if(op=="import"){
            auto raw=preference(config.root+"tabs.json");
            auto file=tabFile(QJsonDocument::fromJson(raw).object(),config.value("origin"));
            if(file.isEmpty()){notice="Check tabs.json, its links and its size (64 KiB maximum).";return;}
            for(auto key:{"first","tabs","includeViews"})draft[key]=file.value(key);
            notice="Imported for review. Save dashboard to apply.";return;
        }
        if(op=="export"){
            auto fields=draft;fields["version"]=1;
            auto file=tabFile(fields,config.value("origin"));
            auto raw=QJsonDocument(file).toJson(QJsonDocument::Compact);
            notice=!file.isEmpty()&&raw.size()<=65536&&persist(config.root+"tabs-export.json",raw)?
                "Saved tabs-export.json in the USB app folder.":"Cannot export. Check labels, links and storage.";
            return;
        }
        if(op=="prev"){offset-=12;return;}
        if(op=="next"){offset+=12;return;}
        if(op=="edit"||op=="add"){
            auto items=draft.value("tabs").toArray();
            previewMore=false;
            position=index=op=="add"?int(items.size()):i;
            link=index<items.size()?items.at(index).toObject():QJsonObject{};go("link");return;
        }
        if(op=="save-link"||op=="remove"){applyLink(op);return;}
        if(op=="return-draft"){previewMore=false;page="dashboard";return;}
        if(op=="save"||op=="preview"){
            QString type=draft.value("mode").toString();
            if(type=="custom"&&draft.value("tabs").toArray().isEmpty()){notice="Add at least one tab.";return;}
            if(type=="custom"){
                auto fields=draft;fields["version"]=1;
                auto file=tabFile(fields,config.value("origin"));
                if(file.isEmpty()){notice="Check names (24 characters), icons and links.";return;}
                draft["tabs"]=file.value("tabs");
            }
            if(op=="preview"){
                if(type=="demo"){from="return-draft";view=0;go("demo");}
                else {previewTab=draft.value("first").toInt();previewMore=false;go("preview");}
            }else{
                if(type!="custom")draft["first"]=0;
                if(config.save(draft))go("home");else notice="Could not save dashboard.";
            }
            return;
        }
        if(QStringList{"path","account","name","url","address"}.contains(op)){
            field=op;previous=page;
            if(op=="path")edit=draft.value(op).toString("/");
            else if(op=="account")edit=config.value("account","Home Assistant");
            else if(op=="address")edit=server;
            else edit=link.value(op=="url"?"path":"name").toString();
            keys={};go("edit");return;
        }
        if(op=="clear"){edit.clear();return;}
        if(op=="key"){
            auto k=keys.tap(pt,985);
            if(k=="Done")applyEdit();
            else if(k=="Backspace")edit.chop(1);
            else if(k.size()==1&&edit.size()<512)edit+=k;
            return;
        }
        if(op=="apply"){applyEdit();return;}
        if(page=="edit"||page=="choose"){page=previous;return;}
        go(op);
    }
