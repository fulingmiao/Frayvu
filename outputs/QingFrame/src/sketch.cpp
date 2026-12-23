#include "ui.hpp"
#include "raster.hpp"

namespace qf {
namespace {
constexpr wchar_t sketchClass[]=L"QingFrame.SketchSurface.1";
constexpr UINT_PTR flushTimer=1;
RECT panelBounds(const Target& t) {
    if(t.mode!=Mode::Window)return t.mode==Mode::Area?t.area:t.screen;
    RECT r{};
    if(IsIconic(t.window) || !IsWindowVisible(t.window))return {};
    if(FAILED(DwmGetWindowAttribute(t.window,DWMWA_EXTENDED_FRAME_BOUNDS,&r,sizeof r)))
        GetWindowRect(t.window,&r);
    return r;
}
}
struct Sketch::Surface {
    App& app;
    Sketch& pen;
    InkFeed& feed;
    HWND window{};
    HDC dc{};
    HGDIOBJ original{};
    HBITMAP dib{};
    uint32_t* bits{};
    RECT area{},pending{};
    paint::Sheet sheets[2];
    struct History { paint::Sheet ink; bool changed{}; };
    std::map<int,History> notes;
    vector<uint32_t> paper;
    Dims mounted{};
    paint::Raster raster;
    paint::Stroke current;
    Tick lastPush{};
    bool pressed{},timer{},excluded{},nativeVisible{};

    explicit Surface(App& a):app(a),pen(a.sketch),feed(a.control.ink){}
    ~Surface() {
        dropPreview();
        if(window) {
            SetWindowLongPtrW(window,GWLP_USERDATA,0);
            DestroyWindow(window);
        }
        freeBitmap();
        if(dc)DeleteDC(dc);
    }
    void freeBitmap() {
        if(dib) {
            SelectObject(dc,original);
            DeleteObject(dib);
            original=nullptr;dib=nullptr;bits=nullptr;
        }
    }
    paint::Sheet& sheet(){return sheets[pen.white?1:0];}
    void create() {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.hInstance=app.instance;wc.lpfnWndProc=proc;
        wc.lpszClassName=sketchClass;wc.hCursor=LoadCursorW(nullptr,IDC_CROSS);
        if(!RegisterClassExW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
            fail(tr(L"无法初始化画笔窗口"));
        dc=CreateCompatibleDC(nullptr);
        if(!dc)fail(tr(L"无法创建画布"));
        // A separate top-level window stays below the controls. The recorder
        // receives the raster, never the toolbar or the desktop overlay.
        window=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE,sketchClass,tr(L"WinkNya 标注"),
            WS_POPUP,0,0,1,1,nullptr,nullptr,app.instance,this);
        if(!window)fail(tr(L"无法打开标注层"));
        auto corner=DWMWCP_DONOTROUND;
        DwmSetWindowAttribute(window,DWMWA_WINDOW_CORNER_PREFERENCE,&corner,sizeof corner);
        if(app.control.board==BoardSession::WhiteOnly)return;
        excluded=SetWindowDisplayAffinity(window,WDA_EXCLUDEFROMCAPTURE)!=FALSE;
        if(app.recordingTarget().mode!=Mode::Window && (!excluded || !app.screenGuard))
            fail(app.inBoard()?tr(L"无法隐藏标注工具，请改用仅录白板"):tr(L"无法隐藏标注工具，请改用窗口录制"));
    }
    void size(RECT r) {
        int w=width(r),h=height(r);
        if(w<2 || h<2 || int64_t(w)*h>36'000'000)fail(tr(L"画布尺寸不可用，请缩小录制范围"));
        const bool resize=!dib || w!=width(area) || h!=height(area);
        if(resize) {
            BITMAPINFO bi{};
            bi.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
            void* ptr{};
            HBITMAP fresh=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&ptr,nullptr,0);
            if(!fresh)fail(tr(L"画布内存不足，请缩小录制范围"));
            freeBitmap();
            dib=fresh;bits=static_cast<uint32_t*>(ptr);
            original=SelectObject(dc,dib);
            if(!original)fail(tr(L"无法准备画布"));
        }
        area=r;
        if(pen.white && !paper.empty() && (mounted.w!=w || mounted.h!=h)) {
            // A monitor can be resized while a draft is open. Keep the same
            // coordinate system as the retained ink, including its margins.
            vector<uint32_t> scaled(size_t(w)*h);
            for(int y=0;y<h;++y)for(int x=0;x<w;++x)
                scaled[y*w+x]=paper[size_t(y)*mounted.h/h*mounted.w+size_t(x)*mounted.w/w];
            paper.swap(scaled);mounted={w,h};
        }
        raster.attach(bits,{w,h},pen.white,paper.empty()?nullptr:paper.data());
        raster.repaint(sheet());
        pending={0,0,w,h};
    }
    void stage() {
        RECT r=raster.takeChanges();
        if(!IsRectEmpty(&r))UnionRect(&pending,&pending,&r);
    }
    void publish(bool visible) {
        std::lock_guard lock(feed.guard);
        int w=width(area),h=height(area);
        if(!visible) {
            feed.visible=feed.white=false;feed.size={};feed.dirty={};
            vector<uint32_t>().swap(feed.pixels);
        } else {
            if(feed.size.w!=w || feed.size.h!=h) {
                feed.pixels.resize(size_t(w)*h);feed.size={w,h};
                feed.dirty={};pending={0,0,w,h};
            }
            for(int y=pending.top;y<pending.bottom;++y) {
                auto offset=size_t(y)*w+pending.left;
                auto* src=bits+offset;
                auto* dst=feed.pixels.data()+offset;
                if(pen.white)std::copy_n(src,width(pending),dst);
                else for(int x=0;x<width(pending);++x)dst[x]=src[x]==paint::hitPixel?0:src[x];
            }
            feed.visible=true;feed.white=pen.white;
        }
        feed.drawing=pen.editing;
        feed.publish(visible?pending:RECT{});
    }
    void flush(bool force=false) {
        stage();
        if(!bits || IsRectEmpty(&pending))return;
        // Present at most once per short batch of input, with an immediate
        // final update when the button is released or the page changes.
        if(!force && clockNow()-lastPush<12*ms) {
            if(!timer)timer=SetTimer(window,flushTimer,12,nullptr)!=0;
            if(timer)return;
        }
        if(timer){KillTimer(window,flushTimer);timer=false;}
        POINT dst{area.left,area.top},from{};
        SIZE wh{width(area),height(area)};
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        UPDATELAYEREDWINDOWINFO info{sizeof(info),nullptr,&dst,&wh,dc,&from,0,&blend,ULW_ALPHA,&pending};
        if(!UpdateLayeredWindowIndirect(window,&info) &&
           !UpdateLayeredWindow(window,nullptr,&dst,&wh,dc,&from,0,&blend,ULW_ALPHA))
            fail(tr(L"画布暂时不可用，已暂停录制"));
        publish(pen.white || pressed || sheet().hasInk());
        pending={};lastPush=clockNow();
    }
    void show(bool on) {
#ifdef QF_TEST
        // Real interactive overlay tests opt in on a private desktop. The WGC
        // fixture uses an off-screen surface and must not block user input.
        on=on && app.showTestSurface;
#endif
        if(nativeVisible==on)return;
        if(on) {
            // Placing the surface behind a non-topmost home window would
            // demote it. Keep the controls and canvas in the same Z band.
            constexpr UINT flags=SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE;
            if(!SetWindowPos(app.hwnd,HWND_TOPMOST,0,0,0,0,flags) ||
               !SetWindowPos(window,app.hwnd,0,0,0,0,flags|SWP_SHOWWINDOW))
                fail(tr(L"无法显示画布，请重新打开。"));
        } else ShowWindow(window,SW_HIDE);
        nativeVisible=on;
    }
    void change(bool editing,bool white) {
        finishStroke();
        auto r=panelBounds(app.recordingTarget());
        if(IsRectEmpty(&r)) {
            if(editing)fail(tr(L"请先还原录制窗口"));
            r=area;
        }
        bool unchanged=bits && pen.white==white && EqualRect(&area,&r);
        pen.editing=editing;pen.white=white;
        auto style=GetWindowLongPtrW(window,GWL_EXSTYLE);
        constexpr LONG_PTR pass=WS_EX_TRANSPARENT;
        SetWindowLongPtrW(window,GWL_EXSTYLE,editing?style&~pass:style|pass);
        if(!editing && !sheet().hasInk()) {
            show(false);
            pending={};publish(false);freeBitmap();return;
        }
        if(unchanged) {
            // Keep the session's raster and GPU texture when just unlocking
            // the mouse on a marked screen. No page replay or upload needed.
            feed.drawing=editing;
        } else {
            size(r);flush(true);
        }
        sync();
    }
    void sync() {
        if(app.control.finish || app.control.saving || !bits) {show(false);return;}
        auto r=panelBounds(app.recordingTarget());
        if(IsRectEmpty(&r)) {finishStroke();show(false);return;}
        if(width(r)!=width(area) || height(r)!=height(area)) {
            finishStroke();size(r);flush(true);
        } else if(r.left!=area.left || r.top!=area.top) {
            area=r;
            SetWindowPos(window,nullptr,area.left,area.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
        }
        if(app.recordingTarget().mode==Mode::Window) {
            auto fg=GetForegroundWindow();
            if(fg && fg!=app.hwnd && fg!=window && GetAncestor(fg,GA_ROOTOWNER)!=GetAncestor(app.recordingTarget().window,GA_ROOTOWNER)) {
                show(false);return;
            }
        }
        show(true);
    }
    // Preview the actual diameter at the display DPI. Only Windows draws
    // the cursor. It never enters the raster used by the video encoder.
    HCURSOR preview{};
    int oldDiameter{},oldTint=-1;
    bool oldErase{};
    float diameter() const {
        static constexpr float penWidth[]{3,6,11},markerWidth[]{12,24,40},eraserWidth[]{16,34,58};
        return (pen.tool==Nib::Marker?markerWidth:pen.tool==Nib::Eraser?eraserWidth:penWidth)[pen.weight]*GetDpiForWindow(window)/96.f;
    }
    void dropPreview() {
        if(!preview)return;
        if(GetCursor()==preview)SetCursor(LoadCursorW(nullptr,IDC_ARROW));
        DestroyCursor(preview);preview=nullptr;
    }
    HCURSOR pointer() {
        if(pen.tool!=Nib::Pen && pen.tool!=Nib::Marker && pen.tool!=Nib::Eraser)
            return LoadCursorW(nullptr,IDC_CROSS);
        bool erase=pen.tool==Nib::Eraser;
        int d=int(std::clamp(std::lround(diameter()),2L,224L));
        int tint=pen.color();
        if(preview && d==oldDiameter && erase==oldErase && tint==oldTint)return preview;
        dropPreview();
        oldDiameter=d;oldTint=tint;oldErase=erase;
        const int side=(d+15)&~7,mid=side/2;
        BITMAPINFO bi{};
        bi.bmiHeader={sizeof(BITMAPINFOHEADER),side,-side,1,32,BI_RGB};
        void* ptr{};
        auto bmp=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&ptr,nullptr,0);
        auto mask=CreateBitmap(side,side,1,1,nullptr);
        Finally cleanup([&]{if(mask)DeleteObject(mask);if(bmp)DeleteObject(bmp);});
        if(!bmp || !mask)return LoadCursorW(nullptr,IDC_CROSS);
        for(int y=0;y<side;++y)for(int x=0;x<side;++x) {
            float dist=std::sqrt(float((x-mid)*(x-mid)+(y-mid)*(y-mid)));
            float rim=dist-.5f*d;
            uint32_t pixel=0;
            if(rim<=0 && !erase) {
                auto color=swatches[tint];
                bool center=d<12 || dist<2.4f;
                pixel=center?(0xff000000u|color):(0x40000000u|((color&0xfcfcfcu)>>2));
            }
            if(rim>=-.2f && rim<.95f)pixel=0xffffffffu;
            if(rim>=.95f && rim<2.1f)pixel=0xff182b39u;
            static_cast<uint32_t*>(ptr)[y*side+x]=pixel;
        }
        ICONINFO info{FALSE,DWORD(mid),DWORD(mid),mask,bmp};
        preview=CreateIconIndirect(&info);
        return preview?preview:LoadCursorW(nullptr,IDC_CROSS);
    }
    void startStroke(int x,int y,bool shift) {
        if(!pen.editing || !bits || !app.control.ready || app.control.finish || app.control.saving || app.control.hiddenTarget)return;
        finishStroke();
        if(pen.tool==Nib::Eraser && !sheet().hasInk())return;
        current={};current.nib=pen.tool;current.color=swatches[pen.color()];
        current.width=diameter()/std::min(width(area),height(area));
        current.straight=shift && (pen.tool==Nib::Pen || pen.tool==Nib::Marker);
        pressed=true;
        raster.add(current,x,y,shift);
#ifdef QF_TEST
        if(app.showTestSurface)
#endif
            SetCapture(window);
        flush(true);
    }
    void moveStroke(int x,int y,bool shift) {
        if(!pressed)return;
        raster.add(current,x,y,shift);
        if(current.path.size()>=30000) {
            auto p=current.path.back();
            paint::Stroke rest{current.nib,current.color,current.width,{p}};
            raster.commit(sheet(),std::move(current));current=std::move(rest);
        }
        flush();
    }
    void finishStroke() {
        if(!pressed)return;
        pressed=false;
        if(GetCapture()==window)ReleaseCapture();
        raster.commit(sheet(),std::move(current));
        current={};pen.modified=true;flush(true);app.redraw();
    }
    void fault() {
        pressed=false;
        if(GetCapture()==window)ReleaseCapture();
        if(timer){KillTimer(window,flushTimer);timer=false;}
        show(false);
        if(app.page==Page::BoardDesk)app.tell(tr(L"画布不可用，请保存板书"));
        else if(app.inBoard())app.boardInterrupted(tr(L"画布不可用，录制已结束。"));
        else {
            app.control.pause=true;
            app.tell(tr(L"画布不可用，录制已暂停。请退出画笔后重试"));
        }
    }
    static LRESULT CALLBACK proc(HWND win,UINT msg,WPARAM wp,LPARAM lp) {
        auto p=reinterpret_cast<Surface*>(GetWindowLongPtrW(win,GWLP_USERDATA));
        if(msg==WM_NCCREATE) {
            p=static_cast<Surface*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(win,GWLP_USERDATA,LONG_PTR(p));
        }
        if(!p)return DefWindowProcW(win,msg,wp,lp);
        const int x=GET_X_LPARAM(lp),y=GET_Y_LPARAM(lp);
        bool shift=(wp&MK_SHIFT)!=0;
        try {
            switch(msg) {
            case WM_SETCURSOR:
                if(p->pen.editing && LOWORD(lp)==HTCLIENT){SetCursor(p->pointer());return TRUE;}
                break;
            case WM_MOUSEACTIVATE:
                if(p->pen.editing)SetForegroundWindow(p->app.hwnd);
                return MA_NOACTIVATE;
            case WM_NCHITTEST:return p->pen.editing?HTCLIENT:HTTRANSPARENT;
            case WM_LBUTTONDOWN:p->startStroke(x,y,shift);return 0;
            case WM_MOUSEMOVE:if(p->pressed)p->moveStroke(x,y,shift);return 0;
            case WM_LBUTTONUP:p->moveStroke(x,y,shift);p->finishStroke();return 0;
            case WM_CAPTURECHANGED:case WM_CANCELMODE:p->finishStroke();return 0;
            case WM_RBUTTONDOWN:
                if(p->app.control.ready && !p->app.control.finish && !p->app.control.saving)p->pen.undo();
                return 0;
            case WM_KEYDOWN:if(!(lp&(1LL<<30)))p->app.onKey(int(wp));return 0;
            case WM_CLOSE:PostMessageW(p->app.hwnd,WM_KEYDOWN,VK_ESCAPE,0);return 0;
            case WM_TIMER:if(wp==flushTimer) {KillTimer(win,flushTimer);p->timer=false;p->flush(true);}return 0;
            case WM_ERASEBKGND:return 1;
            }
        } catch (...) {p->fault();return 0;}
        return DefWindowProcW(win,msg,wp,lp);
    }
};

Sketch::Sketch()=default;
Sketch::~Sketch()=default;
HWND Sketch::window() const {return surface?surface->window:nullptr;}
void Sketch::begin(App& app,bool board) {
    if(!surface) {
        auto layer=std::make_unique<Surface>(app);
        layer->create();
        surface=std::move(layer);
    }
    if(board && tone==7)tone=6;
    if(board && markerTone==7)markerTone=2;
    surface->change(true,board);
}
void Sketch::leave() {
    if(surface && editing)surface->change(false,false);
    folded=false;
}
void Sketch::sync() {
    if(surface)surface->sync();
}
void Sketch::reset() {
    surface.reset();
    editing=false;white=false;folded=false;modified=false;page=0;
    tool=Nib::Pen;tone=0;weight=1;markerTone=2;
}
bool Sketch::canUndo() const {return surface && surface->sheet().head>0;}
bool Sketch::canRedo() const {return surface && surface->sheet().head<surface->sheet().strokes.size();}
bool Sketch::hasInk() const {return surface && surface->sheet().hasInk();}
void Sketch::undo(bool redo) {
    if(!editing || !surface)return;
    surface->finishStroke();
    if(redo?!canRedo():!canUndo())return;
    auto& s=surface->sheet();
    if(redo)++s.head;else --s.head;
    modified=true;surface->raster.repaint(s);surface->flush(true);
    surface->app.redraw();
}
void Sketch::clear() {
    if(!editing || !surface)return;
    surface->finishStroke();
    if(!hasInk())return;
    modified=true;surface->raster.commit(surface->sheet(),{Nib::Clear});
    surface->flush(true);surface->app.redraw();
}

int Sketch::otherChanges() const {
    int n=0;
    if(surface)for(auto& [_,s]:surface->notes)if(s.changed && s.ink.hasInk())++n;
    return n;
}
void Sketch::displayPage(int index,Image picture) {
    if(!surface || !white || !surface->bits)fail(tr(L"白板尚未准备好"));
    auto& s=*surface;
    Dims size=sizeOf(s.area);
    auto mounted=mountPage(picture,size);
    s.finishStroke();
    // Do not swap the visible document until decoding and allocation succeed.
    if(page!=index) {
        if(s.sheet().head || !s.sheet().strokes.empty() || !s.sheet().base.empty())
            s.notes[page]={std::move(s.sheet()),modified};
        s.sheet()={};modified=false;
        if(auto it=s.notes.find(index);it!=s.notes.end()) {
            s.sheet()=std::move(it->second.ink);modified=it->second.changed;
            s.notes.erase(it);
        }
        page=index;
    } else {
        s.sheet()={};modified=false;
    }
    s.paper.swap(mounted);s.mounted=size;
    s.raster.attach(s.bits,size,true,s.paper.empty()?nullptr:s.paper.data());
    s.raster.repaint(s.sheet());s.flush(true);
    s.app.redraw();
}
Image Sketch::snapshot() {
    if(!surface || !white || !surface->bits)fail(tr(L"画布尚未准备好"));
    surface->finishStroke();surface->flush(true);
    auto [w,h]=sizeOf(surface->area);
    const auto* bytes=reinterpret_cast<const BYTE*>(surface->bits);
    return {w,h,vector<BYTE>(bytes,bytes+size_t(w)*h*4)};
}

void App::sizeBar() {
    if((page!=Page::Recording && page!=Page::BoardDesk) || !IsWindowVisible(hwnd))return;
    RECT now{};GetWindowRect(hwnd,&now);
    MONITORINFO mi{sizeof(mi)};
    if(!GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&mi))return;
    RECT r=mi.rcWork;
    frame=recordingBar();
    dpi=std::min({float(GetDpiForWindow(hwnd)),std::floor((width(r)-8)*96.f/frame.w),std::floor((height(r)-8)*96.f/frame.h)});
    scale=dpi/96;
    int w=std::lround(frame.w*scale),h=std::lround(frame.h*scale);
    LONG x=std::clamp(now.left,r.left,std::max(r.left,r.right-w));
    LONG y=std::clamp(now.top,r.top,std::max(r.top,r.bottom-h));
    resetHits();
    SetWindowPos(hwnd,HWND_TOPMOST,x,y,w,h,SWP_NOACTIVATE);redraw();
}
void App::sketchMode(bool edit,bool white) {
    if(page!=Page::Recording || shooting || control.finish || control.saving || !control.ready)return;
    if(white && (!edit || !canSwitch()))return;
    if(reading)cancelRead();
    if(!white && (control.board==BoardSession::WhiteOnly || (sketch.white && !edit)))return;
    if(edit && control.hiddenTarget){tell(tr(L"请先还原录制窗口"));return;}
    if(edit && !IsWindowVisible(hwnd))showBar();
    if(edit && !IsWindowVisible(hwnd))return;
    try {
        if(edit)sketch.begin(*this,white);
        else sketch.leave();
    } catch (...) {
        if(inBoard()){boardInterrupted(tr(L"切换画布失败，录制已结束。"));return;}
        auto reason=describe();
        if(sketch.editing)control.pause=true;
        sketch.reset();
        control.ink.dismiss();
        tell(reason);
    }
    sizeBar();
}
bool App::sketchKey(int k) {
    if(page!=Page::Recording && page!=Page::BoardDesk)return false;
    if(page==Page::Recording && (!control.ready || control.saving || control.finish))return false;
    bool ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
    if(reading && k==VK_ESCAPE){cancelRead();return true;}
    if(k=='W' && !ctrl && canSwitch()){sketchMode(true,!sketch.white);return true;}
    if(!sketch.editing)return false;
    if(k==VK_ESCAPE) {
        if(page==Page::BoardDesk)leaveBoard();
        else if(sketch.white)hideBar();
        else sketchMode(false);
        return true;
    }
    if(ctrl) {
        if(k=='Z' || k=='Y')sketch.undo(k=='Y' || (GetKeyState(VK_SHIFT)&0x8000));
        if(k=='S' && page==Page::BoardDesk)boardFile();
        if(k=='O' && page==Page::BoardDesk)importBoard();
        return true;
    }
    if(sheetVisible() && (k==VK_PRIOR || k==VK_LEFT || k==VK_NEXT || k==VK_RIGHT)){
        movePage(k==VK_LEFT || k==VK_PRIOR?-1:1);return true;
    }
    if(k==VK_DELETE){sketch.clear();return true;}
    if(k=='H'){sketch.folded=!sketch.folded;sizeBar();return true;}
    constexpr char keysByTool[]="PMAROE";
    for(int i=0;i<6;++i)if(k==keysByTool[i]) {
        sketch.tool=Nib(i);redraw();return true;
    }
    return false;
}
} // namespace qf
