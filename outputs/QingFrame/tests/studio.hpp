// Uses only video created by encodeTone() and injected normalized clicks.
void testStudio(HINSTANCE instance) {
    Project p;
    sampleCursor(p,{},0,false);
    expect(p.cues.empty(),L"outside clicks not recorded");
    for(int i=0;i<60;i++){
        Pointer pos{.18f+i*.009f,.36f,true,i==10||i==14};
        sampleCursor(p,pos,i*50*ms,i==38);
    }
    sampleCursor(p,{.5f,.5f,true,true},5100*ms,false);
    generateShots(p,8*sec,200);
    expect(p.edits.shots.size()==2,L"group nearby clicks and manual triggers");
    expect(p.edits.shots[0].begin==180*ms && p.edits.shots[0].end==4400*ms,L"lead and hold");
    expect(viewAt(p,0).view.span==1.f && viewAt(p,370*ms).view.span<1.f,L"ease in before click");
    expect(viewAt(p,1200*ms).view.span==.5f,L"2x zoom");
    expect(viewAt(p,2400*ms).view.originX>viewAt(p,1100*ms).view.originX,L"follow motion");
    expect(viewAt(p,4500*ms).view.span==1.f,L"unzoom after hold");
    for(int i=0;i<=800;++i){
        auto f=viewAt(p,10*ms*i).view;
        expect(f.originX>=0 && f.originY>=0 && f.span>=.49f && f.originX+f.span<1.0001f && f.originY+f.span<1.0001f,
            L"all focus bounds");
    }
    // Pointer motion is independent of the inserted frame and the playback
    // direction. It must stop at a click and never bridge a pause or mask.
    Project mouse;
    auto& style=mouse.edits.cursor;
    style.separate=true;style.pulse=true;style.shape=3;style.scale=150;style.smooth=2;style.color=1;
    mouse.edits.halo=true;
    mouse.cues={{0,.1f,.4f,0},{33*ms,.55f,.4f,0},{66*ms,.28f,.4f,0},{95*ms,.38f,.4f,0},
        {132*ms,.45f,.4f,1},{182*ms,.72f,.4f,0},{210*ms,0,0,3},{255*ms,.2f,.5f,0},
        {320*ms,.2f,.5f,0},{700*ms,.22f,.51f,2}};
    auto clickFrame=viewAt(mouse,132*ms);
    expect(clickFrame.tip.inside && clickFrame.click.inside && clickFrame.tip.x==.45f &&
        clickFrame.click.x==.45f && clickFrame.pulse==0 && clickFrame.shape==3 && clickFrame.tint==1 &&
        abs(clickFrame.tipSize(720.f)-42.12f)<.02f,L"cursor style, scale and exact hotspot");
    expect(viewAt(mouse,33*ms).tip.x<.5f && viewAt(mouse,180*ms).scale<1.5f,L"jitter and click response");
    expect(!viewAt(mouse,230*ms).active() && abs(viewAt(mouse,258*ms).tip.x-.2f)<.0001f,L"discontinuity at pause");
    expect(!viewAt(mouse,700*ms).click.inside,L"manual zoom is not a click");
    mouse.edits.covers.push_back({100*ms,170*ms,.38f,.3f,.6f,.55f});
    auto hidden=viewAt(mouse,132*ms);
    expect(hidden.count==1 && !hidden.click.inside && !hidden.halo.inside && !hidden.tip.inside,L"hide covered hotspot");
    style.smooth=0;style.pulse=false;
    expect(viewAt(mouse,33*ms).tip.x==.55f && !viewAt(mouse,185*ms).click.inside,L"raw cursor motion");
    style.shape=0;mouse.edits.halo=false;
    expect(!viewAt(mouse,33*ms).active(),L"hidden pointer and no other effects");
    logLine(L"Click anchor, cursor modes, smoothing, mask precedence and pause boundaries passed");
    Options o;o.studio=true;o.review=false;o.editCursor=true;o.follow=true;o.ripple=false;o.engine=1;o.flowScale=50;o.turnGuard=false;
    o.lsFolder=(dir/L"未安装 LS").wstring();o.folder=dir/L"studio";
    fs::create_directories(o.folder);
    Director d;
    expect(d.evaluate(o,{.8f,.6f,true,true},sec,true).span==1.f,L"no baked zoom in studio mode");
    saveOptions(o);
    auto saved=loadOptions();
    expect(saved.separateCursor()&&!saved.follow && !saved.turnGuard && saved.engine==1 && saved.flowScale==50 && saved.lsFolder==o.lsFolder,
        L"studio and engine preferences");
    Clip raw;
    auto path=newName(o.folder,false);
    fs::copy_file(dir/L"tone-device.mp4",path);
    auto rgb=readVideo(path,0,400,&raw);
    expect(raw.hasAudio && abs(raw.fps-30)<.1 && rgb,L"input metadata");
    auto length=fs::file_size(raw.file);
    p.cues.pop_back();
    generateShots(p,raw.duration,200);
    p.edits.covers.push_back({300*ms,1600*ms,.1f,.1f,.64f,.70f});
    p.edits.halo=true;
    saveProject(raw,p);
    Project reload;
    expect(loadProject(raw,reload) && reload.edits.shots.size()==1 && reload.edits.covers.size()==1 &&
        reload.edits.halo && reload.cues.size()==p.cues.size(),L"sidecar round trip");
    expect(!reload.edits.cursor.separate,L"old project does not draw a second arrow");
    p.edits.cursor.separate=true;p.edits.cursor.pulse=true;
    saveProject(raw,p,true);
    expect(loadProject(raw,reload) && reload.edits.cursor.separate && reload.edits.cursor.pulse &&
        reload.edits.cursor.scale==125 && reload.edits.cursor.smooth==1,L"round trip independent pointer track");
    bool rejected=false;
    try {saveProject(raw,p);} catch(...){rejected=true;}
    expect(rejected,L"no silent file overwrite");
    // A bad extension must be rejected without indexing an unknown style.
    auto broken=p;
    broken.edits.cursor.color=99;
    rejected=false;try {saveProject(raw,broken,true);}catch(...){rejected=true;}
    expect(rejected && loadProject(raw,reload) && reload.edits.cursor.color==0,L"invalid cursor setting kept the previous project");
    auto other=raw;other.file=newName(o.folder,false);
    {std::ofstream stream(other.file,std::ios::binary);stream<<"bad input";}
    fs::copy_file(focusPath(raw.file),focusPath(other.file));
    rejected=false;
    try {loadProject(other,reload);}catch(...){rejected=true;}
    expect(rejected,L"reject sidecar for another source");
    fs::remove(focusPath(other.file));fs::remove(other.file);
    // Renaming both files keeps the project usable on an unrelated path.
    auto moved=o.folder/L"带空格的副本"/L"演示 素材.mp4";
    fs::create_directories(moved.parent_path());
    if(fs::exists(moved)||fs::exists(focusPath(moved)))moved=newName(moved.parent_path(),false);
    fs::copy_file(focusPath(raw.file),focusPath(moved));
    auto bad=o.folder/L"invalid-provider";
    fs::create_directories(bad);
    for(auto file:{L"Lossless.dll",L"LosslessScaling.exe"}) {
        if(!fs::exists(bad/file)){std::ofstream dummy(bad/file);dummy<<"test-data-only";}
    }
    auto wrong=findLocalEngine(bad.wstring());
    expect(!wrong.compatible,L"invalid data never accepted as installed shaders");
    o.follow=false;
    auto pass=[&](bool flow){
        Export job;job.project=std::make_unique<Project>(reload);job.interpolate=flow;
        std::thread task([&]{smoothVideo(raw,o,job);});task.join();
        if(!job.error.empty())fail(job.error);
        auto& result=job.result;
        note(result);
        expect(result.edited && result.hasAudio && abs(result.duration-raw.duration)<80*ms,L"preserve sound and duration");
        expect(result.frames==(flow?180:90),L"studio frame count");
        if(flow)expect(job.activeEngine==3 && !result.warning.empty() && !job.fallback.empty(),L"missing engine auto fallback");
        else expect(job.activeEngine==0 && !job.inserted,L"editor without motion engine");
        auto im=readVideo(result.file,sec,900);
        auto* c=im.bgra.data()+(size_t(im.h/2)*im.w+im.w/3)*4;
        expect(c[0]<32 && c[1]<27 && c[2]<20,L"opaque region after timeline projection");
        expect(fs::file_size(raw.file)==length && result.file!=raw.file,L"preserve unzoomed source");
        logLine(L"  zoom and mask, engine "+to_wstring(job.activeEngine.load())+L", frames "+to_wstring(result.frames));
    };
    pass(false);pass(true);
    Export section;section.begin=400*ms;section.end=1900*ms;
    const auto destination=o.folder/L"剪辑输出";
    std::thread cut([&]{trimVideo(raw,section,destination);});cut.join();
    expect(section.result.file.parent_path()==destination,L"trim respects selected output folder");
    if(!section.error.empty())fail(section.error);
    Project cutData;
    expect(section.result.hasProject && loadProject(section.result,cutData),L"preserve project on trim");
    expect(cutData.edits.cursor.separate && cutData.edits.cursor.pulse,L"cursor settings survive trim");
    expect(cutData.edits.covers.size()==1 && cutData.edits.covers[0].begin==0 &&
        abs(cutData.edits.covers[0].end-1200*ms)<ms && cutData.edits.shots[0].begin==0,L"trimmed mask and shot times");
    logLine(L"Project trimmed with the source");
    App app(instance);app.createWindow();
    app.opt=o;app.opt.engine=0;app.opt.turnGuard=true;app.opt.autoSmooth=false;
    app.opt.shortcuts=false;
    auto pump=[&](auto ok,int timeout=20000){
        Tick until=clockNow()+timeout*ms;
        while(clockNow()<until){
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                TranslateMessage(&msg);DispatchMessageW(&msg);
            }
            if(app.page==Page::Error)fail(app.failure);
            if(ok())return;
            MsgWaitForMultipleObjects(0,nullptr,FALSE,5,QS_ALLINPUT);
        }
        fail(L"Studio operation timed out on page "+to_wstring(int(app.page))+
             (app.job?L", export progress "+to_wstring(app.job->progress.load()):L", no export job")+
             L", status "+app.toast+L", error "+app.failure);
    };
    // Draw to a memory DC even when the test window is hidden.
    auto draw=[&]{
        HDC dc=CreateCompatibleDC(nullptr);
        BITMAPINFO info{};auto& h=info.bmiHeader;
        h.biSize=sizeof h;h.biWidth=LONG(app.frame.w);h.biHeight=-LONG(app.frame.h);
        h.biPlanes=1;h.biBitCount=32;
        void* ptr{};
        auto bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&ptr,nullptr,0);
        auto old=SelectObject(dc,bmp);
        app.paint(dc,int(app.frame.w),int(app.frame.h),96);
        SelectObject(dc,old);DeleteObject(bmp);DeleteDC(dc);
    };
    auto click=[&](float x,float y){
        draw();app.press({x,y});app.release({x,y});
        if(app.page==Page::Error)fail(app.failure);
    };
    bool missing=false;
    try {app.file(focusPath(moved));} catch(const Error& e) {missing=e.reason.find(moved.filename().wstring())!=wstring::npos;}
    expect(missing,L"missing project video reports the required name");
    fs::copy_file(raw.file,moved);
    app.file(focusPath(moved));
    expect(app.page==Page::Studio && app.clip.file==moved && app.desk.backed &&
        app.desk.data.edits.covers.size()==1,L"open renamed companion and MP4 in another folder");
    app.back();app.back();
    app.file(raw.file);
    expect(app.clip.hasProject,L"recognize companion when reopening an MP4");
    app.smooth();
    expect(app.page==Page::Studio && app.desk.data.edits.covers.size()==1,L"smooth keeps masks");
    app.back();
    click(116,506);
    expect(app.page==Page::Studio && app.frame.w==studioSize.w && app.desk.selected==0,L"editor from result");
    pump([&]{return !app.decoding;});
    click(781,397);expect(app.desk.cursorPanel,L"cursor panel from editor");
    auto& styleInApp=app.desk.data.edits.cursor;
    click(814,161);app.select(4);
    expect(styleInApp.shape==4,L"dot cursor");
    click(840,207);app.select(5);
    expect(styleInApp.scale==200,L"larger cursor");
    click(834,247);app.select(2);
    expect(styleInApp.smooth==2,L"cursor damping");
    click(863,291);expect(styleInApp.color==3,L"accent swatch");
    click(852,381);expect(!styleInApp.pulse,L"disable click pulse");
    click(511,29);expect(styleInApp.pulse,L"undo cursor edit");
    click(555,30);expect(!styleInApp.pulse,L"redo cursor edit");
    click(854,381);expect(styleInApp.pulse,L"restore click pulse");
    app.studioKey('C');expect(!app.desk.cursorPanel,L"return to zoom settings");
    click(240,168);
    expect(!app.desk.data.edits.shots.front().follow && app.desk.dirty,L"pick preview focus");
    click(508,30);expect(app.desk.data.edits.shots.front().follow,L"undo");
    click(555,30);expect(!app.desk.data.edits.shots.front().follow,L"redo");
    click(820,95);expect(app.pop.items.size()==4,L"no regeneration without explicit choice");
    app.select(1);expect(app.desk.data.edits.shots.front().follow,L"regenerate from clicks");
    click(820,95);app.select(3);
    expect(app.desk.data.edits.shots.empty() && app.desk.events.size()==3,L"clear just zooms");
    app.undoEdit();expect(app.desk.data.edits.shots.front().follow,L"undo clearing zooms");
    click(544,408);
    draw();app.press({58,120});app.move({182,195});app.release({182,195});
    expect(app.desk.data.edits.covers.size()==2 && app.desk.area,L"drag new cover");
    click(856,166);expect(app.desk.data.edits.covers.size()==1,L"delete cover");
    click(370,491);
    draw();app.press({149,487});app.move({191,487});app.release({191,487});
    expect(app.desk.data.edits.shots.front().begin>260*ms,L"drag trim edge");
    click(812,578);expect(app.page==Page::Engine,L"optional engine controls");
    click(380,308);expect(!app.opt.turnGuard,L"turn guard toggle");
    click(154,510);expect(app.page==Page::Studio,L"engine back to timeline");
    click(657,33);expect(!app.desk.dirty,L"save project");
    app.seek(0);app.play();
    pump([&]{return app.previewTime>120*ms;});
    app.stopPlay();
    click(746,31);expect(app.pop.items.size()==3,L"studio more commands");
    app.select(0);
    expect(fs::file_size(raw.file)==length,L"export still preserves video");
    // Labels and button widths vary with the locale. Click the real control.
    draw();
    auto exportHit=[&](const wchar_t* name){
        for(const auto& hit:app.hits)if(hit.hint==name)return hit.bounds;
        fail(L"Missing studio export button");
    };
    const Box sourceRate=exportHit(tr(L"按原帧率导出"));
    const Box interpolated=exportHit(tr(L"补帧并导出"));
    expect(sourceRate.right()<interpolated.x,L"separate original and interpolated export buttons");
    click(sourceRate.cx(),sourceRate.cy());
    expect(app.page==Page::Exporting && app.job && !app.job->interpolate,L"original rate export started");
    pump([&]{return app.page==Page::Result;},90000);
    expect(app.clip.edited && abs(app.clip.fps-30)<.1 && app.clip.hasAudio && app.clip.original==raw.file,L"edit UI export");
    note(app.clip);
    app.back();
    app.file(raw.file);app.setupStudio(true);
    expect(app.page==Page::Studio && app.desk.data.edits.shots.front().begin>260*ms,L"reload saved timeline");
    expect(app.desk.data.edits.cursor.shape==4 && app.desk.data.edits.cursor.scale==200 &&
        app.desk.data.edits.cursor.smooth==2 && app.desk.data.edits.cursor.color==3,L"cursor UI edits persisted");
    app.back();app.back();app.file(raw.file);app.opt.autoSmooth=true;app.setupStudio(true);
    expect(app.page==Page::Exporting && app.job->project && app.job->interpolate,L"one-pass automatic edit");
    pump([&]{return app.page==Page::Result;},90000);
    expect(app.clip.edited && abs(app.clip.fps-60)<.1 && app.clip.interpolation==1 && app.clip.hasAudio,L"studio and auto interpolation");
    note(app.clip);
    app.back();app.file(raw.file);app.setupStudio();
    click(746,31);expect(app.pop.items.size()==3,L"studio GIF in more");app.select(1);expect(app.page==Page::Gif,L"studio GIF page");
    app.begin=500*ms;app.end=1500*ms;app.gifSettings.maxSide=480;
    click(194,514);
    pump([&]{return app.page==Page::Result;},90000);
    auto gif=app.clip;note(gif);
    expect(gif.gif && gif.size.w==480 && gif.size.h==270 && gif.frames==15 && !gif.hasAudio,L"GIF from studio");
    app.file(raw.file);app.edit();app.begin=0;app.end=sec;
    click(335,510);expect(app.page==Page::Gif,L"trim GIF page");
    click(398,430);
    expect(!app.gifSettings.loop,L"GIF one shot");
    app.gifSettings.maxSide=720;app.gifSettings.fps=10;
    click(199,506);
    expect(app.job && app.job->project && !app.job->project->edits.covers.empty(),L"trim GIF includes saved masks");
    pump([&]{return app.page==Page::Result;},90000);
    note(app.clip);
    expect(app.clip.gif && app.clip.frames==10 && app.clip.size.w==720,L"GIF from trim");
    app.back();app.file(dir/L"tone-device.mp4");app.setupStudio();
    expect(app.desk.data.edits.shots.empty(),L"an imported clip starts without invented click data");
    click(202,190);
    expect(app.desk.data.edits.shots.size()==1 && app.desk.data.edits.shots.front().x<.45f,L"direct manual focus");
    app.undoEdit();
    expect(app.desk.data.edits.shots.empty(),L"one undo removes focus and the new shot");
    app.undoEdit(true);
    expect(app.desk.data.edits.shots.size()==1,L"redo restores focus and shot");
    app.undoEdit();
    auto& intervals=app.desk.data.edits.shots;
    draw();app.press({550,486});app.move({350,486});draw();app.release({350,486});
    expect(intervals.size()==1 && abs(intervals[0].begin-app.clip.duration*250/779)<ms &&
        abs(intervals[0].end-app.clip.duration*450/779)<ms,L"drag a precise range right to left");
    draw();app.press({160,486});app.move({400,486});app.release({400,486});
    expect(intervals.size()==2 && intervals[0].end==intervals[1].begin,L"drag clamps at an existing lens");
    draw();app.press({700,486});app.move({829,486});app.onKey(VK_ESCAPE);app.release({829,486});
    expect(intervals.size()==2 && app.page==Page::Studio && app.desk.drag==Drag::None,L"cancel range drag");
    app.undoEdit();app.undoEdit();
    expect(intervals.empty(),L"one undo per dragged lens");
    app.seek(620*ms);app.studioKey('Z');
    expect(intervals.size()==1 && intervals.front().begin==620*ms,L"manual shot begins at the playhead");
    app.desk.dirty=false;
    app.back();app.back();
    app.file(dir/L"tone-device.mp4");app.edit();app.begin=0;app.end=sec;
    click(335,510);
    click(199,506);
    expect(app.job && !app.job->project,L"plain GIF needs no editor");
    pump([&]{return app.page==Page::Result;},90000);
    expect(app.clip.gif && app.clip.frames==10 && app.clip.size.w==720,L"plain GIF output");
    logLine(L"Cursor generation, timeline, preview, PNG, GIF, fallback and both exports passed");
    DestroyWindow(app.hwnd);
}
