// Deliberately use generated local artwork and the owned-window test film.
void pointerTests(HINSTANCE instance) {
    auto folder=dir/L"cursor"/to_wstring(clockNow());
    fs::create_directories(folder);
    auto png=folder/L"蓝色 指针.png";
    constexpr int width=64,height=32;
    Image arrow{width,height,vector<BYTE>(width*height*4)};
    savePng(folder/L"empty.png",arrow);
    bool empty=false;try {importPointer(folder/L"empty.png");}catch(...){empty=true;}
    expect(empty,L"reject a transparent mouse image");
    for(int y=0;y<height;++y)for(int x=0;x<width;++x) {
        auto* pixel=arrow.bgra.data()+(y*width+x)*4;
        if(x<4 || y<4 || x>=60 || y>=28)continue;
        pixel[0]=230;pixel[1]=68;pixel[2]=31;pixel[3]=x<21?128:255;
    }
    savePng(png,arrow);
    auto style=importPointer(png);
    expect(style.art && style.art->w==64 && style.art->h==32 && style.shape==5 &&
        abs(style.hotX-4.5f/64)<.00001f && abs(style.hotY-4.5f/32)<.00001f,L"estimated arrow hotspot");
    auto cursor=folder/L"point.cur";
    {
        std::ofstream file(cursor,std::ios::binary);
        auto bytes=[&](auto data){file.write((const char*)&data,sizeof data);};
        bytes(WORD(0));bytes(WORD(2));bytes(WORD(1));bytes(BYTE(width));bytes(BYTE(height));
        bytes(WORD(0));bytes(WORD(5));bytes(WORD(8));
        DWORD size=width*height*4+width*height/8;
        bytes(DWORD(size+40));bytes(DWORD(22));
        BITMAPINFOHEADER head{};head.biWidth=width;head.biHeight=2*height;head.biBitCount=32;
        head.biSize=sizeof head;head.biPlanes=1;head.biSizeImage=size;
        bytes(head);
        auto& premul=style.art->bgra;
        file.write((const char*)premul.data(),premul.size());
        vector<char> mask(width*height/8);
        file.write(mask.data(),mask.size());
    }
    auto classic=importPointer(cursor);
    expect(classic.art && abs(classic.hotX-5.5f/width)<.02f && abs(classic.hotY-8.5f/height)<.02f,L"read CUR hotspot");
    Project data;
    for(int i=0;i<200;i++)
        sampleCursor(data,{i<100?.2f:.8f,.5f,true,true},i*100*ms,false);
    chooseShots(data,20*sec,150,true);
    expect(data.edits.shots.empty(),L"no zoom on ordinary clicks in review mode");
    chooseShots(data,20*sec,150);
    expect(data.edits.shots.size()==2 && data.edits.shots.front().end<2*sec &&
           data.edits.shots.back().begin>9*sec,L"dense clicks do not sustain or retrigger zoom");
    data.cues[32].action=2;data.cues[147].action=2;
    chooseShots(data,20*sec,150,true);
    expect(data.edits.shots.size()==2 && shotAt(data,3200*ms)==0 && shotAt(data,14700*ms)==1,L"deliberate shortcut marks retained");
    Director director;
    Options live;live.studio=false;live.follow=true;
    for(int i=0;i<=40;i++)director.evaluate(live,{.5f,.5f,true,true},100*ms*i,false);
    expect(director.scale==1 && director.lastZoom==0,L"repeated live clicks do not hold the zoom");
    auto& e=data.edits;e.shots={{0,2*sec,.5f,.5f,200,false}};
    data.cues={{0,.5f,.5f,0},{375*ms,.5f,.5f,1},{sec,.5f,.5f,1},{2270*ms,.64f,.46f,1}};
    style.hotX=style.hotY=.5f;style.scale=200;style.pulse=true;
    e.cursor=style;
    e.zoomMuted=true;e.cursor.hidden=true;
    auto pulse=viewAt(data,sec+100*ms);
    expect(!pulse.tip.inside && pulse.click.inside && pulse.view.span==1.f,L"click ripple with hidden cursor and zoom off");
    e.cursor.pulse=false;e.cursor.hidden=false;
    expect(viewAt(data,sec+30*ms).tip.inside && !viewAt(data,sec+30*ms).click.inside,L"cursor with no click ripple");
    e.zoomMuted=false;
    auto fx=viewAt(data,sec);
    expect(fx.art==style.art && fx.view.span==.5f,L"restore lens without losing artwork");
    Image white{960,540,vector<BYTE>(960*540*4,255)};
    CaptureGraph graph({960,540});
    auto render=[&](const FocusFrame& look) {graph.upload(white);graph.apply(look);return graph.pixels();};
    auto pixel=[](const Image& frame,int x,int y){return &frame.bgra[4*(y*frame.w+x)];};
    auto shot=render(fx);
    auto p=pixel(shot,480,270);
    expect(p[0]>208 && p[1]<90 && p[2]<55,L"opaque part of icon aligned to the click");
    // The hotspot is projected through the lens, while the cursor's
    // apparent size stays constant, independent of lens magnification.
    p=pixel(shot,466,270);
    savePng(folder/L"draw.png",shot);
    auto prem=pixel(*style.art,10,16);
    logLine(L"  blended BGR "+to_wstring(p[0])+L","+to_wstring(p[1])+L","+to_wstring(p[2])+
       L" input "+to_wstring(prem[0])+L","+to_wstring(prem[1])+L","+to_wstring(prem[2])+L","+to_wstring(prem[3]));
    expect(p[0]>224 && p[1]>135 && p[1]<180 && p[2]>125 && p[2]<161,L"premultiplied alpha over video");
    expect(pixel(shot,480,300)[1]==255 && pixel(shot,460,270)[1]>218,L"aspect ratio and transparent padding");
    e.covers.push_back({0,2*sec,.4f,.4f,.6f,.6f});
    auto blocked=render(viewAt(data,sec));
    expect(pixel(blocked,480,270)[0]<30 && pixel(blocked,480,270)[1]<30,L"privacy mask covers imported artwork");
    e.covers.clear();
    e.backdrop.style=1;e.backdrop.video=60;e.backdrop.x=25;e.backdrop.y=75;
    auto resized=render(viewAt(data,sec));
    expect(pixel(resized,384,324)[0]>200 && pixel(resized,384,324)[1]<85,L"custom icon tracks offset video");
    logLine(L"Review, deliberate marks, sparse and live zoom, pulse-only, PNG alpha, CUR hotspot and GPU overlay verified");
    auto own=folder/L"test.mp4";fs::copy_file(dir/L"tone-device.mp4",own);
    Clip clip;readVideo(own,0,360,&clip);
    e.zoomMuted=true;e.cursor.hidden=true;e.cursor.pulse=true;
    saveProject(clip,data);
    Project loaded;
    expect(loadProject(clip,loaded) && loaded.edits.zoomMuted && loaded.edits.cursor.hidden &&
       loaded.edits.cursor.art && loaded.edits.cursor.art->bgra==style.art->bgra && loaded.edits.cursor.hotX==.5f &&
       loaded.edits.backdrop.video==60 && !viewAt(loaded,sec).tip.inside && viewAt(loaded,sec).click.inside,
       L"layout, zoom mute, hidden state, click state and artwork round trip");
    auto invalid=loaded;invalid.edits.cursor.hotY=2;
    bool rejected=false;try{saveProject(clip,invalid,true);}catch(...){rejected=true;}
    expect(rejected && loadProject(clip,loaded) && loaded.edits.cursor.hotY==.5f,L"invalid anchor keeps saved project");
    e.backdrop={};e.shots.clear();e.zoomMuted=false;e.cursor.hidden=false;
    saveProject(clip,data,true);
    Options options;options.studio=true;options.editCursor=true;options.review=true;options.autoSmooth=true;
    options.folder=folder;options.shortcuts=false;
    saveOptions(options);
    expect(loadOptions().reviewFirst() && loadOptions().separateCursor(),L"review mode persists");
    App app(instance);app.createWindow();app.opt=options;
    app.file(own);app.setupStudio(true);
    expect(app.page==Page::Studio && app.desk.reviewPanel && app.desk.events.size()==3 &&
        app.desk.data.edits.shots.empty(),L"review before automatic processing");
    auto& items=app.desk.data.cues;
    items.insert(items.begin()+3,{sec,.71f,.22f,2});
    app.indexEvents();app.jumpEvent(2);
    expect(app.nearestEvent(sec)==2,L"a coincident shortcut remains selectable");
    items.erase(items.begin()+3);app.indexEvents();
    app.jumpEvent(1);app.addEventShot();
    expect(app.desk.data.edits.shots.size()==1 && app.desk.data.edits.shots.front().x==app.desk.data.cues[2].x &&
        app.previewTime==sec && !app.desk.reviewPanel,L"select one recorded click");
    app.switchZoom();
    expect(app.desk.data.edits.zoomMuted && app.desk.data.edits.shots.size()==1,L"mute preserves timing");
    app.undoEdit();expect(!app.desk.data.edits.zoomMuted,L"undo mute");
    app.openPointer(png);expect(app.page==Page::TipImage,L"open pointer calibration");
    app.pointerBounds={30,40,400,200};app.placeAnchor({130,140});
    app.onKey(VK_RIGHT);
    expect(abs(app.draftPointer.hotX-.25f-1.f/64)<.0001f,L"fine tune hotspot");
    app.back();expect(app.desk.data.edits.cursor.hotX==.5f,L"cancel image changes");
    app.openPointer(png);app.pointerBounds={30,40,400,200};app.placeAnchor({230,140});
    app.commitPointer();
    app.switchPointer();expect(!app.desk.data.edits.cursor.shown(),L"hide imported pointer");
    app.switchPointer();expect(app.desk.data.edits.cursor.shape==5 && app.desk.data.edits.cursor.shown(),L"restore imported pointer");
    app.saveEdits();
    expect(!preferredPointer().art,L"project-only artwork does not change defaults");
    app.openPointer(png);app.rememberPointer=true;app.draftPointer.scale=175;
    app.draftPointer.hotX=.375f;app.commitPointer();
    fs::remove(png);
    auto remembered=preferredPointer();
    expect(remembered.art && remembered.art->bgra==style.art->bgra && remembered.hotX==.375f &&
        remembered.scale==175,L"explicit local default, original removed");
    app.undoEdit();app.desk.dirty=false;
    app.enter(Page::Effects);app.openPointer();expect(app.pointerGlobal &&
        app.draftPointer.scale==175 && app.draftPointer.art,L"open default for future recordings");
    app.draftPointer.scale=100;app.back();
    expect(app.page==Page::Effects && preferredPointer().scale==175,L"cancel default edit");
    app.openPointer();app.clearPointerDefault();
    expect(app.page==Page::Effects && !preferredPointer().art,L"restore built-in default");
    expect(loadProject(clip,loaded) && loaded.edits.cursor.art && loaded.edits.cursor.hotY==.5f,L"source art no longer needed");
    app.desk.dirty=false;
    DestroyWindow(app.hwnd);
    loaded.edits.cursor.pulse=false;
    auto still=folder/L"pointer.png";renderStill(clip,loaded,sec,still);
    auto output=readPng(still,0);
    expect(output && pixel(output,output.w/2,output.h/2)[0]>190,L"still with saved cursor");
    for(int mode=0;mode<3;mode++) {
        Export job;job.project=std::make_unique<Project>(loaded);job.interpolate=mode==1;
        if(mode==2){job.gif=GifOptions{10,480,true};job.begin=sec;job.end=1800*ms;}
        std::thread run([&]{smoothVideo(clip,options,job);});run.join();
        if(!job.error.empty())fail(job.error);
        note(job.result);
        auto preview=mode==2?readPng(job.result.file,0):readVideo(job.result.file,sec,960);
        auto color=pixel(preview,preview.w/2,preview.h/2);
        expect(color[0]>155 && color[2]<108,L"pointer in MP4, interpolated MP4 and GIF");
    }
    logLine(L"Pointer asset, mute, undo, event selection, calibration, source removal, 30/60 fps, still and GIF passed");
}
