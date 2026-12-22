// A synthetic lesson makes an auditable demonstration of the recorder.
// Only this process's own drawing window is captured.
LRESULT CALLBACK lessonProc(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT) {
        PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);
        Finally end([&]{EndPaint(h,&ps);});
        try {
            Canvas c;c.begin(dc,1280,720,96);
            constexpr auto mid=Align::Center;
            c.gradient({0,0,1280,720},0,0x102039,0x102e3a);
            c.symbol(Mark::Logo,67,56,37,0x52e5c1);
            c.text(L"WinkNya",{118,50,135,48},24,0xe2f1f3,630);
            c.line({246,62},{246,87},0x7699a8);
            c.text(L"几何  /  01",{272,50,200,48},20,0x93adbc,540);
            c.text(L"三角形的面积",{69,170,516,92},64,0xf4fbfc,720);
            c.text(L"底边长 6 厘米，高 4 厘米。",{73,290,510,53},28,0xc1d8e5,450);
            c.box({72,387,434,116},19,0x20374e);
            c.text(L"面积  =  底 × 高 ÷ 2",{82,387,414,116},36,0xf5f9ff,625,mid);
            c.text(L"沿对角线分一分，答案是多少？",{74,560,515,48},24,0x97bbc7,500);
            c.box({602,121,604,478},30,0x18374a);
            for(int y=159;y<587;y+=32)for(int x=633;x<1186;x+=32)c.dot(float(x),float(y),1.3f,0x396078);
            c.poly({{724,466},{1084,466},{724,226}},0x239f9b,true);
            c.poly({{724,466},{1084,466},{724,226},{724,466}},0x86f9d6,false,4);
            c.poly({{724,442},{748,442},{748,466}},0x98fadc,false,3);
            c.text(L"6 cm",{825,477,158,50},26,0xddfdfa,620,mid);
            c.text(L"4 cm",{618,321,103,50},26,0xddfdfa,620,mid);
            for(float x:{724.f,1084.f})c.dot(x,466,5,0xbdffed);
            c.dot(724,226,5,0xbdffed);
            c.line({74,662},{1206,662},0x284859);
            c.text(L"Q I N G F R A M E",{73,668,427,38},15,0x80a6b2,520);
            c.end();
        } catch(...) {return 0;}
        return 0;
    }
    return DefWindowProcW(h,msg,wp,lp);
}

void testInkRecording(HINSTANCE instance,HWND fixture,bool prepared) {
    App app(instance);
    app.createWindow();
    auto& opt=app.opt;
    opt=Options{};opt.folder=dir/(prepared?L"standalone":L"lesson");
    opt.loopback=opt.mic=opt.camera=opt.shortcuts=false;
    opt.studio=opt.editCursor=true;opt.cursor=opt.ripple=opt.follow=true;
    opt.countdown=0;opt.fps=30;
    auto& target=app.boardTarget;
    opt.cursor=false;
    target={};target.mode=Mode::Window;target.window=fixture;target.pid=GetCurrentProcessId();
    expect(validate(target) && target.pid==GetCurrentProcessId(),L"owned window required");
    auto& state=app.control;
    std::atomic<bool> done{};
    state.pointerFixture=[&](Tick){return Pointer{.5f,.4f,true,state.ink.drawing.load()};};
    app.page=prepared?Page::BoardDesk:Page::Recording;
    auto& p=app.sketch;
    state.board=prepared?BoardSession::WhiteOnly:BoardSession::WithScreen;
    p.begin(app,true);
    std::thread worker;
    Finally cleanup([&]{
        state.finish=true;
        if(worker.joinable())worker.join();
        p.reset();DestroyWindow(app.hwnd);
    });
    auto waitUntil=[&](Tick until) {
        do {
            MSG msg{};
            while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
                if(msg.message==WM_QUIT)fail(L"early quit");
                TranslateMessage(&msg);DispatchMessageW(&msg);
            }
            if(done)fail(state.error.empty()?L"early end":state.error);
            Tick t=until-clockNow();if(t<=0)break;
            MsgWaitForMultipleObjects(0,nullptr,FALSE,DWORD(std::clamp<Tick>(t/ms,1,9)),QS_ALLINPUT);
        }while(true);
    };
    auto wait=[&](int n){waitUntil(clockNow()+ms*n);};
    auto layer=p.window();
    DWORD flag{};
    if(!prepared)expect(GetWindowDisplayAffinity(layer,&flag) && flag==WDA_EXCLUDEFROMCAPTURE,L"capture exclusion");
    RECT bounds{};GetWindowRect(layer,&bounds);
    expect(width(bounds)==1280 && height(bounds)==720,L"native drawing target");
    auto gesture=[&](Nib tool,int tint,int weight,std::initializer_list<POINT> path,int duration) {
        p.tool=tool;p.weight=weight;p.setColor(tint);
        auto send=[&](UINT msg,POINT where){
            SendMessageW(layer,msg,msg==WM_LBUTTONUP?0:MK_LBUTTON,MAKELPARAM(where.x,where.y));
        };
        auto t=clockNow();
        auto last=*path.begin();
        send(WM_LBUTTONDOWN,last);
        int n=0;
        for(auto v=path.begin()+1;v!=path.end();++v) {
            int steps=std::max(1,int(duration/16/(path.size()-1)));
            ++n;
            for(int j=1;j<=steps;++j) {
                auto moment=t+duration*ms*((n-1)*steps+j)/(steps*int(path.size()-1));
                waitUntil(moment);
                send(WM_MOUSEMOVE,{last.x+(v->x-last.x)*j/steps,last.y+(v->y-last.y)*j/steps});
            }
            last=*v;
        }
        send(WM_LBUTTONUP,last);
        if(state.pause || !state.ink.visible)fail(L"stroke failed: "+app.toast);
    };
    if(prepared) {
        // Draw the question before starting, using the same input and raster
        // as a normal free-writing session. No frame has been recorded yet.
        state.ready=true;
        gesture(Nib::Box,4,1,{{370,92},{910,452}},0);
        gesture(Nib::Pen,6,1,{{654,22},{643,23},{630,34},{624,49},{625,62},{633,69},{647,69},{655,61},{655,52},{648,46},{639,46},{625,53}},0);
        gesture(Nib::Pen,6,1,{{331,247},{308,281},{342,281}},0);
        gesture(Nib::Pen,6,1,{{333,258},{333,298}},0);
        expect(p.modified && p.hasInk() && !state.frames,L"prepared problem before first frame");
        state.reset(true);app.page=Page::Recording;
    }
    worker=std::thread([&]{capture(target,opt,state,false);done=true;});
    Tick started=clockNow();
    while(!state.ready && clockNow()-started<15*sec)wait(20);
    expect(state.ready,L"recording startup");wait(520);
    Tick opening{},screen{},clean{},returned{};
    if(!prepared) {
        p.begin(app,false);
        wait(710);
        opening=state.elapsed.load()-230*ms;
        gesture(Nib::Marker,2,1,{{259,453},{345,453},{460,453}},420);
        gesture(Nib::Oval,0,1,{{839,463},{970,538}},420);
        gesture(Nib::Arrow,2,1,{{1041,253},{917,355}},420);
        wait(760);screen=state.elapsed.load()-300*ms;
        logLine(L"Screen mark at "+to_wstring(screen/ms)+L"ms · display affinity "+to_wstring(flag));
        p.begin(app,true);
        wait(470);clean=state.elapsed.load()-230*ms;
        gesture(Nib::Box,4,1,{{370,92},{910,452}},560);
    } else {
        gesture(Nib::Pen,3,1,{{371,414},{408,414},{408,450}},285);
    }
    gesture(Nib::Pen,4,1,{{370,92},{910,452}},435);
    wait(260);
    // Handwriting on the board. The screen and board follow independent histories.
    gesture(Nib::Pen,6,1,{{398,533},{384,538},{372,553},{363,577},{364,601},{374,612},{393,611},{405,599},{404,583},{395,575},{380,575},{365,588}},315);
    gesture(Nib::Pen,6,1,{{442,555},{485,598}},98);
    gesture(Nib::Pen,6,1,{{484,555},{442,598}},98);
    gesture(Nib::Pen,6,1,{{545,534},{513,587},{564,587}},146);
    gesture(Nib::Pen,6,1,{{551,555},{551,613}},96);
    gesture(Nib::Pen,6,1,{{622,551}},65);
    gesture(Nib::Pen,6,1,{{593,574},{649,574}},94);
    gesture(Nib::Pen,6,1,{{622,598}},65);
    gesture(Nib::Pen,6,1,{{678,550},{687,537},{704,534},{717,540},{720,555},{710,571},{678,610},{726,610}},266);
    gesture(Nib::Pen,6,1,{{760,560},{805,560}},91);
    gesture(Nib::Pen,6,1,{{760,588},{805,588}},91);
    gesture(Nib::Pen,0,1,{{837,552},{857,535},{857,611}},133);
    gesture(Nib::Pen,0,1,{{892,550},{901,537},{918,534},{931,540},{934,555},{924,571},{892,610},{940,610}},262);
    gesture(Nib::Marker,2,1,{{826,617},{951,617}},197);
    wait(1050);auto answer=state.elapsed.load()-350*ms;
    if(!prepared) {
        p.begin(app,false);
        wait(760);returned=state.elapsed.load()-300*ms;
        p.leave();wait(340);
        expect(!state.ink.drawing && state.ink.visible && !state.ink.white,L"exit keeps screen annotation");
    } else expect(state.ink.white && state.ink.drawing,L"standalone throughout");
    state.finish=true;worker.join();
    if(!state.error.empty())fail(state.error);
    const auto& out=state.result;note(out);
    expect(out.file.parent_path().parent_path()==opt.folder/(prepared?L"白板录制":L"白板与屏幕")/L"自由书写",L"board categories");
    expect(!out.hasProject && !out.hasAudio && out.size.w==1280 && out.size.h==720,L"clean board recording");
    expect(!fs::exists(focusPath(out.file)),L"no desktop cursor metadata for board");
    auto read=[&](Tick at,const wchar_t* name) {
        Image im=readVideo(out.file,at,1280);
        expect(im && im.w==1280 && im.h==720,L"decoded true-size frame");
        savePng(opt.folder/(wstring(name)+L".png"),im);
        return im;
    };
    auto sample=[](const Image& im,int x,int y){
        const auto* a=im.bgra.data()+4*(size_t(y)*im.w+x);
        return std::array<int,3>{a[2],a[1],a[0]};
    };
    auto check=[&](const Image& frame){
        auto red=sample(frame,839,501),yellow=sample(frame,977,303);
        expect(red[0]>174 && red[1]<126 && red[2]<140,L"red ellipse burned in");
        expect(yellow[0]>185 && yellow[1]>137 && yellow[2]<116,L"arrow matches source, no stale crop");
        expect(sample(frame,11,12)[0]<45,L"screen source visible");
    };
    auto initial=read(0,L"initial");
    if(prepared) {
        auto side=sample(initial,370,200);
        expect(side[2]>175 && side[0]<105 && sample(initial,640,272)[0]>244 &&
            sample(initial,857,575)[1]>244,L"prepared question, no answer yet");
    } else {
        for(int y=0;y<720;++y)for(int x=0;x<1280;++x)for(int v:sample(initial,x,y))
            if(v<244)fail(L"The very first frame must already be the whiteboard");
        auto original=read(opening,L"original");
        expect(sample(original,839,501)[0]<65,L"no mark before drawing");
        auto marked=read(screen,L"pen");check(marked);
        expect(sample(marked,310,453)[0]>sample(original,310,453)[0]+38,L"translucent marker in MP4");
        auto plain=read(clean,L"plain");
        for(int y=0;y<720;++y)for(int x=0;x<1280;++x)for(int value:sample(plain,x,y))
            if(value<244)fail(L"uncovered pixel or controls on the empty board");
    }
    auto white=read(answer,L"whiteboard");
    auto edge=sample(white,370,200),digit=sample(white,857,575);
    expect(edge[2]>165 && edge[0]<115 && digit[0]>165 && digit[1]<126,L"board ink recorded");
    expect(sample(white,839,501)[0]>240 && sample(white,370,380)[1]<184,L"no old screen marks");
    if(prepared) {
        logLine(L"First frame has the prepared problem. Diagonal, calculation and answer recorded without a desktop session.");
        return;
    }
    check(read(returned,L"returned"));
    logLine(L"Whiteboard plain "+to_wstring(clean/ms)+L" ms, answer "+to_wstring(answer/ms)+L" ms, restored "+to_wstring(returned/ms)+L" ms");
    logLine(L"Decoded recording: 921600 clean white pixels, translucent marker, pen, arrow and independent screen/board state passed");
}
