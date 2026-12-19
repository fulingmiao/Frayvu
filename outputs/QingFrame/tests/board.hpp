// All inputs are generated. Tests address only this process's windows.
void checkInkRaster() {
    using namespace qf::paint;
    Raster raster;
    Sheet screen,board;
    constexpr int w=640,h=360;
    vector<uint32_t> pixels(w*h);
    raster.attach(pixels.data(),{w,h},false);
    raster.repaint(screen);
    expect(pixels.front()==hitPixel && pixels.back()==hitPixel,L"hit-test alpha");
    auto draw=[&](Sheet& sheet,Nib nib,uint32_t c,float width,std::initializer_list<POINT> path,bool shift=false) {
        Stroke s{nib,c,width/h};
        for(auto p:path)raster.add(s,p.x,p.y,shift);
        raster.commit(sheet,std::move(s));
    };
    draw(screen,Nib::Marker,swatches[2],22,{{50,50},{250,50},{80,50},{180,50}});
    auto gold=pixels[50*w+99];
    expect((gold>>24)==105 && pixels[50*w+220]==gold,L"uniform highlighter without self-darkening");
    draw(screen,Nib::Marker,swatches[2],22,{{80,50},{125,50}});
    expect((pixels[50*w+99]>>24)>150,L"two independent marker strokes");
    draw(screen,Nib::Eraser,0,30,{{50,50},{250,50}});
    expect(pixels[50*w+99]==hitPixel,L"erase to transparent screen");
    draw(screen,Nib::Box,swatches[3],6,{{200,80},{520,220},{310,165}},true);
    expect(pixels[135*w+310]==(0xff000000u|swatches[3]) && pixels[188*w+260]!=(hitPixel) &&
        pixels[126*w+520]==hitPixel,L"constrained box and old draft removed");
    draw(screen,Nib::Pen,swatches[0],5,{{0,0},{639,359},{-170,580},{639,0},{0,0}});
    auto finished=pixels;
    raster.repaint(screen);
    expect(finished==pixels,L"screen replay exact");
    raster.attach(pixels.data(),{w,h},true);raster.repaint(board);
    expect(std::all_of(pixels.begin(),pixels.end(),[](auto p){return p==0xffffffffu;}),L"opaque clean board");
    draw(board,Nib::Oval,swatches[4],8,{{80,80},{250,240}},true);
    draw(board,Nib::Arrow,swatches[0],8,{{380,290},{565,245}},true);
    expect(pixels[165*w+80]==(0xff000000u|swatches[4]) && pixels[290*w+486]==(0xff000000u|swatches[0]),L"circle and snapped arrow");
    draw(board,Nib::Eraser,0,20,{{80,165}});
    expect(pixels[165*w+80]==0xffffffffu,L"erase to opaque board");
    const auto marked=pixels;
    raster.commit(board,{Nib::Clear});
    expect(!board.hasInk() && pixels[290*w+486]==0xffffffffu,L"board clear");
    --board.head;raster.repaint(board);
    expect(board.hasInk() && marked==pixels,L"undo clear");
    ++board.head;raster.repaint(board);
    expect(!board.hasInk(),L"redo clear");
    --board.head;
    draw(board,Nib::Pen,swatches[5],8,{{530,150}});
    expect(board.strokes.size()==board.head && board.hasInk(),L"branch after undo drops redo");
    raster.attach(pixels.data(),{w,h},false);raster.repaint(screen);
    expect(pixels==finished,L"independent page histories");
    raster.attach(pixels.data(),{w/2,h/2},true);raster.repaint(board);
    expect(pixels[75*w/2+265]==(0xff000000u|swatches[5]),L"relative coordinates survive resize");
    for(int i=0;i<800;++i)draw(board,Nib::Pen,swatches[5],6,{{i%270,20}});
    expect(!board.base.empty() && board.head<=768 && pixels[75*w/2+265]==(0xff000000u|swatches[5]),L"bounded undo preserves frozen drawing");
    logLine(L"Screen, board, transparent eraser, single-stroke opacity, snapping, undo/redo, resize and history limits passed");
}

// A deterministic stress pass including a 4K overlay, resizing and
// repeated cursor creation. No physical monitor is recorded.
void testInkLoad(App& app) {
    const auto before=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    const auto users=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
    auto& s=app.sketch;
    auto& feed=app.control.ink;
    auto draw=[&](int x,int y){
        auto h=s.window();
        SendMessageW(h,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(x,y));
        for(int i=1;i<31;++i)
            SendMessageW(h,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(x+4*i,y+int(16*std::sin(i*.24))));
        SendMessageW(h,WM_LBUTTONUP,0,MAKELPARAM(x+124,y+15));
    };
    auto target=app.target;
    RECT initial=app.target.area;
    Finally restore([&]{
        s.reset();feed.reset();app.target=target;app.control.finish=false;
    });
    app.target.area={-3200,-1600,640,560};
    auto start=clockNow();
    s.tool=Nib::Pen;s.weight=1;s.setColor(0);
    s.begin(app,false);
    auto cold=clockNow()-start;
    draw(50,100);
    auto first=clockNow()-start-cold;
    expect(feed.pixels.size()==size_t(3840*2160) && feed.size.w==3840,L"4K surface");
    auto area=[](RECT r){return int64_t(width(r))*height(r);};
    int64_t peak=0;
    start=clockNow();
    for(int j=0;j<48;++j) {
        int x=(j%8)*460+92,y=(j/8)*300+67;
        feed.dirty={};feed.changed=false;
        draw(x,y);
        expect(feed.changed && feed.pixels[y*3840+x]==(swatches[0]|0xff000000u),L"4K pen position");
        peak=std::max(peak,area(feed.dirty));
    }
    auto elapsed=clockNow()-start;
    expect(peak<3840*2160/100,L"small strokes must not publish a full 4K frame");
    feed.dirty={};feed.changed=false;
    for(int i=0;i<100;++i)s.sync();
    expect(!feed.changed,L"no refresh while idle");
    s.begin(app,true);expect(feed.white && feed.pixels.back()==0xffffffff,L"4K blank board");
    s.begin(app,false);expect(feed.pixels[100*3840+50]==(swatches[0]|0xff000000u),L"4K replay");
    logLine(L"3840x2160 cold "+to_wstring(cold/ms)+L"ms, first pen "+to_wstring(first/ms)+
        L"ms, 48 strokes × 32 events "+to_wstring(elapsed/ms)+L"ms, maximum dirty area "+to_wstring(peak)+L"px; idle unchanged");
    app.target.area=initial;s.sync();
    expect(feed.size.w==600 && feed.size.h==360,L"resize refresh");
    s.reset();feed.reset();
    for(int i=0;i<24;++i){
        s.begin(app,i%2==1);
        s.tool=Nib::Pen;s.setColor(i%7);draw(108,210);
        for(int t=0;t<6;++t) {
            s.tool=Nib(t);s.weight=t%3;
            SendMessageW(s.window(),WM_SETCURSOR,WPARAM(s.window()),MAKELPARAM(HTCLIENT,WM_MOUSEMOVE));
        }
        s.leave();
        s.reset();feed.reset();
    }
    auto after=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    auto last=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
    logLine(L"24 create / draw / exit cycles GDI "+to_wstring(before)+L" -> "+to_wstring(after)+
        L", USER "+to_wstring(users)+L" -> "+to_wstring(last));
    expect(after<=before+2 && last<=users+2,L"no per-session GDI or window leaks");
    // No capture here. A synthetic top-level window supplies physical bounds.
    auto lesson=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",L"",WS_POPUP,
        164,123,600,360,nullptr,nullptr,app.instance,nullptr);
    expect(lesson!=nullptr,L"fixture for following a window");
    Finally destroyLesson([&]{DestroyWindow(lesson);});
    ShowWindow(lesson,SW_SHOWNOACTIVATE);
    app.target.mode=Mode::Window;app.target.window=lesson;
    app.control.hiddenTarget=false;s.tool=Nib::Pen;s.weight=2;s.setColor(4);
    s.begin(app,true);draw(108,210);auto win=s.window();
    auto match=[&]{
        RECT pane{},targetBounds{};
        GetWindowRect(win,&pane);
        if(FAILED(DwmGetWindowAttribute(lesson,DWMWA_EXTENDED_FRAME_BOUNDS,&targetBounds,sizeof targetBounds)))
            GetWindowRect(lesson,&targetBounds);
        expect(EqualRect(&pane,&targetBounds) && feed.size.w==width(pane) && feed.size.h==height(pane),L"track window geometry");
        auto x=std::lround(108.5f*feed.size.w/600);
        auto y=std::lround(210.5f*feed.size.h/360);
        expect(feed.pixels.at(size_t(y)*feed.size.w+x)==(0xff000000u|swatches[4]),L"tracking retained content");
    };
    match();
    SetWindowPos(lesson,nullptr,242,140,900,540,SWP_NOACTIVATE|SWP_NOZORDER);
    DwmFlush();s.sync();match();
    SetWindowPos(lesson,nullptr,96,70,0,0,SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOSIZE);
    DwmFlush();s.sync();match();
    ShowWindow(lesson,SW_SHOWMINNOACTIVE);s.sync();
    expect(!IsWindowVisible(win) && feed.white,L"minimize keeps the board while hiding window");
    ShowWindow(lesson,SW_SHOWNOACTIVATE);DwmFlush();s.sync();match();
    app.control.finish=true;s.sync();
    expect(!IsWindowVisible(win),L"stopping hides overlay");
    logLine(L"Owned window move / resize / minimize / restore / stop passed");
}
