    Gallery gallery;
    int artPage=0,checkNext=-1;
    QTimer artTimer;
    QSet<int> checked,failed;
    QMap<int,QImage> thumbs;
    int artStart()const{return artPage*Gallery::pageSize;}
    QRect tile(int slot)const{return {60+slot%3*322,476+slot/3*333,308,317};}
    void loadPage(int n){
        artPage=n;
        thumbs.clear();
        artTimer.start(10);
    }
    void openGallery(){
        gallery.scan(config.root);
        checked.clear();failed.clear();checkNext=-1;
        go("gallery");
        if(gallery.error.isEmpty())loadPage(qMax(0,gallery.selected)/Gallery::pageSize);
    }
    // Decode one image per event loop turn. Only the current page retains
    // thumbnails. Never decode in paintEvent or in the sleep/wake path.
    void artStep(){
        if(page!="gallery"||!gallery.error.isEmpty())return;
        const auto count=int(gallery.items.size());
        if(checkNext>=0){
            while(checkNext<count&&(!gallery.wanted(checkNext)||checked.contains(checkNext)))++checkNext;
            if(checkNext==count){
                checkNext=-1;
                notice=gallery.apply(config.root);
                if(notice.isEmpty()){go("sleep");notice="Sleep screen saved.";}
                update();return;
            }
            int i=checkNext++;
            if(gallery.thumbnail(i).isNull()){
                checkNext=-1;failed.insert(i);loadPage(i/Gallery::pageSize);
                notice="Cannot open "+gallery.items[i].name+". Check the file over USB.";
            }else{
                checked.insert(i);artTimer.start(10);
            }
            if(checkNext<0)update();
            return;
        }
        for(int i=artStart();i<count&&i<artStart()+Gallery::pageSize;++i){
            if(thumbs.contains(i)||failed.contains(i))continue;
            auto image=gallery.thumbnail(i);
            if(image.isNull())failed.insert(i);
            else{thumbs.insert(i,image);checked.insert(i);}
            update(QTransform::fromScale(width()/1072.,height()/1448.).mapRect(tile(i-artStart())));
            artTimer.start(10);
            return;
        }
    }
    bool artAction(const QString &op,int i){
        if(op=="gallery"){openGallery();return true;}
        if(page!="gallery")return false;
        if(checkNext>=0)return true;
        if(op=="art-mode"){
            gallery.mode=Gallery::Mode(i);
            if(gallery.mode==Gallery::Single&&gallery.selected>=0)loadPage(gallery.selected/Gallery::pageSize);
        }else if(op=="art-pick"){
            gallery.selected=i;gallery.mode=Gallery::Single;
        }else if(op=="art-page")loadPage(i);
        else if(op=="art-save"){checkNext=0;artTimer.start(10);}
        else return false;
        return true;
    }
    void artwork(){
        if(page=="art-help"){
            heading("Add images","gallery");
            note(285,"1. Connect the Kobo by USB and tap Connect.");
            note(425,"2. On your Mac, run Add sleep images.command or copy PNG or JPEG files into this folder.",144);
            text({60,585,952,85},".adds/kobrowser/v2/sleep-images/",37,true);
            note(712,"3. Eject the reader. Open Sleep screen again, choose Random or tap one image, then Save.",160);
            line(918);
            note(964,"Portrait works best at 1072 × 1448. Use images up to 12 megapixels and 16 MB each.",144);
            note(1120,"Kobo uses its book cover settings. Keep a book in progress and full-screen covers enabled.",145);
            full(1290,"Back to gallery","gallery");return;
        }
        heading("Sleep screen","sleep");
        const int count=gallery.items.size();
        if(!gallery.error.isEmpty()||!count){
            icon({472,362,128,128},"moon");
            text({60,515,952,85},gallery.error.isEmpty()?"No images yet":"Check your files",46,true,Qt::AlignCenter);
            note(630,gallery.error.isEmpty()?"Add PNG or JPEG images over USB. The Kobo sleep screen stays in use until you save a choice.":gallery.error,160);
            full(935,"Add images via USB","art-help",true,"upload");
            full(1080,"Refresh","gallery");return;
        }
        const QStringList labels{"Kobo default","Random","One image"};
        for(int i=0;i<3;++i)button({60+321*i,274,310,96},labels[i],"art-mode:"+QString::number(i),gallery.mode==i);
        QString summary=gallery.summary();
        if(gallery.mode==Gallery::Single&&gallery.selected<0)summary="Tap an image";
        if(gallery.mode==Gallery::Random)summary="Kobo will choose at sleep";
        if(gallery.mode==Gallery::Mixed)summary="Choose a mode to include new pictures";
        text({60,379,952,83},QString("%1 %2   ·   %3").arg(count).arg(count==1?"image":"images",summary),33,true);
        for(int i=artStart();i<count&&i<artStart()+Gallery::pageSize;++i){
            const auto r=tile(i-artStart());
            bool chosen=gallery.mode==Gallery::Single&&gallery.selected==i;
            if(!failed.contains(i))hit(r,"art-pick:"+QString::number(i));
            pen->fillRect(r,chosen?ink:paper);
            pen->setBrush(Qt::NoBrush);pen->setPen(QPen(chosen?ink:rule,2));pen->drawRect(r.adjusted(1,1,-1,-1));
            auto im=thumbs.value(i);
            if(!im.isNull())pen->drawImage(QPoint(r.x()+(r.width()-im.width())/2,r.y()+9+(250-im.height())/2),im);
            else text(r,failed.contains(i)?"Cannot open":"…",30,false,Qt::AlignCenter,chosen?paper:muted);
            if(chosen)icon({r.right()-54,r.y()+14,40,40},"check",true);
            text({r.x()+7,r.y()+260,294,52},gallery.items[i].title(),30,chosen,Qt::AlignCenter,chosen?paper:ink);
        }
        int pages=(count+Gallery::pageSize-1)/Gallery::pageSize;
        button({60,1157,290,88},"Previous",artPage?"art-page:"+QString::number(artPage-1):QString());
        text({350,1157,372,88},QString("%1 / %2").arg(artPage+1).arg(pages),35,true,Qt::AlignCenter);
        button({722,1157,290,88},"Next",artPage+1<pages?"art-page:"+QString::number(artPage+1):QString());
        bool valid=gallery.mode!=Gallery::Mixed&&(gallery.mode!=Gallery::Single||gallery.selected>=0);
        button({60,1280,465,112},"Add via USB","art-help",false,"upload");
        button({547,1280,465,112},checkNext>=0?"Checking…":"Save",valid?"art-save":"",true,"check");
    }
