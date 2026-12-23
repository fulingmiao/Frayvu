#include "ui.hpp"
#ifdef QF_TEST
#include "../../FrayvuLive/tests/portrait_check.hpp"
#include "../../FrayvuLive/tests/language_check.hpp"
#endif
#include <wtsapi32.h>
#include <shlobj.h>
namespace qf {
namespace {
UINT useDpi(UINT dpi,HMONITOR monitor,bool normal,Box size={0,0,W,H}) {
    if ((!normal && size.w<300) || !monitor) return dpi;
    MONITORINFO mi{};mi.cbSize=sizeof mi;
    if (!GetMonitorInfoW(monitor,&mi)) return dpi;
    return std::min({dpi,UINT((width(mi.rcWork)-8)*96/size.w),UINT((height(mi.rcWork)-8)*96/size.h)});
}
}
App::App(HINSTANCE module) :instance(module),opt(loadOptions()),defaultPointer(preferredPointer()) {
    i18n::use(opt.language);
    auto ds=displays();
    if (!ds.empty()) target=ds[0];
    BOOL enabled{};
    allowMotion=SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0) && enabled;
}
App::~App() {
    if(reading)reading->cancel.request_stop();
    if(pageReader.joinable())pageReader.join();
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
void App::endMotion() {
    if(motionTimer)KillTimer(hwnd,7);
    motionTimer=moving=false;slides={};
}
float App::slide(unsigned channel,float goal) {
    if(!allowMotion || !paintTime)return goal;
    auto& s=slides.at(channel);
    if(!s.initialized)s={goal,goal,paintTime,true};
    auto value=[&] {
        float t=std::clamp(float(paintTime-s.since)/(165*ms),0.f,1.f);
        float r=1.f-t;
        return t==1?s.goal:s.goal+(s.from-s.goal)*r*r*r;
    };
    if(s.goal!=goal)s={value(),goal,paintTime,true};
    auto current=value();
    if(abs(current-goal)<.001f)return goal;
    moving=true;
    return current;
}
void App::syncAppearance() {
    DWORD light=1,bytes=sizeof(light);
    if(opt.appearance==0 && RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",
        RRF_RT_REG_DWORD,nullptr,&light,&bytes)!=ERROR_SUCCESS)light=1;
    canvas.dark=opt.appearance==2 || (opt.appearance==0 && !light);
    if(hwnd) {
        BOOL useDark=canvas.dark;
        DwmSetWindowAttribute(hwnd,DWMWA_USE_IMMERSIVE_DARK_MODE,&useDark,sizeof useDark);
        COLORREF border=useDark?RGB(60,60,60):RGB(216,216,216);
        DwmSetWindowAttribute(hwnd,DWMWA_BORDER_COLOR,&border,sizeof border);
        redraw();
    }
}
void App::appearanceMenu(Box anchor) {
    beginMenu(anchor,{{tr(L"跟随系统"),opt.appearance==0},{tr(L"浅色"),opt.appearance==1},{tr(L"深色"),opt.appearance==2}},
        [this](int n){opt.appearance=n;syncAppearance();store();});
}
void App::applyLanguage() {
    i18n::use(opt.language);
    // Only re-label the app’s display list. A window title may be user input.
    if(target.mode==Mode::Display || boardTarget.mode==Mode::Display) {
        for(const auto& d:displays()) {
            if(target.mode==Mode::Display && target.monitor==d.monitor)target.title=d.title;
            if(boardTarget.mode==Mode::Display && boardTarget.monitor==d.monitor)boardTarget.title=d.title;
        }
    }
    lookedUp=false;
    toast.clear();resetHits();redraw();
}
void App::languageMenu(Box anchor) {
    vector<Choice> locales;
    for(int i=0;i<=i18n::count;++i)locales.push_back({i18n::label(i),opt.language==i});
    beginMenu(anchor,std::move(locales),[this](int n){
        opt.language=n;applyLanguage();store();
    });
    pop.capacity=i18n::count+1;pop.first=0;
}
void App::resetHits() {
    hits.clear();pop={};
    hover=pressed=focus=-1;
    keyboardNav=bubble=false;
    KillTimer(hwnd,3);KillTimer(hwnd,6);guidePending=false;
}
void App::maximize() {
    if(wide(page)&&!changingFrame)ShowWindow(hwnd,IsZoomed(hwnd)?SW_RESTORE:SW_MAXIMIZE);
}
void App::sizeEditor(int w,int h) {
    if(!wide(page)||changingFrame||w<=0||h<=0)return;
    frame={0,0,std::max(studioSize.w,w/scale),std::max(studioSize.h,h/scale)};
    resetHits();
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
    HMONITOR mon=floating && inBoard()?boardTarget.monitor:MonitorFromRect(&placement,MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};mi.cbSize=sizeof mi;
    if(!GetMonitorInfoW(mon,&mi)){
        mon=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
        if(!GetMonitorInfoW(mon,&mi))return;
    }
    auto r=mi.rcWork;
    const bool editor=wide(page) && !floating;
    if(!floating) frame=editor?studioSize:Box{0,0,W,H};
    else frame=page==Page::Countdown?Box{0,0,252,77}:recordingBar();
    dpi=float(useDpi(GetDpiForWindow(hwnd),mon,!floating,frame));scale=dpi/96;
    if(editor) {
        frame.w=std::clamp(float(preferredSize.w),frame.w,std::max(frame.w,(width(r)-8)/scale));
        frame.h=std::clamp(float(preferredSize.h),frame.h,std::max(frame.h,(height(r)-8)/scale));
    }
    int w=int(std::lround(frame.w*scale)),h=int(std::lround(frame.h*scale));
    LONG x=placement.left,y=placement.top;
    if(editor && expanded && IsZoomed(hwnd)) {
        x=r.left;y=r.top;w=width(r);h=height(r);
        frame={0,0,w/scale,h/scale};
    }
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
    const bool visible=IsWindowVisible(hwnd)!=FALSE;
    changingFrame=true;
    const LONG_PTR resizeStyle=WS_THICKFRAME|WS_MAXIMIZEBOX;
    if(large) {
        GetWindowRect(hwnd,&compactRect);
        placement=compactRect;
        const auto mon=MonitorFromRect(&placement,MONITOR_DEFAULTTONEAREST);
        float factor=useDpi(GetDpiForWindow(hwnd),mon,true,studioSize)/96.f;
        if(!preferredSize.w) {
            // Grow the preview first on displays with space to spare. Retain
            // the compact minimum and honor manual resizing for the session.
            MONITORINFO mi{sizeof mi};
            if(factor>0 && GetMonitorInfoW(mon,&mi)) {
                float room=std::clamp(std::min((width(mi.rcWork)/factor-studioSize.w-64)/16,
                    (height(mi.rcWork)/factor-studioSize.h-56)/9),0.f,14.f);
                preferredSize={int(studioSize.w+16*room),int(studioSize.h+9*room)};
            }
        }
        LONG dx=LONG((std::max(studioSize.w,float(preferredSize.w))*factor-width(placement))*.5f);
        LONG dy=LONG((std::max(studioSize.h,float(preferredSize.h))*factor-height(placement))*.5f);
        OffsetRect(&placement,-dx,-dy);
        SetWindowLongPtrW(hwnd,GWL_STYLE,GetWindowLongPtrW(hwnd,GWL_STYLE)|resizeStyle);
    } else {
        if(visible && IsZoomed(hwnd))ShowWindow(hwnd,SW_RESTORE);
        SetWindowLongPtrW(hwnd,GWL_STYLE,GetWindowLongPtrW(hwnd,GWL_STYLE)&~resizeStyle);
        placement=compactRect;
    }
    if(visible)layout(false);
    else frame=large?studioSize:Box{0,0,W,H};
    changingFrame=false;
    if(visible && large && expanded)ShowWindow(hwnd,SW_MAXIMIZE);
}
void App::createWindow() {
    WNDCLASSEXW wc{};
    wc.cbSize=sizeof wc;
    wc.style=CS_DBLCLKS;
    wc.hInstance=instance;
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));
    wc.hIconSm=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(101),IMAGE_ICON,
                                            GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED));
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.lpfnWndProc=proc;wc.lpszClassName=className;
    RegisterClassExW(&wc);
    DWORD style=WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX;
    hwnd=CreateWindowExW(WS_EX_APPWINDOW,className,L"WinkNya",style,0,0,int(W),int(H),
        nullptr,nullptr,instance,this);
    if (!hwnd) fail(tr(L"无法创建主窗口。"),HRESULT_FROM_WIN32(GetLastError()));
    dpi=float(useDpi(GetDpiForWindow(hwnd),MonitorFromWindow(hwnd,MONITOR_DEFAULTTOPRIMARY),true));
    scale=dpi/96;
    centerWindow();
    DWM_WINDOW_CORNER_PREFERENCE corner=DWMWCP_ROUND;
    DwmSetWindowAttribute(hwnd,DWMWA_WINDOW_CORNER_PREFERENCE,&corner,sizeof corner);
    syncAppearance();
    MARGINS margin{1,1,1,1};
    DwmExtendFrameIntoClientArea(hwnd,&margin);
    taskbarMessage=RegisterWindowMessageW(L"TaskbarCreated");
    SetWindowPos(hwnd,nullptr,placement.left,placement.top,width(placement),height(placement),SWP_NOZORDER|SWP_FRAMECHANGED|SWP_NOACTIVATE);
}
int App::run(int show,const fs::path& open) {
    createWindow();
    sessionRegistered=WTSRegisterSessionNotification(hwnd,NOTIFY_FOR_THIS_SESSION)!=FALSE;
    DragAcceptFiles(hwnd,TRUE);
    keymap();
    if(auto conflict=shortcutConflict();!conflict.empty())tell(std::move(conflict));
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
    const bool barWindow=active || page==Page::BoardDesk;
    switch(msg) {
    case WM_NCCALCSIZE:{
        // On maximized windows Windows may keep a non-visible resize border
        // outside rcWork. Do not count that border as usable client pixels.
        if(wide(page) && IsZoomed(hwnd)) {
            auto& area=*reinterpret_cast<RECT*>(lp); // first member of NCCALCSIZE_PARAMS
            MONITORINFO mi{};mi.cbSize=sizeof mi;
            RECT usable{};
            if(GetMonitorInfoW(MonitorFromRect(&area,MONITOR_DEFAULTTONEAREST),&mi) &&
               IntersectRect(&usable,&mi.rcWork,&area))area=usable;
        }
        return 0;
    }
    case WM_SETTINGCHANGE: {
        if(!opt.language && i18n::current()!=i18n::system())applyLanguage();
        BOOL enabled{};
        allowMotion=SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0) && enabled;
        if(!allowMotion){endMotion();redraw();}
        [[fallthrough]];
    }
    case WM_THEMECHANGED:
        if(!opt.appearance)syncAppearance();
        break;
    case WM_NCHITTEST:{
        if(!wide(page)||IsZoomed(hwnd))return HTCLIENT;
        RECT r{};GetWindowRect(hwnd,&r);
        const auto grip=LONG(std::ceil(6*scale));
        bool l=GET_X_LPARAM(lp)<r.left+grip, rt=GET_X_LPARAM(lp)>=r.right-grip;
        if(GET_Y_LPARAM(lp)<r.top+grip)return l?HTTOPLEFT:rt?HTTOPRIGHT:HTTOP;
        if(GET_Y_LPARAM(lp)>=r.bottom-grip)return l?HTBOTTOMLEFT:rt?HTBOTTOMRIGHT:HTBOTTOM;
        return l?HTLEFT:rt?HTRIGHT:HTCLIENT;
    }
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
        Box base=barWindow?frame:wide(page)?studioSize:Box{0,0,W,H};
        dpi=float(useDpi(HIWORD(wp),mon,!barWindow,base));scale=dpi/96;
        MONITORINFO mi{};mi.cbSize=sizeof mi;
        if(GetMonitorInfoW(mon,&mi)) {
            auto space=mi.rcWork;
            if(IsZoomed(hwnd) && wide(page))r=space;
            else {
                auto w=std::min<LONG>(width(space),std::lround(frame.w*scale));
                auto h=std::min<LONG>(height(space),std::lround(frame.h*scale));
                r.left=std::clamp(r.left,space.left,space.right-w);
                r.top=std::clamp(r.top,space.top,space.bottom-h);
                r.right=r.left+w;r.bottom=r.top+h;
            }
        }
        SetWindowPos(hwnd,nullptr,r.left,r.top,width(r),height(r),SWP_NOZORDER|SWP_NOACTIVATE);
        RECT client{};GetClientRect(hwnd,&client);
        sizeEditor(width(client),height(client));
        redraw();return 0;
    }
    case WM_DISPLAYCHANGE:
        if (barWindow && inBoard()) {boardDisplayChanged();return 0;}
        if (!barWindow && !IsIconic(hwnd) && !changingFrame) {
            GetWindowRect(hwnd,&placement);
            layout(false);redraw();
        }
        return 0;
    case WM_GETMINMAXINFO:{
        auto mm=reinterpret_cast<MINMAXINFO*>(lp);
        mm->ptMinTrackSize={1,1};
        if(wide(page)) {
            mm->ptMinTrackSize={std::lround(studioSize.w*scale),std::lround(studioSize.h*scale)};
            MONITORINFO mi{};mi.cbSize=sizeof mi;
            if(GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&mi)){
                mm->ptMaxPosition={mi.rcWork.left-mi.rcMonitor.left,mi.rcWork.top-mi.rcMonitor.top};
                mm->ptMaxSize={width(mi.rcWork),height(mi.rcWork)};
            }
        }
        return 0;
    }
    case WM_SIZE:
        if(wide(page) && !changingFrame && wp!=SIZE_MINIMIZED) {
            expanded=wp==SIZE_MAXIMIZED;
            sizeEditor(LOWORD(lp),HIWORD(lp));
        }
        redraw();return 0;
    case WM_EXITSIZEMOVE:
        if(wide(page)&&!changingFrame&&!IsZoomed(hwnd)&&!IsIconic(hwnd))
            preferredSize={int(std::lround(frame.w)),int(std::lround(frame.h))};
        break;
    case WM_SETCURSOR:
        if (LOWORD(lp)==HTCLIENT) {
            auto shape=hover>=0?IDC_HAND:IDC_ARROW;
            if(pop.items.empty() && !rates.open){
                if(dragStart || dragEnd || desk.drag==Drag::Start || desk.drag==Drag::End ||
                    (page==Page::Trim && trimRange.contains(cursor)) || (page==Page::Gif && gifRange.contains(cursor)))
                    shape=IDC_SIZEWE;
                else if((page==Page::TipImage && draftPointer.art && pointerBounds.contains(cursor)) ||
                    (page==Page::Studio && !desk.cinema && desk.mark && hover<0))shape=IDC_CROSS;
                else if(desk.drag==Drag::Shift)shape=IDC_SIZEALL;
            }
            SetCursor(LoadCursorW(nullptr,shape));return TRUE;
        }
        break;
    case WM_MOUSEMOVE:move(p);return 0;
    case WM_MOUSELEAVE:
        tracking=bubble=false;hover=-1;cursor={-100,-100};KillTimer(hwnd,3);redraw();return 0;
    case WM_LBUTTONDBLCLK:
        if(wide(page) && !rates.open && p.y<56 && pop.items.empty() && hit(p)<0) {maximize();return 0;}
        [[fallthrough]];
    case WM_LBUTTONDOWN:press(p);return 0;
    case WM_LBUTTONUP:release(p);return 0;
    case WM_RBUTTONDOWN:if(rates.open)closeRates(false);else if(!pop.items.empty()) hideMenu();else if(page==Page::Recording)trayMenu();return 0;
    case WM_MOUSEWHEEL:wheel(GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA);return 0;
    case WM_CAPTURECHANGED:movingAnchor=false;decor.drag=-1;pressed=-1;dragStart=dragEnd=false;desk.drag=Drag::None;return 0;
    case WM_ACTIVATE:
        if(LOWORD(wp)==WA_INACTIVE) {bubble=false;if(!pop.items.empty())hideMenu();}
        break;
    case WM_SYSKEYDOWN:
        if(page!=Page::Keys || requestKey<0)break;
        [[fallthrough]];
    case WM_KEYDOWN:
        if(!(lp&(1LL<<30)) || wp==VK_TAB || wp==VK_UP || wp==VK_DOWN || wp==VK_LEFT || wp==VK_RIGHT) onKey(int(wp));
        return 0;
    case WM_HOTKEY:globalKey(int(wp)-100,lp);return 0;
    case WM_TIMER:
        if (wp==1) tick();
        else if(wp==8)pollBoard();
        else if (wp==2) {
            // Do not swap the footer action between pointer down and up.
            if(page==Page::Home && pressed>=0 && !toast.empty())SetTimer(hwnd,2,120,nullptr);
            else {KillTimer(hwnd,2);toast.clear();redraw();}
        }
        else if (wp==3) {KillTimer(hwnd,3);bubble=true;redraw();}
        else if (wp==5 && page==Page::Decor)pollWalls();
        else if(wp==7 && motionTimer) {
            if(IsIconic(hwnd) || !IsWindowVisible(hwnd))endMotion();
            else redraw();
        }
        else if (wp==6) {
            KillTimer(hwnd,6);guidePending=false;
            if(onRuler(cursor))redraw();
        }
        else if (wp==4) {
            KillTimer(hwnd,4);
            try {saveOptions(opt);savePending=false;} catch (...) {tell(tr(L"无法保存偏好设置"));}
        }
        return 0;
    case WM_DROPFILES:{
        auto h=reinterpret_cast<HDROP>(wp);
        wchar_t path[32768]{};
        Finally finish([&]{DragFinish(h);});
        DragQueryFileW(h,0,path,UINT(std::size(path)));
        if((page==Page::Home || page==Page::BoardDesk) && boardSelected && handoutFormat(path)) {
            auto count=DragQueryFileW(h,0xffffffff,nullptr,0);
            if(count>128){tell(tr(L"一次最多导入 128 个文件"));return 0;}
            vector<fs::path> files;
            for(UINT i=0;i<count;i++) {
                if(DragQueryFileW(h,i,path,UINT(std::size(path))))files.emplace_back(path);
            }
            if(!files.empty())importBoard(std::move(files));
            return 0;
        }
        if(reading)return 0;
        if (active || page==Page::BoardDesk || page==Page::Exporting || chooseActive || blocked || rates.open) return 0;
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
            tell(tr(L"请拖入 MP4 视频或 .mp4.qfz 工程"));return 0;
        }
        if((page==Page::Studio || ((page==Page::Engine || page==Page::Encoding) && engineBack==Page::Studio) ||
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
        if((wp&0xfff0)==SC_MAXIMIZE && !wide(page))return 0;
        if((wp&0xfff0)==SC_MINIMIZE && (page==Page::Recording || page==Page::BoardDesk)) {hideBar();return 0;}
        break;
    case WM_CLOSE:
        if(chooseActive || blocked) return 0;
        if(rates.open){closeRates(false);return 0;}
        if(page==Page::TipImage){back();return 0;}
        if(page==Page::Decor){finishDecor(false);return 0;}
        if((page==Page::Studio || ((page==Page::Engine || page==Page::Encoding) && engineBack==Page::Studio) ||
           (page==Page::Gif && gifBack==Page::Studio)) && !confirmLeave())return 0;
        if(page==Page::BoardDesk){leaveBoard();return 0;}
        if(active) {stop();return 0;}
        if(page==Page::Exporting && job) {
            if (MessageBoxW(hwnd,tr(L"要取消导出并退出 WinkNya 吗？原视频会保留。"),tr(L"正在导出"),MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES) {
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
        if(sessionRegistered)WTSUnRegisterSessionNotification(hwnd);
        tray(false); unbind();
        PostQuitMessage(0);return 0;
    }
    if (taskbarMessage && msg==taskbarMessage && page==Page::Recording) {trayVisible=false;tray(true);return 0;}
    return DefWindowProcW(hwnd,msg,wp,lp);
}

#ifdef QF_TEST
void App::snapshots(const fs::path& dir) {
    if(!winknya::test::checkLanguages(1090))fail(L"Invalid recorder language resource");
    createWindow();
    fs::create_directories(dir);
    wstring invalidChrome;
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
        for(const auto& item:hits) {
            auto b=item.bounds;
            if(b.w<=0||b.h<=0||b.x<-.1f||b.y<-.1f||b.right()>frame.w+.1f||b.bottom()>frame.h+.1f)
                fail(wstring(name)+L" 控件超出窗口 "+item.hint);
        }
        Image im{w,h,vector<BYTE>(static_cast<BYTE*>(ptr),static_cast<BYTE*>(ptr)+size_t(w)*h*4)};
        for (size_t i=3;i<im.bgra.size();i+=4) im.bgra[i]=255;
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
        savePng(dir/(wstring(name)+L".png"),im);
        // Verify the actual painting and retain palette checks on all controls.
        const wstring view=name;
        if(view==L"home" || view==L"dark" || view==L"100" || view==L"125" || view==L"200" ||
           view==L"dark100" || view==L"long" || view.starts_with(L"feedback") || view.starts_with(L"boardHome") ||
           view.starts_with(L"areaHome") || view.starts_with(L"windowHome") ||
           view.starts_with(L"boardSwitch") || view==L"bar" || view==L"barHint" ||
           view==L"barDark" || view==L"barPause" || view==L"barMic" || view==L"barQuiet" ||
           view==L"rates" || view==L"ratesDark" || view==L"engine" ||
           view.starts_with(L"settings") || view.starts_with(L"encoding") || view==L"autoSettings" ||
           view==L"more" || view==L"moreDark") {
            winknya::test::PortraitCheck photo;
            if(page==Page::Home){
                if(boardSelected)photo={264,148,143,99};
                else if(target.mode==Mode::Window)photo={263,152,145,96};
                else photo={246,126,186,136};
                if(!photo.matches(im.bgra.data(),w,h,zoom,zoom))
                    fail(view+L" 首页插画缺失或构图错误");
            }
            for(size_t i=0;i<im.bgra.size();i+=4) {
                auto* px=im.bgra.data()+i;
                if(px[1]>px[2]+10 && px[1]>px[0]+3 && px[1]>50 &&
                   !photo.contains(float(i/4%w)/zoom,float(i/4/w)/zoom)){
                    invalidChrome+=view+L" @ "+to_wstring(i/4%w)+L","+to_wstring(i/4/w)+L"  ";
                    break;
                }
            }
        }

    };
    auto localized=[&](const wchar_t* name){
        for(int id=2;id<=i18n::count;++id){
            i18n::use(id);
            render((wstring(i18n::language().tag)+L"-"+name).c_str(),1);
        }
        i18n::use(1);
    };
    opt=Options{};opt.studio=true;opt.editCursor=true;opt.ripple=false;
    canvas.dark=false;
    opt.folder=L"C:\\Videos\\WinkNya";
    keys.fill(true);
    enter(Page::Home);
    for(int id=1;id<=i18n::count;++id){
        opt.language=id;applyLanguage();
        const auto stem=wstring(i18n::language().tag);
        render((stem+L"-home").c_str(),1);
        enter(Page::Settings);
        for(int tab=0;tab<3;tab++){
            settingsTab=tab;canvas.dark=tab==1;
            render((stem+L"-settings"+to_wstring(tab)).c_str(),tab==1?1.5f:1.f);
        }
        if(id==1 || id==3){
            languageMenu({181,14,132,35});
            render((stem+L"-languages").c_str(),1.5f);
            hideMenu();
        }
        enter(Page::Keys);render((stem+L"-keys").c_str(),1);
        enter(Page::Effects);render((stem+L"-effects").c_str(),1);
        enter(Page::Storage);render((stem+L"-storage").c_str(),1);
        enter(Page::Encoding);render((stem+L"-encoding").c_str(),1);
        enter(Page::Home);
    }
    opt.language=1;applyLanguage();
    render(L"home");render(L"100",1);render(L"125",1.25f);render(L"200",2);
    auto baseFolder=opt.folder;
    opt.folder=L"C:\\Videos\\WinkNya\\课程录制与演示素材示例\\第十二单元超长文件夹名称检查";
    cursor={390,525};render(L"feedbackLong",1);
    opt.folder=baseFolder;cursor={-100,-100};
    enter(Page::Error);failure=L"保存位置暂时不可用，请重新选择文件夹。";
    render(L"feedbackError",1);failure.clear();enter(Page::Home);
    keys[RecordStart]=keys[RecordStop]=false;
    toast=shortcutConflict();render(L"shortcutNotice",1);toast.clear();keys.fill(true);
    canvas.dark=true;render(L"dark");render(L"dark100",1);canvas.dark=false;
    auto originalTarget=target;
    target.mode=Mode::Window;target.title=L"视频剪辑课";target.screen={0,0,1920,1080};
    render(L"windowHome",1);canvas.dark=true;render(L"windowHomeDark");canvas.dark=false;
    target.mode=Mode::Area;target.area={30,20,1310,740};
    render(L"areaHome",1);canvas.dark=true;render(L"areaHomeDark");canvas.dark=false;
    target=originalTarget;
    selectBoard();cursor={-100,-100};render(L"boardHome");render(L"boardHome100",1);localized(L"board-home");
    allowScreen=true;canvas.dark=true;render(L"boardSwitch");render(L"boardSwitch100",1);
    boardSelected=false;allowScreen=false;canvas.dark=false;
    opt.studio=false;opt.autoSmooth=true;
    render(L"auto");render(L"direct",1);
    press({108,221});release({108,221});render(L"modes",1);hideMenu();
    cursor={-100,-100};enter(Page::Settings);settingsTab=1;render(L"autoSettings");canvas.dark=true;render(L"settingsDark",1);canvas.dark=false;
    opt.autoSmooth=false;
    enter(Page::Home);
    opt.maxSide=0;opt.countdown=0;opt.mic=true;opt.camera=true;
    target.mode=Mode::Window;target.title=L"用于验证超长标题的演示窗口 — WinkNya";
    render(L"long");
    cursor={-100,-100};enter(Page::Settings);render(L"settings");render(L"settings100",1);
    openEncoding();render(L"encoding",1);opt.exportCodec=2;
    canvas.dark=true;render(L"encodingDark",1);canvas.dark=false;
    opt.exportCodec=0;back();
    press({301,154});release({301,154});render(L"choices");hideMenu();
    settingsTab=1;showRates();render(L"defaultRates",1);localized(L"rates");closeRates(false);
    cursor={-100,-100};settingsTab=2;render(L"more");canvas.dark=true;render(L"moreDark",1);canvas.dark=false;
    enter(Page::Storage);render(L"storage",1);opt.storage=1;
    canvas.dark=true;render(L"storageDark",1);canvas.dark=false;opt.storage=0;back();
    enter(Page::Keys);cursor={-100,-100};render(L"keys");render(L"keys100",1);
    opt.keys[RecordStart]={VK_F8,0};opt.keys[RecordStop]={VK_F9,0};
    render(L"keysSplit",1);opt.keys=Options{}.keys;
    opt.studio=true;opt.editCursor=true;enter(Page::Effects);render(L"effects");canvas.dark=true;render(L"effectsDark",1);canvas.dark=false;
    openPointer();render(L"newPointer",1);localized(L"pointer");back();opt.editCursor=false;
    openDecor();decorPreset(1);decor.choice.video=76;decor.choice.zoom=122;decor.choice.radius=34;
    target.screen={0,0,1920,1080};
    render(L"layout",1);localized(L"layout");render(L"layout150");
    decor.sizing=true;decor.input={L"1080",L"1920"};render(L"canvas",1);localized(L"canvas");canvas.dark=true;render(L"canvasDark",1);canvas.dark=false;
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
        render(L"gallery",1.25f);frame={0,0,1312,864};canvas.dark=true;render(L"galleryWide",1);frame=studioSize;canvas.dark=false;
        decor.gallery=false;
    }
    finishDecor(false);toast.clear();
    enter(Page::Engine);render(L"engine");localized(L"engine");
    detected={{},false,L"未找到安装目录"};lookedUp=true;
    render(L"missing");
    opt.studio=false;
    enter(Page::Webcam);render(L"webcam");localized(L"webcam");
    enter(Page::Sound);render(L"audio");localized(L"audio");
    opt.folder=dir.parent_path()/L"test-clips";
    library();render(L"library");localized(L"library");
    auto p=opt.folder/L"tone-device.mp4";
    if (fs::exists(p)) {
        file(p);
        opt.folder=L"C:\\Videos\\WinkNya";cursor={-100,-100};
        onResult=true;render(L"result");localized(L"result");canvas.dark=true;render(L"resultDark",1);canvas.dark=false;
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
        enter(Page::Trim);begin=350*ms;end=2200*ms;render(L"trim");localized(L"trim");canvas.dark=true;render(L"trimDark",1);canvas.dark=false;
        gifBack=Page::Trim;enter(Page::Gif);render(L"gif");localized(L"gif");
        enter(Page::Convert);render(L"convert");localized(L"convert");clipFps=144;
        canvas.dark=true;render(L"convertDark",1);showRates();render(L"ratesDark",1);closeRates(false);
        canvas.dark=false;render(L"target144");showRates();render(L"rates",1.5f);
        typeRate('1');typeRate('1');typeRate('3');render(L"customRate",1);
        typeRate(VK_DELETE);typeRate('2');typeRate('4');typeRate('1');render(L"invalidRate",1);
        closeRates(false);clipFps=0;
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
        exportSmooth=true;interpolating=true;exportFps=60;job->activeEngine=1;job->turns=18;startExport=clockNow()-4*sec;
        render(L"progress");canvas.dark=true;render(L"progressDark",1);canvas.dark=false;
        pauseExport();render(L"paused");
    }
    auto demo=dir.parent_path()/L"test-clips"/L"example"/L"source.mp4";
    if(fs::exists(demo) && fs::exists(focusPath(demo))) {
        enter(Page::Home);file(demo);
        desk={};desk.range=clip.duration;desk.source=clip.file;
        loadProject(clip,desk.data);
        opt.folder=L"C:\\Videos\\WinkNya";
        previewTime=1250*ms;
        preview=readVideo(demo,previewTime,1120);clip.file=L"自动放大示例.mp4";
        desk.selected=0;indexEvents();enter(Page::Studio);cursor={-100,-100};
        render(L"showcase",1.5f);localized(L"studio");canvas.dark=true;render(L"showcaseDark",1.f);
        frame={0,0,1304,862};render(L"wide",1.f);frame=studioSize;
        canvas.dark=false;
        desk.cursorPanel=true;render(L"pointer",1.5f);render(L"pointer100",1.f);desk.cursorPanel=false;
        if(fs::exists(art/L"sample.png") && fs::exists(art/L"pointer.png")){
            auto& e=desk.data.edits;
            e.shots.clear();e.halo=false;desk.selected=-1;desk.reviewPanel=true;
            e.cursor.pulse=false;
            render(L"review",1.5f);render(L"review100",1.f);localized(L"review");render(L"review125",1.25f);
            render(L"review175",1.75f);render(L"review200",2.f);
            frame={0,0,1144,780};render(L"editing",1.f);
            press({968,31});release({968,31});render(L"studioMore",1.f);hideMenu();cursor={-100,-100};frame=studioSize;
            canvas.dark=true;render(L"reviewDark",1.f);
            frame={0,0,1256,836};render(L"reviewWide",1);
            clipFps=120;showRates();render(L"rateStudio",1);closeRates(false);clipFps=0;
            cursor={567,675};render(L"guide",1);cursor={-100,-100};
            toggleCinema();render(L"cinema",1);cursor={1093,791};render(L"cinemaGuide",1);cursor={-100,-100};toggleCinema();
            frame=studioSize;canvas.dark=false;
            openPointer(art/L"pointer.png");artName=L"琥珀指针.png";
            render(L"importCursor",1.25f);render(L"importCursor100",1);frame={0,0,1224,814};canvas.dark=true;render(L"cursorWide",1);canvas.dark=false;frame=studioSize;
            commitPointer();toast.clear();e.cursor.pulse=true;
            openDecor();importBackdrop(art/L"sample.png",L"潮汐");
            decor.choice.video=81;decor.choice.zoom=126;decor.choice.radius=30;
            render(L"studioBackdrop",1.25f);render(L"studioBackdrop100",1);frame={0,0,1264,820};canvas.dark=true;render(L"layoutWide",1);canvas.dark=false;frame=studioSize;
            finishDecor(true);toast.clear();
            desk.dirty=false;
            render(L"combined",1.25f);canvas.dark=true;render(L"combinedDark",1.25f);canvas.dark=false;
        }
        enter(Page::Result);render(L"demoResult");
    }
    enter(Page::Countdown);counter=3;frame={0,0,252,77};render(L"countdown");
    enter(Page::Recording);
    opt.loopback=true;opt.mic=false;frame=recordingBar();
    control.ready=true;control.elapsed=65*sec;control.level=.5f;
    render(L"bar");render(L"bar100",1);
    cursor={frame.w-64,27};hover=hit(cursor);bubble=true;render(L"barHint",1);
    cursor={-100,-100};hover=-1;bubble=false;
    canvas.dark=true;render(L"barDark");control.pause=true;render(L"barPause");control.pause=false;canvas.dark=false;
    opt.loopback=false;frame=recordingBar();render(L"barQuiet",1);
    opt.mic=true;frame=recordingBar();render(L"barMic",1);
    sketch.editing=true;frame=recordingBar();render(L"barPen");render(L"barPen100",1);
    for(int id=1;id<=i18n::count;++id){
        i18n::use(id);
        render((wstring(i18n::language().tag)+L"-pen").c_str(),1);
    }
    i18n::use(1);
    control.board=BoardSession::WhiteOnly;sketch.white=true;sketch.tool=Nib::Marker;
    enter(Page::BoardDesk);render(L"boardDesk");render(L"boardDesk100",1);
    for(int id=1;id<=i18n::count;++id){
        i18n::use(id);
        render((wstring(i18n::language().tag)+L"-board").c_str(),1);
    }
    i18n::use(1);
    // This STA snapshot only needs a page label. Real PDF rendering uses
    // the app's background reader in the separate display test.
    struct SampleBook final:BoardBook {
        Image render(int,Dims) const override {return {};}
    };
    auto sample=std::make_shared<SampleBook>();
    sample->name=L"练习 02.pdf";sample->count=2;
    materials={{},{sample,0},{sample,1}};
    sketch.page=1;render(L"materials",1);materials.clear();sketch.page=0;
    enter(Page::Recording);canvas.dark=true;render(L"barBoard");render(L"barBoard100",1);
    sketch.folded=true;frame=recordingBar();render(L"barFolded");
    control.board=BoardSession::WithScreen;sketch.folded=false;frame=recordingBar();render(L"barSwitch");
    sketch.reset();control.reset();canvas.dark=false;
    keys.fill(false);
    DestroyWindow(hwnd);
    if(!invalidChrome.empty())fail(L"控件主题颜色不匹配  "+invalidChrome);
}
#endif
} // namespace qf
