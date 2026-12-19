// Private-desktop end-to-end checks. Recording only a board must not open
// Windows.Graphics.Capture, read the cursor, or use the old target / background.
void verifyRecordingMenu(const App& app,const wstring& pen,const wstring& change) {
    auto menu=CreatePopupMenu();
    expect(menu!=nullptr,L"test recording menu");
    Finally release([&]{DestroyMenu(menu);});
    app.recordingMenu(menu);
    auto item=[&](UINT id) {
        wchar_t title[96]{};
        GetMenuStringW(menu,id,title,int(std::size(title)),MF_BYCOMMAND);
        return wstring(title);
    };
    expect(item(5)==L"停止并保存" && item(6)==pen && item(7)==change,L"recording menu matches the selected mode");
}
void paperWorkflow(App& app) {
    auto win=app.hwnd;
    auto& opt=app.opt;
    auto& state=app.control;
    auto& sketch=app.sketch;
    const auto options=opt;
    auto old=app.target;
    const auto paper=dir/L"paper";
    fs::create_directories(paper);
    opt={};opt.folder=paper;
    opt.loopback=opt.mic=opt.camera=opt.shortcuts=opt.toolbar=false;
    opt.studio=opt.editCursor=opt.ripple=opt.follow=opt.cursor=true;
    opt.maxSide=1280;opt.countdown=3;
    opt.backdrop.style=3;opt.backdrop.file=paper/L"intentionally-unavailable.png";
    opt.backdrop.width=768;opt.backdrop.height=432;
    auto wanted=opt.backdrop;
    std::atomic<int> pointerReads{};
    state.pointerFixture=[&](Tick){++pointerReads;return Pointer{.3f,.5f,true,true};};
    app.showTestSurface=true;
    app.target=displays().front();
    app.target.mode=Mode::Area;
    auto m=app.target.screen;
    app.target.area={m.left+40,m.top+55,m.left+680,m.top+415};
    RECT saved=app.target.area;
    app.enter(Page::Home);
    app.layout(false);
    Finally clean([&]{
        state.finish=true;
        if(app.worker.joinable())app.worker.join();
        sketch.modified=false;app.restoreHome();
        app.showTestSurface=false;app.boardSelected=app.allowScreen=false;
        state.reset();state.pointerFixture={};opt=options;app.target=old;
    });
    auto click=[&](int x,int y){
        InvalidateRect(win,nullptr,FALSE);UpdateWindow(win);
        LPARAM point=MAKELPARAM(std::lround(x*app.scale),std::lround(y*app.scale));
        SendMessageW(win,WM_MOUSEMOVE,0,point);
        SendMessageW(win,WM_LBUTTONDOWN,MK_LBUTTON,point);
        SendMessageW(win,WM_LBUTTONUP,0,point);
    };
    auto key=[&](UINT k){SendMessageW(win,WM_KEYDOWN,k,0);};
    auto wait=[&](auto check){
        Tick started=clockNow();
        while(!check()) {
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
                if(msg.message==WM_QUIT)fail(L"unexpected quit in board test");
                TranslateMessage(&msg);DispatchMessageW(&msg);
            }
            if(app.page==Page::Error)fail(app.failure);
            if(clockNow()-started>16*sec)fail(L"Board timeout: "+app.toast+L" "+state.error);
            MsgWaitForMultipleObjects(0,nullptr,FALSE,6,QS_ALLINPUT);
        }
    };
    click(380,86);
    expect(app.boardSelected && !app.inBoard() && !app.allowScreen && app.boardTarget.mode==Mode::Display,
        L"home board tab, no capture yet, white by default");
    click(235,396);
    expect(app.pop.items.size()==2 && app.pop.active==0,L"choice is separate from ordinary settings");
    app.select(1);expect(app.allowScreen,L"switching enabled only on request");
    click(270,84);
    expect(!app.boardSelected && app.target.mode==Mode::Area && EqualRect(&app.target.area,&saved),
        L"original selection when returning to area");
    click(380,86);app.hotkey(3);
    expect(!app.allowScreen && app.page==Page::Home && !app.worker.joinable(),L"never screenshot the desktop in board mode");
    click(387,465);
    expect(app.page==Page::BoardDesk && sketch.white && sketch.editing && !app.worker.joinable() &&
        !app.trayVisible && !state.frames && !state.elapsed,L"opening free writing never starts recording");
    key('W');expect(sketch.white,L"draft cannot reveal desktop");
    auto window=sketch.window();
    RECT box{};GetWindowRect(window,&box);
    expect(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOPMOST,L"board stays on top after start");
    expect(WindowFromPoint({box.left+width(box)/2,box.top+height(box)/2})==window,L"whiteboard is interactive");
    RECT toolbar{};GetWindowRect(win,&toolbar);
    expect(WindowFromPoint({toolbar.left+28,toolbar.top+18})==win,L"controls above the board");
    int x=width(box)/2,y=height(box)/2;
    sketch.tool=Nib::Pen;sketch.weight=2;sketch.setColor(0);
    auto draw=[&](int row){
        auto layer=sketch.window();
        SendMessageW(layer,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x-110,row));
        SendMessageW(layer,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x,row));
        SendMessageW(layer,WM_LBUTTONUP,0,MAKELPARAM(x+110,row));
    };
    auto measure=[&](const Image& im,bool mark){
        expect(bool(im),L"must decode board frame");
        int red=0,blue=0,unclean=0;
        for(int v=0;v<im.h;v++)for(int u=0;u<im.w;u++) {
            auto p=im.bgra.data()+4*(size_t(v)*im.w+u);
            if(p[0]<157 && p[1]<143 && p[2]>151 && abs(v-im.h/2)<25)++red;
            if(p[0]>150 && p[1]<170 && p[2]<120 && abs(v-im.h*2/3)<25)++blue;
            if((abs(u-im.w/2)>155 || (abs(v-im.h/2)>25 && abs(v-im.h*2/3)>25)) &&
                (p[0]<231 || p[1]<231 || p[2]<231))++unclean;
        }
        expect(!unclean,L"paper does not leak toolbar, desktop or wallpaper");
        if(mark)expect(red>50,L"prewritten red line survives in first encoded frame");
        else expect(red==0,L"independent board must not retain prior page's red stroke");
        return blue;
    };
    draw(y);expect(sketch.hasInk() && sketch.modified,L"freehand before recording");
    click(341,28);
    expect(!sketch.modified && app.page==Page::BoardDesk,L"save PNG stays in workspace");
    auto png=recent(paper);
    auto found=std::find_if(png.begin(),png.end(),[](const auto& f){return f.extension()==L".png";});
    expect(found!=png.end(),L"saved board PNG exists");
    auto still=readPng(*found,0);
    expect(still.w==width(box) && still.h==height(box),L"PNG matches writing surface");
    measure(still,true);
    click(240,25);expect(app.page==Page::Countdown && !app.worker.joinable(),L"prepare countdown");
    SendMessageW(window,WM_RBUTTONDOWN,0,0);
    expect(sketch.hasInk(),L"draft is locked for mouse edits during countdown");
    key(VK_ESCAPE);
    expect(app.page==Page::BoardDesk && sketch.window()==window && sketch.hasInk() && !app.worker.joinable(),
        L"cancel returns to the same draft");
    // Simulate the selected monitor becoming stale, without changing the
    // machine's actual monitors or activating any screen capture.
    app.allowScreen=true;state.board=BoardSession::WithScreen;
    click(240,25);expect(app.page==Page::Countdown,L"restart countdown");
    app.boardTarget.device+=L"-stale";
    SendMessageW(win,WM_DISPLAYCHANGE,32,0);
    expect(app.page==Page::BoardDesk && !app.allowScreen && state.board==BoardSession::WhiteOnly &&
        sketch.hasInk() && sketch.window()==window && !app.worker.joinable() && validate(app.boardTarget),
        L"display change keeps the draft, cancels capture and revokes screen permission");
    measure(sketch.snapshot(),true);
    logLine(L"Board tab and prior selection, draft, full-size PNG, cancel countdown and simulated display change passed");
    opt.countdown=0;
    for(int pass=0;pass<2;++pass) {
        if(pass) {
            expect(app.page==Page::Home && app.boardSelected && !app.allowScreen,L"board still selected");
            click(130,470);
        } else click(235,27);
        expect(app.page==Page::Recording && state.board==BoardSession::WhiteOnly && IsWindowVisible(win),
            L"whiteboard always has controls even with toolbar preference off");
        wait([&]{return state.ready && state.elapsed>=340*ms;});
        expect(sketch.white && !app.canSwitch() && !app.screenGuard,L"whiteboard isolated from screen mixing");
        expect(sketch.tool==Nib::Pen && (!pass || sketch.tone==0),L"fresh board starts with the pen");
        auto top=sketch.window();
        expect((GetWindowLongPtrW(top,GWL_EXSTYLE)&WS_EX_TOPMOST) &&
            WindowFromPoint({box.left+x,box.top+y})==top,L"started recording remains interactive");
        verifyRecordingMenu(app,L"",L"");
        key('W');key(VK_ESCAPE);app.sketchMode(false);app.sketchMode(true,false);
        expect(sketch.white && sketch.editing && sketch.folded && state.ink.white,L"no key can promote pure board to desktop");
        key('H');app.hotkey(2);expect(!state.manual,L"manual zoom isolated");
        sketch.tool=Nib::Pen;sketch.weight=2;sketch.setColor(4);draw(height(box)*2/3);
        wait([&]{return state.elapsed>=920*ms;});
        sketch.tool=Nib::Eraser;
        click(272,27);
        wait([&]{return app.page==Page::Result;});
        expect(!app.clip.hasProject && !app.clip.hasAudio && !app.sketch.window() && !app.inBoard() &&
            !pointerReads && app.clip.warning.empty(),L"no cursor, desktop project or overlay residue");
        expect(opt.backdrop==wanted && opt.studio && opt.editCursor && opt.follow && !opt.toolbar,L"ordinary recording settings survived");
        const auto movie=app.clip.file;
        auto first=readVideo(movie,0,1280);
        expect(measure(first,!pass)==0,L"first frame must not contain the later blue stroke");
        auto late=readVideo(movie,700*ms,1280);
        expect(measure(late,!pass)>45,L"new line enters video");
        note(app.clip);savePng(paper/(pass?L"blank-start.png":L"prepared-start.png"),first);
        savePng(paper/(pass?L"blank-end.png":L"prepared-end.png"),late);
        app.enter(Page::Home);
    }
    click(270,84);expect(!app.boardSelected && EqualRect(&saved,&app.target.area),L"ordinary region was not overwritten");
    logLine(L"Direct and prewritten whiteboards, first frames, subsequent ink, audio off and zero pointer reads passed");
}
