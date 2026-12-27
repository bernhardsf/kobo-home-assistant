    // Completely local. No HA entities, services, session or network access.
    int view=0,room=0,temperature=21,previewTab=0,scene=-1;
    bool previewMore=false;
    int lights[8]={70,50,0,0,0,0,75,0};
    const QStringList sections{"Rooms","Lighting","Scenes","Climate","Energy"};
    const QStringList rooms{"Living room","Kitchen","Bedroom","Bathroom"};
    const QStringList lamps{"Sofa","Bookshelf","Island","Dining table","Bedside","Wardrobe","Mirror","Shower"};
    const QStringList scenes{"Morning","Evening","Reading","Movie"};
    int menuPage=0;
    void draftHeader(int y,bool editing){
        const auto nav=Navigation::from(draft);
        const int x=161;
        pen->save();pen->translate(x,y);
        nav.paint(*pen,font(),editing?nav.first:previewTab,previewMore,menuPage,editing);
        pen->setPen(QPen(ink,2));pen->setBrush(Qt::NoBrush);
        pen->drawRect(0,0,750,88);
        for(int i=1;i<nav.visible();++i)pen->drawLine(i*nav.span(),0,i*nav.span(),88);
        if(nav.more())pen->drawLine(660,0,660,88);
        pen->restore();
        if(previewMore){
            hit({0,0,1072,1448},"preview-more");
            for(int k=0;k<4;++k){
                int i=nav.tabAt(nav.visible()+menuPage*4+k,editing?-1:previewTab);
                if(i<nav.count())hit(nav.row(k).translated(x,y),(editing?"edit:":"preview-tab:")+QString::number(i));
            }
            if(menuPage>0)hit(nav.pager(0,menuPage).translated(x,y),"menu-prev");
            if(menuPage+1<nav.pages())hit(nav.pager(2,menuPage).translated(x,y),"menu-next");
        }
        for(int i=0;i<nav.visible();++i)
            hit({x+i*nav.span(),y,nav.span(),88},(editing?"edit:":"preview-tab:")+QString::number(nav.tabAt(i,editing?-1:previewTab)));
        if(nav.more())hit({x+660,y,90,88},"preview-more");
    }
    void example(){
        if(page=="preview"){
            heading("Header preview","return-draft");
            auto nav=Navigation::from(draft);
            draftHeader(275,false);
            if(!previewMore){
                text({60,581,950,126},nav.labels.value(previewTab,"Home Assistant"),51,true,Qt::AlignCenter);
                QString route=draft.value("path").toString();
                if(draft.value("mode")=="custom")route=draft.value("tabs").toArray().at(previewTab).toObject().value("path").toString();
                note(750,config.value("origin")+route,200);
            }
            note(1160,"Header preview only. Home Assistant supplies the view.");
            return;
        }
        heading("Demo apartment",from);
        for(int i=0;i<5;++i)button({55+i*194,266,187,91},sections[i],"view:"+QString::number(i),i==view);
        int count=0;for(auto n:lights)if(n)++count;
        if(view==0){
            text({60,414,950,86},QString::number(count)+" of 8 lights on",43,true);
            for(int i=0;i<4;++i){
                int x=60+i%2*485,y=532+i/2*303;
                auto r=QRect(x,y,462,278);
                hit(r,"room:"+QString::number(i));
                int on=(lights[2*i]>0)+(lights[2*i+1]>0);
                pen->setPen(QPen(ink,3));pen->setBrush(on?QColor("#e2efeb"):paper);drawControlFrame(*pen,r);
                icon({x+31,y+35,54,54},"light");
                text({x+31,y+108,400,69},rooms[i],44,true);
                text({x+31,y+180,400,57},QString::number(on)+" lights on",32);
            }
        }else if(view==1){
            for(int i=0;i<4;++i)button({57+i*243,425,230,93},rooms[i],"room:"+QString::number(i),room==i);
            for(int i=0;i<2;++i){
                int n=2*room+i,y=610+i*290;
                text({60,y,615,88},lamps[n]+"   "+QString::number(lights[n])+"%",39,true);
                button({812,y,200,88},lights[n]?"On":"Off","lamp:"+QString::number(n),lights[n]>0);
                slider(y+115,lights[n],"dim:"+QString::number(n));
            }
        }else if(view==2){
            note(433,"Choose a mood for all eight demo lights.");
            for(int i=0;i<4;++i)full(588+i*144,scenes[i],"scene:"+QString::number(i),scene==i,"light");
        }else if(view==3){
            text({60,505,950,100},"Apartment temperature",43,true,Qt::AlignCenter);
            text({60,669,950,180},QString::number(temperature)+" °C",126,true,Qt::AlignCenter);
            pair(950,"Cooler","cool","Warmer","heat","minus","plus");
        }else{
            int bars[]={10,7,14,9,17,12,8};
            text({60,457,950,100},"Last 7 days  ·  77 kWh",41,true);
            for(int i=0;i<7;i++){
                int x=85+133*i;
                pen->fillRect(x,1023-bars[i]*23,93,bars[i]*23,ink);
                text({x-8,953-bars[i]*23,109,62},QString::number(bars[i]),31,true,Qt::AlignCenter);
                text({x-8,1033,109,67},QStringList{"Mon","Tue","Wed","Thu","Fri","Sat","Sun"}[i],30,false,Qt::AlignCenter);
            }
        }
        line(1247);text({56,1260,960,108},"Offline demo  ·  Simulated devices",34,true,Qt::AlignCenter,muted);
    }
    bool exampleAction(QString a,int i,int pct){
        if(a=="view")view=i;
        else if(a=="room"){room=i;view=1;}
        else if(a=="dim"||a=="lamp"){scene=-1;lights[i]=a=="dim"?pct:(lights[i]?0:75);}
        else if(a=="cool")temperature=qMax(15,temperature-1);
        else if(a=="heat")temperature=qMin(30,temperature+1);
        else if(a=="scene"){
            const int values[][8]={{64,30,90,75,50,20,80,60},{35,50,25,60,20,0,0,0},{88,74,0,0,65,0,0,0},{8,12,0,0,0,0,0,0}};
            scene=i;for(int j=0;j<8;j++)lights[j]=values[i][j];
        }else if(a=="menu-prev")--menuPage;
        else if(a=="menu-next")++menuPage;
        else if(a=="preview-more"){
            previewMore=!previewMore;
            menuPage=page=="preview"?0:Navigation::from(draft).pageFor(draft.value("first").toInt());
        }
        else if(a=="preview-tab"){previewMore=false;previewTab=i;}
        else return false;
        return true;
    }
