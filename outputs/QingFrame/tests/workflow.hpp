// Run only against an owned fixture. This test never selects a real display or sound device.
void testWorkflow(HINSTANCE instance,HWND fixture) {
    using namespace qf;
    App app(instance);
    app.createWindow();
    app.opt=Options{};
    app.opt.folder=dir/L"workflow";
    app.opt.loopback=false; app.opt.mic=false;app.opt.camera=false;
    app.opt.shortcuts=false;
    app.opt.cursor=false;app.opt.ripple=false;
    app.opt.countdown=0;app.opt.toolbar=false;
    app.opt.autoSmooth=true;
    app.target={}; app.target.mode=Mode::Window;app.target.window=fixture; app.target.pid=GetCurrentProcessId();
    expect(validate(app.target),L"fixture visibility");
    expect(app.target.pid==GetCurrentProcessId(),L"owned target");
    auto pump=[&](auto check,int timeout) {
        auto start=clockNow();
        while(clockNow()-start<timeout*ms) {
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                if(msg.message==WM_QUIT) fail(L"early quit");
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if(app.page==Page::Error)fail(app.failure);
            if(check()) return;
            MsgWaitForMultipleObjects(0,nullptr,FALSE,6,QS_ALLINPUT);
        }
        fail(L"workflow timeout "+to_wstring(int(app.page)));
    };
    auto wait=[&](int interval){
        auto until=clockNow()+interval*ms;
        pump([&]{return clockNow()>=until;},interval+3000);
    };
    auto place=app.placement;
    SetWindowPos(app.hwnd,HWND_BOTTOM,place.left,place.top,width(place),height(place),SWP_SHOWWINDOW|SWP_NOACTIVATE);
    wait(150);
    auto click=[&](int x,int y) {
        InvalidateRect(app.hwnd,nullptr,FALSE);
        UpdateWindow(app.hwnd);
        LPARAM at=MAKELPARAM(int(x*app.scale),int(y*app.scale));
        SendMessageW(app.hwnd,WM_MOUSEMOVE,0,at);
        SendMessageW(app.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,at);
        SendMessageW(app.hwnd,WM_LBUTTONUP,0,at);
    };
    RECT client{};GetClientRect(app.hwnd,&client);
    logLine(L"Native window client "+dimsText(sizeOf(client))+L" DPI "+to_wstring(GetDpiForWindow(app.hwnd)));
    expect(abs(width(client)-app.scale*W)<=1 && abs(height(client)-app.scale*H)<=1,L"layout DPI");
    click(99,222);
    expect(app.pop.items.size()==4 && app.pop.active==2,L"home shows direct mode");
    app.select(0);
    expect(app.opt.reviewFirst() && app.opt.separateCursor(),L"home enables post-record decisions");
    click(99,222);app.select(2);
    expect(!app.opt.studio && !app.opt.follow,L"home restores no-track recording");
    click(330,29);
    expect(app.page==Page::Settings,L"settings opened");
    click(309,217);
    expect(app.pop.items.size()==4,L"fps menu");
    SendMessageW(app.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
    expect(app.pop.items.empty(),L"menu closed");
    click(30,30);expect(app.page==Page::Home,L"back button");
    click(130,392);
    if (app.page==Page::Settings) app.back();
    click(399,467);
    pump([&]{return app.page==Page::Result;},15000);
    expect(app.clip.png && app.preview,L"PNG button");
    colors(app.preview);note(app.clip);
    click(218,500);
    expect(app.page==Page::Home,L"home button");
    expect(app.target.window==fixture && app.target.pid==GetCurrentProcessId(),L"unchanged source");
    app.opt.countdown=3;
    click(180,468);
    expect(app.page==Page::Countdown,L"countdown visible");
    SendMessageW(app.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
    expect(app.page==Page::Home && !app.worker.joinable(),L"countdown canceled");
    app.opt.countdown=0;app.opt.toolbar=true;
    click(165,467);
    pump([&]{return app.control.ready.load() && app.page==Page::Recording;},15000);
    logLine(L"Surface exclusion = "+to_wstring(app.screenGuard));
    wait(1600);
    click(int(app.frame.w)-106,26);expect(app.control.pause,L"pause button");
    wait(550);
    click(int(app.frame.w)-106,26);expect(!app.control.pause,L"resume button");
    wait(1800);
    click(int(app.frame.w)-64,27);
    pump([&]{return app.page==Page::Exporting;},20000);
    auto original=app.control.result;
    note(original);
    expect(original.file.parent_path().parent_path()==app.opt.folder/L"窗口录制"/safeSubject(app.target.title),L"capture labeled by window title");
    expect(original.frames>=70 && original.duration>=3*sec && original.duration<42*sec/10,L"1080p pace");
    auto before=clockNow();
    click(330,507);
    expect(app.job && app.job->paused,L"paused post-processing");
    wait(160);
    auto position=app.job->rendered.load();
    wait(240);
    expect(app.job->rendered==position,L"progress stopped");
    click(330,507);
    expect(!app.job->paused,L"resumed post-processing");
    pump([&]{return app.page==Page::Result;},160000);
    note(app.clip);
    logLine(L"1080p interpolation with 400ms pause took "+to_wstring((clockNow()-before)/ms)+L" ms");
    expect(app.clip.fps>59.9 && app.clip.file!=original.file && fs::exists(original.file) && !app.clip.hasAudio,L"automatic conversion");
    expect(app.clip.original==original.file,L"source playback link");
    expect(app.clip.file.parent_path()==original.file.parent_path() && app.clip.file.stem().wstring().starts_with(original.file.stem().wstring()),L"auto conversion next to original");
    click(327,29);
    expect(app.page==Page::Library,L"library button");
    auto found=std::find(app.history.begin(),app.history.end(),original.file);
    expect(found!=app.history.end(),L"library shows original");
    click(203,176+66*int(found-app.history.begin()));
    expect(app.page==Page::Result && app.clip.file==original.file,L"opened capture");
    click(220,442);expect(app.page==Page::Trim,L"trim button");
    click(199,403);
    expect(app.begin==100*ms,L"trim nudge");
    app.end=1600*ms;
    click(185,506);
    pump([&]{return app.page==Page::Result;},60000);
    note(app.clip);
    expect(app.clip.file.parent_path()==original.file.parent_path(),L"trim grouped with original");
    expect(abs(app.clip.duration-1500*ms)<100*ms && !app.clip.hasAudio,L"save silent trim");
    click(344,441);expect(app.page==Page::Convert,L"manual interpolation entry");
    click(189,507);expect(app.page==Page::Exporting,L"manual export started");
    click(331,508);
    expect(app.job && app.job->paused,L"pause before cancel");
    click(185,507);
    pump([&]{return app.page==Page::Convert;},30000);
    expect(fs::exists(original.file),L"cancel left original intact");
    for(auto& p:fs::recursive_directory_iterator(app.opt.folder))
        expect(p.path().wstring().find(L".partial.")==wstring::npos,L"cancel removed its temporary file");
    app.enter(Page::Home);
    app.opt.folder=dir/L"capture-project";
    app.opt.autoSmooth=false;app.opt.studio=true;app.opt.review=false;app.opt.zoomPercent=175;app.opt.backdrop.style=2;
    app.opt.editCursor=true;app.opt.cursor=true;app.opt.ripple=true;
    app.opt.toolbar=true;
    int emitted=0;
    app.control.pointerFixture=[&emitted](Tick t){
        bool clicked=(t>=350*ms && emitted==0)||(t>=1060*ms && emitted==1);
        if(clicked)++emitted;
        return Pointer{t<800*ms?.20f:.72f,.38f,true,clicked};
    };
    app.request(false);
    pump([&]{return app.control.ready.load();},20000);
    wait(760);app.hotkey(1);wait(250);app.hotkey(1);wait(820);app.stop();
    pump([&]{return app.page==Page::Studio;},30000);
    expect(app.clip.hasProject && app.desk.data.edits.shots.size()==1 && emitted==2,L"real studio capture and project");
    expect(app.desk.data.edits.cursor.separate && app.desk.data.edits.cursor.pulse,L"recorded independent cursor");
    auto& s=app.desk.data.edits.shots.front();
    expect(s.percent==175 && abs(s.x-.20f)<.002 && abs(s.y-.38f)<.002 && app.desk.data.edits.backdrop.style==2,L"clean focus with editable frame");
    note(app.clip);
    logLine(L"Real window, synthetic in-bounds clicks, saved cursor samples "+to_wstring(app.desk.data.cues.size()));
    app.back();app.back();
    emitted=0;app.opt.review=true;app.opt.autoSmooth=true;
    app.opt.backdrop.style=0;app.opt.ripple=false;app.opt.cursor=false;
    app.request(false);
    pump([&]{return app.control.ready.load();},20000);
    wait(1510);app.stop();
    pump([&]{return app.page==Page::Studio;},30000);
    expect(app.desk.reviewPanel && app.desk.events.size()==2 && app.desk.data.edits.shots.empty(),
        L"only markers, no automatic zoom in review mode");
    expect(app.desk.data.edits.cursor.hidden && !app.desk.data.edits.cursor.pulse,L"initial hidden pointer, no click effect");
    auto side=[&](int x,int y){click(x+int(app.frame.w-studioSize.w),y);};
    side(850,264);side(852,302);
    expect(app.desk.data.edits.cursor.shown() && app.desk.data.edits.cursor.pulse,L"independent cursor and pulse switches");
    side(868,166);side(680,209);
    expect(!app.desk.reviewPanel && app.desk.data.edits.shots.size()==1 && app.desk.data.edits.shots[0].x>.70f,
        L"pick exactly the second recorded click from the UI");
    side(730,123);expect(app.desk.data.edits.zoomMuted,L"one click to disable zoom without erasing it");
    app.saveEdits();
    Project fromRecording;
    expect(loadProject(app.clip,fromRecording) && fromRecording.edits.zoomMuted &&
        fromRecording.edits.shots.size()==1 && fromRecording.edits.shots.front().begin>650*ms &&
        fromRecording.edits.shots.front().x>.70f && fromRecording.edits.cursor.shown() && fromRecording.edits.cursor.pulse,
        L"saved only the second click, no back-fill to first click");
    logLine(L"Review, two recorded clicks, manual choice of second position, toggles, mute and reload passed");
    app.back();app.back();
    auto art=app.opt.folder/L"test-art.png";
    Image pixels{24,32,vector<BYTE>(24*32*4,255)};
    savePng(art,pixels);
    click(246,395);expect(app.page==Page::Effects,L"post-record setup");
    click(282,136);expect(app.page==Page::TipImage && app.pointerGlobal,L"set default picture before recording");
    app.openPointer(art);app.draftPointer.hotX=.125f;app.draftPointer.scale=175;
    side(809,610+int(app.frame.h-studioSize.h));
    expect(app.page==Page::Effects && preferredPointer().art,L"save default picture");
    app.back();emitted=0;
    app.opt.backdrop.style=3;app.opt.backdrop.file=art;app.opt.cursor=true;
    app.request(false);pump([&]{return app.control.ready.load();},20000);
    fs::remove(art);wait(670);app.stop();pump([&]{return app.page==Page::Result;},30000);
    expect(!app.clip.warning.empty() && app.clip.hasProject && loadProject(app.clip,fromRecording) &&
        !fromRecording.edits.backdrop.style && !fromRecording.cues.empty() && fromRecording.edits.cursor.art &&
        fromRecording.edits.cursor.shown() && fromRecording.edits.cursor.scale==175 &&
        fromRecording.edits.cursor.hotX==.125f,L"default pointer and cues survive missing wallpaper source");
    saveDefaultPointer({});
    app.setupStudio();
    expect(app.desk.reviewPanel && app.desk.events.size()==1,L"reopen pending review");
    logLine(L"Pre-recording pointer preference, loss of background during capture and delayed review passed");
    app.control.pointerFixture={};
    DestroyWindow(app.hwnd);
}
