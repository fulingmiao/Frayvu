// Own native-window tests on a private desktop, with generated media only.
void displayChecks(HINSTANCE instance) {
    App app(instance);
    app.createWindow();
    auto win=app.hwnd;
    const auto original=app.opt;
    auto flush=[&]{
        auto started=clockNow();
        do {
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {TranslateMessage(&msg);DispatchMessageW(&msg);}
            if(!app.decoding)return;
            MsgWaitForMultipleObjects(0,nullptr,FALSE,8,QS_ALLINPUT);
        }while(clockNow()-started<8*sec);
    };
    Finally close([&]{
        logLine(L"Closing test window");
        app.stopPreview=true;flush();logLine(L"Flushed messages");
        app.savePending=false;
        if(IsWindow(win)){
            if(app.desk.dirty)app.desk.dirty=false;
            PostMessageW(win,WM_CLOSE,0,0);
            MSG msg{};
            while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
        }
        logLine(L"Window destroyed");
        try{saveOptions(original);}catch(...){}
        logLine(L"Preferences restored");
    });
    app.opt=Options{};app.opt.folder=dir;
    app.opt.appearance=1;app.syncAppearance();
    constexpr UINT flags=SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_NOZORDER;
    auto r=app.placement;
    SetWindowPos(win,nullptr,r.left,r.top,width(r),height(r),flags);
    auto paint=[&]{
        InvalidateRect(win,nullptr,FALSE);UpdateWindow(win);
        expect(!app.hits.empty(),L"native window was painted");
        for(auto& h:app.hits){
            auto b=h.bounds;
            if(b.w<=0||b.h<=0||b.x<-.1f||b.y<-.1f||b.right()>app.frame.w+.1f||b.bottom()>app.frame.h+.1f)
                fail(L"Off-screen control "+h.hint+L" on page "+to_wstring(int(app.page)));
        }
    };
    auto point=[&](float x,float y){return MAKELPARAM(std::lround(x*app.scale),std::lround(y*app.scale));};
    auto click=[&](float x,float y) {
        paint();auto p=point(x,y);
        SendMessageW(win,WM_MOUSEMOVE,0,p);
        SendMessageW(win,WM_LBUTTONDOWN,MK_LBUTTON,p);
        SendMessageW(win,WM_LBUTTONUP,0,p);
        if(app.page==Page::Error)fail(app.failure);
    };
    auto key=[&](int k){SendMessageW(win,WM_KEYDOWN,k,0);};
    keyChecks(app);
    // A conflict at launch must not cover the primary button or make the
    // folder beneath the notice clickable. Let the user rebind in one step.
    {
        app.keys.fill(true);app.keys[RecordStop]=app.keys[RecordStart]=false;
        auto warning=app.shortcutConflict();
        expect(warning==L"开始和停止快捷键已占用",L"one message for the shared key");
        app.tell(warning);paint();
        auto hit=app.hit({225,465});
        expect(hit>=0 && app.hits[hit].hint.starts_with(L"开始录制"),L"record button still accessible");
        click(230,523);
        expect(app.page==Page::Keys,L"conflict shortcut goes straight to bindings");
        click(376,201);expect(app.requestKey==RecordStop,L"stop field hit");
        key(VK_ESCAPE);click(376,153);expect(app.requestKey==RecordStart,L"start field hit");
        key(VK_ESCAPE);key(VK_ESCAPE);key(VK_ESCAPE);
        expect(app.page==Page::Home,L"return from conflict shortcut");
        app.keys.fill(false);app.settingsTab=0;
    }
    paperWorkflow(app);
    // Exercise actual Win32 hit testing and tool switching on the isolated
    // test desktop. No recording or audio session is started here.
    {
        app.target=displays().front();
        auto m=app.target.screen;app.target.mode=Mode::Area;
        app.target.area={m.left+40,m.top+40,m.left+640,m.top+400};
        app.showTestSurface=true;app.control.ready=true;
        app.enter(Page::Recording);
        app.screenGuard=SetWindowDisplayAffinity(win,WDA_EXCLUDEFROMCAPTURE)!=FALSE;
        app.layout(true);
        Finally teardown([&]{
            app.sketch.reset();app.showTestSurface=false;app.control.reset();
            if(app.screenGuard)SetWindowDisplayAffinity(win,WDA_NONE);
            app.screenGuard=false;app.enter(Page::Home);app.layout(false);
        });
        // The ordinary strip has no drawing controls or whiteboard switch.
        paint();
        expect(app.frame.w==286 && app.frame.h==54 && !app.sketch.window() && !app.inBoard(),L"compact normal recording");
        for(auto& h:app.hits)expect(h.hint.find(L"白板")==wstring::npos && h.hint.find(L"画笔")==wstring::npos,L"ordinary strip does not expose board");
        auto stopIcon=[&]{
            paint();
            for(auto& item:app.hits)if(item.hint==L"停止并保存") {
                auto r=item.bounds;
                expect(r.w==36 && r.h==36 && r.cy()==27,L"stop uses a square hit area");
                return r;
            }
            fail(L"Missing stop button");
        };
        for(int sound=0;sound<4;++sound) {
            app.opt.loopback=(sound&1)!=0;app.opt.mic=(sound&2)!=0;app.sizeBar();
            auto stopBounds=stopIcon();
            expect(app.frame.w==(app.opt.mic?322:app.opt.loopback?286:260) && stopBounds.cx()==app.frame.w-64,
                L"recording controls fit all four audio choices");
            expect(app.hit({stopBounds.x-2,27})==-1 && app.hit({stopBounds.right()+2,27})==-1,L"gaps either side prevent accidental stop");
            click(app.frame.w-106,27);expect(app.control.pause && !app.control.finish,L"pause distinct from stop");
            click(app.frame.w-106,27);expect(!app.control.pause && !app.control.finish,L"resume distinct from stop");
            if(app.opt.mic) {
                click(app.frame.w-142,27);expect(app.control.micMuted && !app.control.finish,L"mute distinct from stop");
                click(app.frame.w-142,27);expect(!app.control.micMuted,L"unmute");
            }
        }
        app.opt.loopback=true;app.opt.mic=false;app.sizeBar();
        logLine(L"Icon-only stop, separate pause/mute and spacing passed for all four audio choices");
        verifyRecordingMenu(app,L"屏幕画笔",L"");
        key('W');app.sketchMode(true,true);
        expect(!app.sketch.window(),L"W cannot promote ordinary recording to board");
        app.sketchMode(true,false);key('W');paint();
        expect(app.sketch.editing && !app.sketch.white && app.frame.h==paletteSize.h,L"on-demand screen-only pen");
        key(VK_ESCAPE);paint();expect(app.frame.w==286 && !app.sketch.editing,L"restore compact strip");
        app.sketch.reset();app.control.ink.reset();
        app.control.board=BoardSession::WithScreen;app.boardTarget=app.target;
        app.sketch.begin(app,true);app.layout(true);
        expect(stopIcon().cx()==272,L"board has the same stop icon");
        verifyRecordingMenu(app,L"",L"切到屏幕");
        click(400,26);flush();
        expect(!app.sketch.white,L"switch from whiteboard to screen");
        if(!app.sketch.editing)fail(L"Native canvas: "+app.toast);
        verifyRecordingMenu(app,L"退出画笔，恢复鼠标",L"返回白板");
        auto layer=app.sketch.window();
        DWORD flag{};
        bool excluded=GetWindowDisplayAffinity(layer,&flag) && flag==WDA_EXCLUDEFROMCAPTURE;
        RECT bounds{};GetWindowRect(layer,&bounds);
        logLine(L"Overlay affinity "+to_wstring(flag)+L" / toolbar "+to_wstring(app.screenGuard)+L", area "+dimsText(sizeOf(bounds)));
        expect(IsWindowVisible(layer) && excluded && EqualRect(&bounds,&app.target.area),L"overlay covers the selection and is excluded");
        expect(SendMessageW(layer,WM_NCHITTEST,0,0)==HTCLIENT && app.frame.h==paletteSize.h,L"pen mode intercepts input");
        POINT empty{bounds.left+494,bounds.bottom-8};
        expect(WindowFromPoint(empty)==layer,L"empty canvas actually receives hits");
        auto drag=[&](int y){
            SendMessageW(layer,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(80,y));
            SendMessageW(layer,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(240,y));
            SendMessageW(layer,WM_LBUTTONUP,0,MAKELPARAM(420,y));
            expect(!GetCapture(),L"release mouse capture");
        };
        click(81,84);expect(app.sketch.tool==Nib::Marker,L"marker button");
        click(182,127);expect(app.sketch.color()==4,L"blue highlighter");
        click(469,128);expect(app.sketch.weight==2,L"large nib");
        drag(160);
        auto& feed=app.control.ink;
        auto sample=[&](int y){return feed.pixels.at(600*y+210);};
        expect(feed.drawing && feed.visible && !feed.white && sample(160) && !sample(112),L"published marker");
        auto marker=sample(160);
        click(447,25);expect(app.sketch.white && feed.white && sample(160)==0xffffffff,L"board toggle");
        click(494,24);paint();
        expect(app.sketch.folded && app.frame.h==barSize.h && feed.drawing && feed.white && IsWindowVisible(layer),
            L"fold tools without uncovering desktop");
        key('H');paint();expect(app.frame.h==paletteSize.h && !app.sketch.folded,L"expand tools");
        key('P');drag(230);
        expect(sample(230)==(0xff000000u|swatches[0]),L"red pen on white");
        click(468,78);expect(!app.sketch.hasInk(),L"clear current sheet");
        click(355,80);expect(app.sketch.hasInk(),L"restore clear");
        click(413,80);expect(!app.sketch.hasInk(),L"redo clear");
        SendMessageW(layer,WM_RBUTTONDOWN,0,0);expect(app.sketch.hasInk(),L"right-click undo");
        key('W');expect(!app.sketch.white && sample(160)==marker && !sample(230),L"screen drawing recovered");
        key('W');expect(app.sketch.white && sample(230)!=0xffffffff,L"board recovered");
        key(VK_ESCAPE);paint();
        expect(feed.white && feed.drawing && app.sketch.folded,L"Esc must not expose the desktop from white");
        key('H');click(400,26);
        SendMessageW(layer,WM_KEYDOWN,VK_ESCAPE,0);flush();
        expect(!feed.drawing && !feed.white && sample(160)==marker && !app.sketch.editing && app.frame.h==barSize.h,L"Esc returns to screen");
        expect((GetWindowLongPtrW(layer,GWL_EXSTYLE)&WS_EX_TRANSPARENT) &&
            SendMessageW(layer,WM_NCHITTEST,0,0)==HTTRANSPARENT,L"click-through after Esc");
        expect(WindowFromPoint(empty)!=layer,L"mouse actually passes through after exit");
        click(361,26);key(VK_DELETE);click(361,26);
        expect(!feed.visible && !IsWindowVisible(layer) && feed.pixels.empty(),L"clear + exit frees raster");
        click(446,25);expect(app.sketch.white && app.sketch.hasInk(),L"reopen saved board from compact strip");
        click(225,26);expect(app.control.pause,L"pause during drawing");
        key('E');
        SendMessageW(layer,WM_SETCURSOR,WPARAM(layer),MAKELPARAM(HTCLIENT,WM_MOUSEMOVE));
        expect(GetCursor()!=nullptr && GetCursor()!=LoadCursorW(nullptr,IDC_CROSS),L"eraser diameter cursor");
        drag(230);expect(sample(230)==0xffffffff,L"paused eraser");
        click(225,26);expect(!app.control.pause,L"resume on board");
        key(VK_ESCAPE);paint();
        app.boardTarget.device+=L"-removed";
        SendMessageW(win,WM_DISPLAYCHANGE,32,0);
        expect(app.control.finish && !app.boardWarning.empty() && feed.visible && feed.white,
            L"lost monitor stops capture without unmasking the last board frame");
        key('W');expect(feed.white,L"cannot switch during shutdown");
        app.sketch.reset();app.control.reset();app.control.ready=true;
        app.boardWarning.clear();
        expect(!IsWindow(layer),L"end destroys annotation window");
        logLine(L"Private desktop area, palette, shortcuts, pause, undo, pass-through and cleanup passed");
        app.control.board=BoardSession::Off;
        testInkLoad(app);
    }

    auto bounds=[&](){RECT box{};GetWindowRect(win,&box);return box;};
    auto clientBox=[&](){
        RECT area{};GetClientRect(win,&area);
        MapWindowPoints(win,nullptr,reinterpret_cast<POINT*>(&area),2);
        return area;
    };
    auto checkSize=[&]{
        RECT area{};GetClientRect(win,&area);
        expect(abs(width(area)-app.frame.w*app.scale)<1.1f && abs(height(area)-app.frame.h*app.scale)<1.1f,
            L"client and logical frame agree");
    };
    MONITORINFO mi{};mi.cbSize=sizeof mi;
    expect(GetMonitorInfoW(MonitorFromWindow(win,MONITOR_DEFAULTTONEAREST),&mi)!=0,L"work area");
    auto work=mi.rcWork;
    auto fits=[&]{
        auto box=clientBox();
        if(box.left<work.left || box.top<work.top || box.right>work.right || box.bottom>work.bottom)
            fail(L"Window outside work area, window "+dimsText(sizeOf(box))+L" work area "+dimsText(sizeOf(work)));
    };
    for(UINT density:{96,120,144,168,192,240,288,96}){
        RECT suggested{work.right-50,work.bottom-40,work.right+420,work.bottom+500};
        SendMessageW(win,WM_DPICHANGED,MAKELONG(density,density),LPARAM(&suggested));
        fits();checkSize();paint();
        expect(app.hit({130,467})>=0,L"record target on scaled window");
        auto feedbackIndex=app.hit({389,524});
        expect(feedbackIndex>=0 && app.hits[feedbackIndex].hint.find(L"GitHub")!=wstring::npos,L"feedback target at each DPI");
    }
    const auto feedbackUrl=L"https://github.com/fulingmiao/WinkNya/issues/new?template=feedback.yml&build=WinkNya%201.11.0&title=%5BWinkNya%5D%20";
    click(389,524);
    expect(app.page==Page::Home && winknya::feedback::lastDraft==feedbackUrl,L"recorder feedback draft, public constants only");
    winknya::feedback::lastDraft.clear();
    click(333,30);expect(app.page==Page::Settings && !app.settingsTab,L"recording tab");
    click(246,30);expect(app.pop.items.size()==i18n::count+1,L"all locales and Windows default");
    app.select(3);paint();
    expect(app.opt.language==3 && !wcscmp(tr(L"设置"),L"Settings"),L"immediate language change");
    SendMessageW(win,WM_TIMER,4,0);expect(loadOptions().language==3,L"saved language");
    click(246,30);key(VK_UP);key(VK_RETURN);
    expect(app.opt.language==2 && !wcscmp(tr(L"设置"),L"設定"),L"keyboard locale selection");
    click(246,30);app.select(0);
    expect(i18n::current()==i18n::system(),L"restore Windows language");
    click(246,30);app.select(1);
    click(301,330);expect(app.page==Page::Encoding,L"codec panel");
    click(223,118);click(356,248);
    expect(app.opt.recordCodec==1 && app.opt.exportCodec==2,L"independent record and export codecs");
    click(335,393);expect(app.pop.items.size()==14,L"automatic and custom bitrate menu");
    app.select(5);
    SendMessageW(win,WM_TIMER,4,0);
    auto formats=loadOptions();
    expect(formats.recordCodec==1 && formats.exportCodec==2 && formats.bitrateMbps==12,L"codec preferences persist");
    click(91,118);click(91,248);click(335,393);app.select(0);
    key(VK_ESCAPE);expect(app.page==Page::Settings && !app.settingsTab,L"return from codec panel");
    click(333,30);
    expect(app.pop.items.size()==3,L"appearance choices");
    key(VK_DOWN);key(VK_RETURN);
    expect(app.canvas.dark && app.opt.appearance==2,L"keyboard dark theme");
    SendMessageW(win,WM_SETTINGCHANGE,0,0);expect(app.canvas.dark,L"explicit theme survives notification");
    SendMessageW(win,WM_TIMER,4,0);expect(loadOptions().appearance==2,L"theme saved");
    click(333,30);paint();auto item=app.hits[0].bounds;click(item.cx(),item.cy());
    expect(app.opt.appearance==0,L"system theme");
    click(333,30);app.select(1);expect(!app.canvas.dark,L"light theme");
    click(365,88);expect(app.settingsTab==2,L"general tab");
    click(377,492);
    expect(app.page==Page::Settings && winknya::feedback::lastDraft==feedbackUrl,L"general settings feedback draft");
    logLine(L"Recorder feedback at 8 DPI transitions, home and settings, draft only, passed");
    click(270,217);expect(app.page==Page::Storage && app.opt.storage==0,L"storage settings");
    click(220,195);SendMessageW(win,WM_TIMER,4,0);
    expect(loadOptions().storage==1,L"private filenames survive restart");
    click(345,192);expect(app.opt.storage==2,L"flat storage");
    click(78,188);expect(app.opt.storage==0,L"content grouping");
    auto topic=[&](UINT_PTR action){
        auto timer=SetTimer(win,action,60,[](HWND owner,UINT,UINT_PTR event,DWORD){
            HWND dialog=GetLastActivePopup(owner);
            if(dialog==owner || !GetDlgItem(dialog,202))return;
            KillTimer(owner,event);
            if(event==703)SendMessageW(dialog,WM_COMMAND,203,0);
            else SetDlgItemTextW(dialog,202,event==701?L"录制/第 1 课":L"不保存");
            SendMessageW(dialog,WM_COMMAND,event==702?IDCANCEL:IDOK,0);
        });
        expect(timer!=0,L"timer for private desktop dialog");
        click(294,316);
        KillTimer(win,action);
    };
    topic(701);expect(app.opt.topic==L"录制 第 1 课",L"fixed topic through native text input");
    topic(702);expect(app.opt.topic==L"录制 第 1 课",L"cancel topic editing");
    topic(703);expect(app.opt.topic.empty(),L"restore automatic topic");
    click(313,512);expect(app.page==Page::Settings && app.settingsTab==2,L"return from storage settings");
    click(330,275);expect(app.page==Page::Keys,L"shortcut page");
    key(VK_ESCAPE);expect(app.page==Page::Settings && app.settingsTab==2,L"return to general");
    key(VK_ESCAPE);expect(app.page==Page::Home,L"return home");
    app.layout(false);
    auto home=bounds();
    logLine(L"8 DPI transitions, theme keyboard / mouse, persistence and clamping passed");
    app.file(dir/L"tone-device.mp4");
    app.setupStudio();flush();
    expect(app.page==Page::Studio,L"opened fixture");
    for(double fps : {15.,23.976,24.,25.,29.97,30.,48.,50.,59.94,60.,72.,75.,90.,96.,100.,113.,120.,144.,165.,180.,200.,240.}){
        Tick t=0;
        for(int i=1;i<=3600;++i)t=stepTime(t,fps,1);
        expect(t==std::llround(3600.*sec/fps),L"no drift after 3600 forward frame steps");
        for(int i=1;i<=3600;++i)t=stepTime(t,fps,-1);
        expect(t==0,L"no drift after 3600 reverse frame steps");
    }
    expect(preciseTime(17*ms)==L"00:00.017" && preciseTime(3600*sec+23*ms)==L"01:00:00.023",L"millisecond clock");
    key(VK_HOME);key(VK_RIGHT);key(VK_RIGHT);key(VK_RIGHT);
    expect(app.previewTime==100*ms,L"three successive frames");
    key(VK_LEFT);expect(abs(app.previewTime-2*sec/30)<=1,L"step backward");
    key(VK_HOME);flush();
    logLine(L"Nominal frame stepping and millisecond clock passed");
    fits();checkSize();paint();
    auto base=bounds();
    expect(SendMessageW(win,WM_NCHITTEST,0,MAKELPARAM(base.right-1,base.bottom-2))==HTBOTTOMRIGHT,L"resize grip");
    int w=std::min(width(work)-8,width(base)+280);
    int h=std::min(height(work)-8,height(base)+156);
    SetWindowPos(win,nullptr,work.left+4,work.top+4,w,h,flags);
    SendMessageW(win,WM_EXITSIZEMOVE,0,0);
    checkSize();paint();
    key(VK_F11);flush();paint();
    auto full=clientBox();
    logLine(L"Work area "+dimsText(sizeOf(work))+L", restored "+dimsText({w,h})+L", maximized "+dimsText(sizeOf(full)));
    logLine(L"max position "+to_wstring(full.left)+L", "+to_wstring(full.top));
    fits();checkSize();
    expect(IsZoomed(win) && EqualRect(&work,&full),L"maximized onto work area");
    key(VK_F11);flush();paint();auto restored=bounds();
    expect(!IsZoomed(win)&&width(restored)==w&&height(restored)==h,L"restore from F11");
    auto dx=app.frame.w-studioSize.w,dy=app.frame.h-studioSize.h;
    auto& edit=app.desk.data.edits;
    auto timeBefore=app.previewTime;
    SendMessageW(win,WM_MOUSEMOVE,0,point(240,485+dy));paint();
    SendMessageW(win,WM_MOUSEMOVE,0,point(350,490+dy));
    expect(app.guidePending && app.onRuler(app.cursor),L"time hover is coalesced");
    SendMessageW(win,WM_TIMER,6,0);paint();
    expect(!app.guidePending && app.previewTime==timeBefore && !app.decoding && edit.shots.empty(),L"guide only, no seeks");
    click(674+dx,612+dy);
    expect(app.rates.open && app.targetFrames()==60,L"frame selector in the studio");
    const float left=(app.frame.w-414)*.5f,top=(app.frame.h-494)*.5f;
    click(left+352,top+274);expect(app.rates.number()==144,L"select a frame preset");
    key(VK_RETURN);expect(!app.rates.open && app.targetFrames()==144 && app.opt.smoothFps==60,L"one clip only");
    click(674+dx,612+dy);key('2');key('4');key('1');key(VK_RETURN);
    expect(app.rates.open,L"reject over 240 fps");
    key(VK_DELETE);key('3');key('0');key(VK_RETURN);expect(app.rates.open,L"reject same rate");
    key(VK_DELETE);key('1');key('0');key('9');key(VK_UP);click(left+357,top+400);click(left+282,top+452);
    expect(!app.rates.open && app.opt.smoothFps==110 && app.targetFrames()==110,L"custom fps with remember");
    SendMessageW(win,WM_TIMER,4,0);expect(loadOptions().smoothFps==110,L"persist custom target");
    click(674+dx,612+dy);key('6');key('0');key(VK_ESCAPE);
    expect(!app.rates.open&&app.targetFrames()==110,L"cancel FPS change");
    logLine(L"Studio frame rate presets, custom / invalid / saved values, cancellation passed");
    click(280+dx,406+dy);
    expect(app.desk.cinema,L"focus preview by mouse");
    click(315,210);expect(app.desk.playing,L"focus preview plays");
    click(315,210);expect(!app.desk.playing && edit.shots.empty(),L"focus clicks do not add effects");
    click(244+(app.frame.w-378)*.64f,app.frame.h-44);
    expect(abs(app.previewTime-app.clip.duration*.64)<20*ms,L"scrub after resize");
    key('Z');key('M');expect(edit.shots.empty()&&!app.desk.mark,L"preview ignores editing commands");
    flush();logLine(L"Focus playback and seeking passed");
    key(VK_ESCAPE);expect(!app.desk.cinema && app.page==Page::Studio,L"Esc returns to edit");
    key('F');expect(app.desk.cinema,L"keyboard focus preview");key('F');
    paint();
    auto a=point(100+(779+dx)*.25f,490+dy),b=point(100+(779+dx)*.57f,490+dy);
    SendMessageW(win,WM_LBUTTONDOWN,MK_LBUTTON,a);SendMessageW(win,WM_MOUSEMOVE,MK_LBUTTON,b);
    SendMessageW(win,WM_LBUTTONUP,0,b);
    expect(edit.shots.size()==1 && abs(edit.shots[0].begin-app.clip.duration*.25)<15*ms &&
        abs(edit.shots[0].end-app.clip.duration*.57)<15*ms,L"resized timeline drag maps to correct media time");
    flush();click(705+dx,206);paint();
    expect(app.pop.items.size()==9&&app.pop.anchor.x>=620+dx,L"anchored side menu");
    key(VK_ESCAPE);paint();
    click(385+dx,29);paint();
    expect(app.page==Page::Decor,L"resized background tab");
    app.decorPreset(1);paint();
    auto rail=app.decor.rails[0];click(rail.x+rail.w*.4f,rail.cy());
    expect(abs(app.decor.choice.video-52)<=1,L"slider hit after resize");
    auto video=app.decor.subject;paint();
    expect(app.decor.surface.w>0 && video.w>0,L"responsive background preview");
    click(666+dx,31);paint();expect(app.decor.sizing,L"resized canvas");
    key(VK_ESCAPE);click(680+dx,612+dy);
    expect(app.page==Page::Studio && !edit.backdrop.style,L"cancel layout");
    exampleArt();
    edit.cursor.separate=true;app.desk.data.cues.push_back({0,.3f,.5f,1});app.indexEvents();
    app.openPointer(dir/L"art"/L"pointer.png");paint();
    auto box=app.pointerBounds;
    click(box.x+box.w*.2f,box.y+box.h*.7f);
    expect(abs(app.draftPointer.hotX-.2f)<.01f && abs(app.draftPointer.hotY-.7f)<.01f,L"calibrate on enlarged grid");
    click(812+dx,333);paint();expect(app.pop.items.size()==7 && app.pop.anchor.x>=742+dx,L"right pointer popup");
    key(VK_ESCAPE);click(675+dx,604+dy);expect(app.page==Page::Studio,L"close calibration");
    paint();click(app.frame.w-53,31);paint();expect(IsZoomed(win),L"maximize button");fits();
    app.enter(Page::Engine);paint();checkSize();expect(!IsZoomed(win),L"settings compact");
    app.enter(Page::Studio);paint();expect(IsZoomed(win),L"restore maximized editor");
    app.desk.dirty=false;
    app.enter(Page::Home);paint();auto back=bounds();
    expect(!IsZoomed(win)&&EqualRect(&back,&home),L"restore the original compact window");
    logLine(L"Window resize, maximize, restore, timeline, focus preview, sliders and pointer calibration passed");
    app.library();paint();const int count=int(app.history.size());
    for(int kind=1;kind<5;kind++){
        click(66.f+kind*80.8f,120);paint();
        expect(app.filter==kind,L"media filter from UI");
        for(auto row:app.visibleFiles)expect(app.fileKinds[row]==kind || (kind==1&&app.fileKinds[row]==2),L"filter results");
    }
    click(66,120);paint();
    expect(int(app.visibleFiles.size())==count,L"reset to all files");
    logLine(L"Library filters passed");

    app.enter(Page::Settings);click(228,88);expect(app.settingsTab==1,L"interpolation tab");
    click(310,325);
    expect(app.rates.open&&app.rates.defaults,L"settings target entry");
    key('6');key('0');key(VK_RETURN);
    expect(!app.rates.open && app.opt.smoothFps==60,L"reset to 60 in settings");
    auto tone=dir/L"tone-device.mp4";
    const auto size=fs::file_size(tone);
    app.opt.folder=dir/L"display";
    app.file(tone);click(358,445);
    expect(app.page==Page::Convert,L"video interpolation entry");
    click(316,425);expect(app.page==Page::Encoding,L"encoding shortcut on conversion");
    click(255,512);expect(app.page==Page::Convert,L"return to conversion");
    click(330,300);paint();
    expect(app.rates.open && !app.rates.defaults && app.rates.number()==60,L"current video only");
    click(174,221);expect(app.rates.number()==60,L"30 fps is disabled");
    key(VK_NUMPAD9);key(VK_NUMPAD0);key(VK_RETURN);paint();
    expect(app.targetFrames()==90 && app.opt.smoothFps==60,L"custom 90 from number pad");
    click(217,509);
    expect(app.page==Page::Exporting && app.exportFps==90,L"export target from UI");
    auto begin=clockNow();
    while(app.page==Page::Exporting && clockNow()-begin<45*sec){
        flush();MsgWaitForMultipleObjects(0,nullptr,FALSE,8,QS_ALLINPUT);
    }
    if(app.page==Page::Error)fail(app.failure);
    if(app.page==Page::Exporting && app.job)app.job->cancel=true;
    expect(app.page==Page::Result && app.clip.interpolation && abs(app.clip.fps-90)<.1 &&
        app.clip.hasAudio && app.clip.original==tone && fs::file_size(tone)==size,L"90 fps copy with audio and original intact");
    expect(app.lastProgress==-1 && !app.taskbar,L"progress indicator cleared");
    app.file(tone);app.smooth();paint();
    expect(app.page==Page::Convert && app.targetFrames()==60,L"custom target applies only to the previous video");
    click(330,300);click(30,29);
    expect(!app.rates.open && app.targetFrames()==60 && app.page==Page::Convert,L"compact back cancels");
    logLine(L"Settings, numeric input, disabled preset and actual 90 fps export with audio passed");
}
