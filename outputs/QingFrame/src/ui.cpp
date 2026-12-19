#include "ui.hpp"
#include <wtsapi32.h>
#include <shlobj.h>
namespace qf {
namespace {
UINT useDpi(UINT dpi,HMONITOR monitor,bool normal,Box size={0,0,W,H}) {
    if (!normal || !monitor) return dpi;
    MONITORINFO mi{};mi.cbSize=sizeof mi;
    if (!GetMonitorInfoW(monitor,&mi)) return dpi;
    return std::min({dpi,UINT((width(mi.rcWork)-8)*96/size.w),UINT((height(mi.rcWork)-8)*96/size.h)});
}
}
App::App(HINSTANCE module) :instance(module),opt(loadOptions()),defaultPointer(preferredPointer()) {
    auto ds=displays();
    if (!ds.empty()) target=ds[0];
}
App::~App() {
    stopPreview=true;
    control.finish=true;
    if(job) job->cancel=true;
    if (worker.joinable()) worker.join();
    if (decode.joinable()) decode.join();
    if (savePending) {try {saveOptions(opt);} catch (...) {}}
}
void App::redraw() {
    if(hwnd && IsWindow(hwnd)) InvalidateRect(hwnd,nullptr,FALSE);
}
void App::centerWindow() {
    HMONITOR mon=MonitorFromWindow(hwnd,MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{}; mi.cbSize=sizeof mi;
    if (!GetMonitorInfoW(mon,&mi)) return;
    auto r=mi.rcWork;
    int w=int(std::lround(W*scale)),h=int(std::lround(H*scale));
    int x=r.left+(width(r)-w)/2, y=r.top+(height(r)-h)/2;
    placement={x,y,x+w,y+h};
}
void App::layout(bool floating) {
    HMONITOR mon=MonitorFromRect(&placement,MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};mi.cbSize=sizeof mi;
    GetMonitorInfoW(mon,&mi);
    auto r=mi.rcWork;
    if(!floating) frame=wide(page)?studioSize:Box{0,0,W,H};
    else frame=page==Page::Countdown?Box{0,0,252,77}:Box{0,0,372,54};
    dpi=float(useDpi(GetDpiForWindow(hwnd),mon,!floating,frame));scale=dpi/96;
    int w=int(std::lround(frame.w*scale)),h=int(std::lround(frame.h*scale));
    LONG x=placement.left,y=placement.top;
    if(floating) {
        x=r.left+(width(r)-w)/2;
        y=page==Page::Countdown?r.top+(height(r)-h)/2:r.top+LONG(18*scale);
    }
    x=std::clamp(x,r.left,std::max(r.left,r.right-w));y=std::clamp(y,r.top,std::max(r.top,r.bottom-h));
    if (IsIconic(hwnd)) ShowWindow(hwnd,SW_RESTORE);
    SetWindowPos(hwnd,floating?HWND_TOPMOST:HWND_NOTOPMOST,x,y,w,h,SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_FRAMECHANGED);
    UpdateWindow(hwnd);
}
void App::expandStudio(bool large) {
    if(!hwnd || !IsWindow(hwnd))return;
    if(large) {
        GetWindowRect(hwnd,&desk.previous);
        placement=desk.previous;
        auto mon=MonitorFromRect(&placement,MONITOR_DEFAULTTONEAREST);
        float factor=useDpi(GetDpiForWindow(hwnd),mon,true,studioSize)/96.f;
        LONG dx=LONG((studioSize.w*factor-width(placement))*.5f);
        LONG dy=LONG((studioSize.h*factor-height(placement))*.5f);
        OffsetRect(&placement,-dx,-dy);
    } else placement=desk.previous;
    if(IsWindowVisible(hwnd))layout(false);
    else frame=large?studioSize:Box{0,0,W,H};
}
void App::createWindow() {
    WNDCLASSEXW wc{};
    wc.cbSize=sizeof wc;
    wc.hInstance=instance;
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
    wc.hIconSm=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,16,16,LR_SHARED));
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.lpfnWndProc=proc;wc.lpszClassName=className;
    RegisterClassExW(&wc);
    DWORD style=WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    hwnd=CreateWindowExW(WS_EX_APPWINDOW,className,L"轻帧录屏",style,0,0,int(W),int(H),
        nullptr,nullptr,instance,this);
    if (!hwnd) fail(L"无法创建主窗口。",HRESULT_FROM_WIN32(GetLastError()));
    dpi=float(useDpi(GetDpiForWindow(hwnd),MonitorFromWindow(hwnd,MONITOR_DEFAULTTOPRIMARY),true));
    scale=dpi/96;
    centerWindow();
    DWM_WINDOW_CORNER_PREFERENCE corner=DWMWCP_ROUND;
    DwmSetWindowAttribute(hwnd,DWMWA_WINDOW_CORNER_PREFERENCE,&corner,sizeof corner);
    COLORREF border=RGB(200,213,211);
    DwmSetWindowAttribute(hwnd,DWMWA_BORDER_COLOR,&border,sizeof border);
    MARGINS margin{1,1,1,1};
    DwmExtendFrameIntoClientArea(hwnd,&margin);
    taskbarMessage=RegisterWindowMessageW(L"TaskbarCreated");
    SetWindowPos(hwnd,nullptr,placement.left,placement.top,width(placement),height(placement),SWP_NOZORDER|SWP_FRAMECHANGED|SWP_NOACTIVATE);
}
int App::run(int show,const fs::path& open) {
    createWindow();
    WTSRegisterSessionNotification(hwnd,NOTIFY_FOR_THIS_SESSION);
    DragAcceptFiles(hwnd,TRUE);
    keymap();
    if (opt.shortcuts && std::find(keys.begin(),keys.end(),false)!=keys.end()) tell(L"部分快捷键已占用，可在设置里修改");
    ShowWindow(hwnd,show==SW_SHOWMINIMIZED?SW_SHOWMINIMIZED:SW_SHOWNORMAL);
    UpdateWindow(hwnd);
    if(!open.empty()) {try {file(open);} catch (...) {showError(describe());}}
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        TranslateMessage(&msg); DispatchMessageW(&msg);
    }
    return int(msg.wParam);
}
LRESULT CALLBACK App::proc(HWND window,UINT msg,WPARAM wp,LPARAM lp) {
    App* app=reinterpret_cast<App*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if (msg==WM_NCCREATE) {
        app=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        app->hwnd=window;
        SetWindowLongPtrW(window,GWLP_USERDATA,LONG_PTR(app));
    }
    if (!app) return DefWindowProcW(window,msg,wp,lp);
    try {return app->message(msg,wp,lp);}
    catch (...) {
        if (msg==WM_PAINT) {ValidateRect(window,nullptr);return 0;}
        app->showError(describe());
        return 0;
    }
}
LRESULT App::message(UINT msg,WPARAM wp,LPARAM lp) {
    Pt p{GET_X_LPARAM(lp)/scale,GET_Y_LPARAM(lp)/scale};
    const bool active=page==Page::Recording || page==Page::Countdown;
    switch(msg) {
    case WM_NCCALCSIZE:return 0;
    case WM_NCHITTEST:return HTCLIENT;
    case WM_NCACTIVATE:return DefWindowProcW(hwnd,msg,wp,-1);
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{
        PAINTSTRUCT ps{};
        HDC context=BeginPaint(hwnd,&ps);
        Finally release([&]{EndPaint(hwnd,&ps);});
        RECT r{};GetClientRect(hwnd,&r);
        if (context && width(r)>0 && height(r)>0 && !IsIconic(hwnd)) paint(context,width(r),height(r));
        return 0;
    }
    case WM_DPICHANGED: {
        auto r=*reinterpret_cast<RECT*>(lp);
        auto mon=MonitorFromRect(&r,MONITOR_DEFAULTTONEAREST);
        dpi=float(useDpi(HIWORD(wp),mon,!active,frame));scale=dpi/96;
        SetWindowPos(hwnd,nullptr,r.left,r.top,int(std::lround(frame.w*scale)),int(std::lround(frame.h*scale)),SWP_NOZORDER|SWP_NOACTIVATE);
        redraw();return 0;
    }
    case WM_DISPLAYCHANGE:
        if (!active && !IsIconic(hwnd)) {
            GetWindowRect(hwnd,&placement);
            layout(false);
        }
        return 0;
    case WM_GETMINMAXINFO:{
        auto mm=reinterpret_cast<MINMAXINFO*>(lp);
        mm->ptMinTrackSize={1,1};
        return 0;
    }
    case WM_SIZE:redraw();return 0;
    case WM_SETCURSOR:
        if (LOWORD(lp)==HTCLIENT) {
            SetCursor(LoadCursorW(nullptr,hover>=0?IDC_HAND:IDC_ARROW));return TRUE;
        }
        break;
    case WM_MOUSEMOVE:move(p);return 0;
    case WM_MOUSELEAVE:
        tracking=bubble=false;hover=-1;cursor={-100,-100};KillTimer(hwnd,3);redraw();return 0;
    case WM_LBUTTONDOWN:press(p);return 0;
    case WM_LBUTTONUP:release(p);return 0;
    case WM_RBUTTONDOWN:if(!pop.items.empty()) hideMenu();else if(page==Page::Recording)trayMenu();return 0;
    case WM_MOUSEWHEEL:wheel(GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA);return 0;
    case WM_CAPTURECHANGED:movingAnchor=false;decor.drag=-1;pressed=-1;dragStart=dragEnd=false;desk.drag=Drag::None;return 0;
    case WM_ACTIVATE:
        if(LOWORD(wp)==WA_INACTIVE) {bubble=false;if(!pop.items.empty())hideMenu();}
        break;
    case WM_KEYDOWN:
        if(!(lp&(1LL<<30)) || wp==VK_TAB || wp==VK_UP || wp==VK_DOWN || wp==VK_LEFT || wp==VK_RIGHT) onKey(int(wp));
        return 0;
    case WM_HOTKEY:hotkey(int(wp)-100);return 0;
    case WM_TIMER:
        if (wp==1) tick();
        else if (wp==2) {KillTimer(hwnd,2);toast.clear();redraw();}
        else if (wp==3) {KillTimer(hwnd,3);bubble=true;redraw();}
        else if (wp==5 && page==Page::Decor)pollWalls();
        else if (wp==4) {
            KillTimer(hwnd,4);
            try {saveOptions(opt);savePending=false;} catch (...) {tell(L"无法保存偏好设置");}
        }
        return 0;
    case WM_DROPFILES:{
        auto h=reinterpret_cast<HDROP>(wp);
        wchar_t path[32768]{};
        DragQueryFileW(h,0,path,UINT(std::size(path)));DragFinish(h);
        if (active || page==Page::Exporting || chooseActive || blocked) return 0;
        if(page==Page::Decor) {
            if(decor.sizing)return 0;
            try{importBackdrop(path);}catch(...){tell(describe());}
            return 0;
        }
        auto extension=fs::path(path).extension();
        auto cursorFile=!_wcsicmp(extension.c_str(),L".cur") || !_wcsicmp(extension.c_str(),L".ico");
        if(page==Page::TipImage || (page==Page::Effects && opt.separateCursor() && cursorFile) ||
           (page==Page::Studio && desk.data.edits.cursor.separate &&
            (cursorFile || ((desk.cursorPanel || desk.reviewPanel) && stillFormat(path))))) {
            openPointer(path);return 0;
        }
        if(stillFormat(path) && (page==Page::Effects || page==Page::Studio)){
            openDecor();
            if(page==Page::Decor){try{importBackdrop(path);}catch(...){tell(describe());}}
            return 0;
        }
        if(_wcsicmp(extension.c_str(),L".mp4") && _wcsicmp(extension.c_str(),L".qfz")) {
            tell(L"请拖入 MP4 视频或 .mp4.qfz 工程");return 0;
        }
        if((page==Page::Studio || (page==Page::Engine && engineBack==Page::Studio) ||
           (page==Page::Gif && gifBack==Page::Studio)) && !confirmLeave())return 0;
        file(path);
        return 0;
    }
    case wmFinished:onFinish();return 0;
    case wmFrame:{
        {std::lock_guard lock(previewGuard);
            if(token==gotToken && (page==Page::Trim || page==Page::Studio || page==Page::Gif)) {
                if(decoded) {preview=std::move(decoded);if(desk.playing)previewTime=decodedTime;}
                if(!previewIssue.empty()) {tell(previewIssue);previewIssue.clear();}
                if(desk.playing && !decoding)desk.playing=false;
                if(desk.playing && previewTime>=desk.start+desk.range)
                    desk.start=std::clamp<Tick>(previewTime,0,clip.duration-desk.range);
            }
        }
        tryPreview();redraw();return 0;
    }
    case wmTray:
        if (page==Page::Recording) {
            if (lp==WM_RBUTTONUP || lp==WM_CONTEXTMENU) trayMenu();
            else if (lp==WM_LBUTTONUP) showBar();
        }
        return 0;
    case wmRestore:
        if(page==Page::Recording) showBar();
        else if(!chooseActive) {ShowWindow(hwnd,SW_RESTORE);SetForegroundWindow(hwnd);}
        return 0;
    case WM_WTSSESSION_CHANGE:
        if(wp==WTS_SESSION_LOCK && active) {
            if (opt.stopOnLock || page==Page::Countdown) stop();
            else control.pause=true;
        }
        return 0;
    case WM_POWERBROADCAST:
        if(wp==PBT_APMSUSPEND && active)stop();
        return TRUE;
    case WM_QUERYENDSESSION:
        if (active) stop();
        if(job) job->cancel=true;
        return TRUE;
    case WM_SYSCOMMAND:
        if((wp&0xfff0)==SC_MAXIMIZE) return 0;
        if((wp&0xfff0)==SC_MINIMIZE && page==Page::Recording) {hideBar();return 0;}
        break;
    case WM_CLOSE:
        if(chooseActive || blocked) return 0;
        if(page==Page::TipImage){back();return 0;}
        if(page==Page::Decor){finishDecor(false);return 0;}
        if((page==Page::Studio || (page==Page::Engine && engineBack==Page::Studio) ||
           (page==Page::Gif && gifBack==Page::Studio)) && !confirmLeave())return 0;
        if(active) {stop();return 0;}
        if(page==Page::Exporting && job) {
            if (MessageBoxW(hwnd,L"要取消导出并退出轻帧吗？原视频会保留。",L"正在导出",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES) {
                exiting=true;
                if(job) job->cancel=true;
                else DestroyWindow(hwnd);
            }
            return 0;
        }
        DestroyWindow(hwnd);return 0;
    case WM_DESTROY:
        stopPreview=true;
        control.finish=true;
        if (job) job->cancel=true;
        WTSUnRegisterSessionNotification(hwnd);
        tray(false); unbind();
        PostQuitMessage(0);return 0;
    }
    if (taskbarMessage && msg==taskbarMessage && page==Page::Recording) {trayVisible=false;tray(true);return 0;}
    return DefWindowProcW(hwnd,msg,wp,lp);
}

#ifdef QF_TEST
void App::snapshots(const fs::path& dir) {
    createWindow();
    fs::create_directories(dir);
    auto render=[&](const wchar_t* name, float zoom=1.5f) {
        int w=int(frame.w*zoom),h=int(frame.h*zoom);
        HDC dc=CreateCompatibleDC(nullptr);
        BITMAPINFO bi{};
        bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth=w;bi.bmiHeader.biHeight=-h;
        bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
        void* ptr{};
        HBITMAP bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&ptr,nullptr,0);
        auto old=SelectObject(dc,bitmap);
        paint(dc,w,h,zoom*96);
        GdiFlush();
        Image im{w,h,vector<BYTE>(static_cast<BYTE*>(ptr),static_cast<BYTE*>(ptr)+size_t(w)*h*4)};
        for (size_t i=3;i<im.bgra.size();i+=4) im.bgra[i]=255;
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
        savePng(dir/(wstring(name)+L".png"),im);
    };
    opt=Options{};opt.studio=true;opt.editCursor=true;opt.ripple=false;
    opt.folder=L"C:\\Videos\\轻帧录屏";
    keys.fill(true);
    enter(Page::Home);
    render(L"home");render(L"100",1);render(L"125",1.25f);render(L"200",2);
    opt.studio=false;opt.autoSmooth=true;
    render(L"auto");render(L"direct",1);
    press({108,209});release({108,209});render(L"modes",1);hideMenu();
    enter(Page::Settings);render(L"autoSettings");
    opt.autoSmooth=false;
    enter(Page::Home);
    opt.maxSide=0;opt.countdown=0;opt.mic=true;opt.camera=true;
    target.mode=Mode::Window;target.title=L"用于验证超长标题的演示窗口 — 轻帧录屏";
    render(L"long");
    enter(Page::Settings);render(L"settings");
    press({301,90});release({301,90});render(L"choices");hideMenu();
    enter(Page::More);render(L"more");
    enter(Page::Keys);render(L"keys");
    opt.studio=true;opt.editCursor=true;enter(Page::Effects);render(L"effects");
    openPointer();render(L"newPointer",1);back();opt.editCursor=false;
    openDecor();decorPreset(1);decor.choice.video=76;decor.choice.zoom=122;decor.choice.radius=34;
    target.screen={0,0,1920,1080};
    render(L"layout",1);render(L"layout150");
    decor.sizing=true;decor.input={L"1080",L"1920"};render(L"canvas",1);
    chooseCanvas({1080,1920});render(L"vertical",1);
    chooseCanvas({});
    auto art=dir.parent_path()/L"test-clips"/L"art";
    if(fs::exists(art/L"sample.png")){
        importBackdrop(art/L"sample.png");decor.choice.zoom=124;
        render(L"picture",1.25f);
        decor.gallery=true;opt.wallFolder.clear();
        decor.walls=wallpapers(art/L"library");
        for(size_t i=0;i<std::min<size_t>(decor.walls.size(),6);i++)
            decor.thumbs[i]=readPng(decor.walls[i].thumb,480);
        render(L"gallery",1.25f);
        decor.gallery=false;
    }
    finishDecor(false);toast.clear();
    enter(Page::Engine);render(L"engine");
    detected={{},false,L"未找到安装目录"};lookedUp=true;
    render(L"missing");
    opt.studio=false;
    enter(Page::Webcam);render(L"webcam");
    enter(Page::Sound);render(L"audio");
    opt.folder=dir.parent_path()/L"test-clips";
    library();render(L"library");
    auto p=opt.folder/L"tone-device.mp4";
    if (fs::exists(p)) {
        file(p);
        onResult=true;render(L"result");
        auto sample=clip;
        for (const auto& candidate:history) {
            if (candidate.stem().wstring().find(L"_60帧")==wstring::npos) continue;
            try {
                Clip test;
                auto check=readVideo(candidate,0,320,&test);
                if (check && test.hasAudio==sample.hasAudio && abs(test.duration-sample.duration)<50*ms) {
                    clip=test;clip.original=p;
                    render(L"smoothResult");
                    break;
                }
            } catch (...) {}
        }
        clip=sample;
        enter(Page::Trim);begin=350*ms;end=2200*ms;render(L"trim");
        gifBack=Page::Trim;enter(Page::Gif);render(L"gif");
        enter(Page::Convert);render(L"convert");
        desk={};desk.range=clip.duration;desk.source=clip.file;
        desk.data.cues={{0,.2f,.5f,0},{500*ms,.25f,.4f,1},{1600*ms,.62f,.3f,0}};
        generateShots(desk.data,clip.duration,175);canRegenerate=true;
        desk.data.edits.covers.push_back({1450*ms,2410*ms,.07f,.4f,.38f,.8f});
        desk.data.edits.halo=true;
        enter(Page::Studio);desk.selected=0;previewTime=900*ms;
        render(L"studio",1.25f);render(L"studio100",1);render(L"studio200",2);
        desk.mark=true;render(L"mark",1);desk.mark=false;
        desk.selected=0;desk.area=true;previewTime=1620*ms;
        render(L"cover",1);
        enter(Page::Exporting);
        job=std::make_unique<Export>();
        job->progress=43;job->inserted=38;job->rendered=clip.duration*43/100;
        exportSmooth=true;output60=true;job->activeEngine=1;job->turns=18;startExport=clockNow()-4*sec;
        render(L"progress");
        pauseExport();render(L"paused");
    }
    auto demo=dir.parent_path()/L"test-clips"/L"example"/L"source.mp4";
    if(fs::exists(demo) && fs::exists(focusPath(demo))) {
        enter(Page::Home);file(demo);
        desk={};desk.range=clip.duration;desk.source=clip.file;
        loadProject(clip,desk.data);
        opt.folder=L"C:\\Videos\\轻帧录屏";
        previewTime=1250*ms;
        preview=readVideo(demo,previewTime,1120);clip.file=L"自动放大示例.mp4";
        desk.selected=0;indexEvents();enter(Page::Studio);cursor={-100,-100};
        render(L"showcase",1.5f);
        desk.cursorPanel=true;render(L"pointer",1.5f);render(L"pointer100",1.f);desk.cursorPanel=false;
        if(fs::exists(art/L"sample.png") && fs::exists(art/L"pointer.png")){
            auto& e=desk.data.edits;
            e.shots.clear();e.halo=false;desk.selected=-1;desk.reviewPanel=true;
            e.cursor.pulse=false;
            render(L"review",1.5f);render(L"review100",1.f);
            openPointer(art/L"pointer.png");artName=L"琥珀指针.png";
            render(L"importCursor",1.25f);render(L"importCursor100",1);
            commitPointer();toast.clear();e.cursor.pulse=true;
            openDecor();importBackdrop(art/L"sample.png",L"潮汐");
            decor.choice.video=81;decor.choice.zoom=126;decor.choice.radius=30;
            render(L"studioBackdrop",1.25f);render(L"studioBackdrop100",1);
            finishDecor(true);toast.clear();
            desk.dirty=false;
            render(L"combined",1.25f);
        }
        enter(Page::Result);render(L"demoResult");
    }
    enter(Page::Countdown);counter=3;frame={0,0,252,77};render(L"countdown");
    enter(Page::Recording);
    frame={0,0,372,54};
    control.ready=true;control.elapsed=65*sec;control.level=.5f;
    render(L"bar");
    keys.fill(false);
    DestroyWindow(hwnd);
}
#endif
} // namespace qf
