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
    click(330,29);
    expect(app.page==Page::Settings,L"settings opened");
    click(309,130);
    expect(app.pop.items.size()==4,L"fps menu");
    SendMessageW(app.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
    expect(app.pop.items.empty(),L"menu closed");
    click(30,30);expect(app.page==Page::Home,L"back button");
    click(180,355);
    if (app.page==Page::Settings) app.back();
    click(399,429);
    pump([&]{return app.page==Page::Result;},15000);
    expect(app.clip.png && app.preview,L"PNG button");
    colors(app.preview);note(app.clip);
    click(218,460);
    expect(app.page==Page::Home,L"home button");
    expect(app.target.window==fixture && app.target.pid==GetCurrentProcessId(),L"unchanged source");
    app.opt.countdown=3;
    click(180,431);
    expect(app.page==Page::Countdown,L"countdown visible");
    SendMessageW(app.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
    expect(app.page==Page::Home && !app.worker.joinable(),L"countdown canceled");
    app.opt.countdown=0;app.opt.toolbar=true;
    click(165,427);
    pump([&]{return app.control.ready.load() && app.page==Page::Recording;},15000);
    logLine(L"Surface exclusion = "+to_wstring(app.screenGuard));
    wait(1600);
    click(225,26);expect(app.control.pause,L"pause button");
    wait(550);
    click(225,26);expect(!app.control.pause,L"resume button");
    wait(1800);
    click(286,27);
    pump([&]{return app.page==Page::Exporting;},20000);
    auto original=app.control.result;
    note(original);
    expect(original.frames>=70 && original.duration>=3*sec && original.duration<42*sec/10,L"1080p pace");
    auto before=clockNow();
    click(330,464);
    expect(app.job && app.job->paused,L"paused post-processing");
    wait(160);
    auto position=app.job->rendered.load();
    wait(240);
    expect(app.job->rendered==position,L"progress stopped");
    click(330,464);
    expect(!app.job->paused,L"resumed post-processing");
    pump([&]{return app.page==Page::Result;},160000);
    note(app.clip);
    logLine(L"1080p interpolation with 400ms pause took "+to_wstring((clockNow()-before)/ms)+L" ms");
    expect(app.clip.fps>59.9 && app.clip.file!=original.file && fs::exists(original.file) && !app.clip.hasAudio,L"automatic conversion");
    expect(app.clip.original==original.file,L"source playback link");
    click(327,29);
    expect(app.page==Page::Library,L"library button");
    auto found=std::find(app.history.begin(),app.history.end(),original.file);
    expect(found!=app.history.end(),L"library shows original");
    click(203,130+66*int(found-app.history.begin()));
    expect(app.page==Page::Result && app.clip.file==original.file,L"opened capture");
    click(220,406);expect(app.page==Page::Trim,L"trim button");
    click(199,363);
    expect(app.begin==100*ms,L"trim nudge");
    app.end=1600*ms;
    click(185,466);
    pump([&]{return app.page==Page::Result;},60000);
    note(app.clip);
    expect(abs(app.clip.duration-1500*ms)<100*ms && !app.clip.hasAudio,L"save silent trim");
    click(344,405);expect(app.page==Page::Convert,L"manual interpolation entry");
    click(189,460);expect(app.page==Page::Exporting,L"manual export started");
    click(331,464);
    expect(app.job && app.job->paused,L"pause before cancel");
    click(185,462);
    pump([&]{return app.page==Page::Convert;},30000);
    expect(fs::exists(original.file),L"cancel left original intact");
    for(auto& p:fs::directory_iterator(app.opt.folder))
        expect(p.path().wstring().find(L".partial.")==wstring::npos,L"cancel removed its temporary file");
    DestroyWindow(app.hwnd);
}

