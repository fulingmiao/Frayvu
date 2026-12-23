#include "ui.hpp"
namespace qf {
namespace {
constexpr auto transparentKey=RGB(255,0,255);
struct Selector {
    vector<Target> screens;
    RECT desktop{};
    POINT from{},to{};
    bool down{},done{},tooSmall{};
    std::optional<Target> selected;
    Target active;
    HDC memory{};
    HBITMAP image{};
    HGDIOBJ old{};
    ~Selector() {
        if (memory) {
            if(old) SelectObject(memory,old);
            if(image) DeleteObject(image);
            DeleteDC(memory);
        }
    }
    RECT bounds() const {
        return {std::min(from.x,to.x),std::min(from.y,to.y),std::max(from.x,to.x),std::max(from.y,to.y)};
    }
    Target under(POINT p) const {
        for(auto& t:screens) if (PtInRect(&t.screen,p)) return t;
        return screens.front();
    }
    void adjust(POINT p) {
        if (!down) {active=under(p);to=p;return;}
        auto r=active.screen;
        p.x=std::clamp(p.x,r.left,r.right); p.y=std::clamp(p.y,r.top,r.bottom);
        LONG dx=abs(p.x-from.x),dy=abs(p.y-from.y);
        if (GetKeyState(VK_SHIFT)&0x8000) {
            LONG k=std::min(dx/16,dy/9);
            dx=k*16;dy=k*9;
        } else {dx&=~1;dy&=~1;}
        to={from.x+(p.x<from.x?-dx:dx),from.y+(p.y<from.y?-dy:dy)};
    }
    void paint(HWND hwnd) {
        PAINTSTRUCT ps{};
        HDC dc=BeginPaint(hwnd,&ps);
        RECT r{}; GetClientRect(hwnd,&r);
        if (!memory) {
            memory=CreateCompatibleDC(dc);
            image=CreateCompatibleBitmap(dc,width(r),height(r));
            old=SelectObject(memory,image);
        }
        auto scale=[&](int a){return MulDiv(a,int(GetDpiForWindow(hwnd)),96);};
        auto brush=[&](RECT area,COLORREF color) {
            SetDCBrushColor(memory,color);
            FillRect(memory,&area,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        };
        brush(r,RGB(12,12,12));
        auto draw=[&](RECT area,const wstring& label,int sz,UINT flags) {
            HFONT font=CreateFontW(-scale(sz),0,0,0,FW_SEMIBOLD,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,i18n::language().face);
            auto prev=SelectObject(memory,font);
            SetBkMode(memory,TRANSPARENT); SetTextColor(memory,RGB(255,255,255));
            DrawTextW(memory,label.c_str(),-1,&area,flags|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
            SelectObject(memory,prev); DeleteObject(font);
        };
        if (down) {
            RECT cut=bounds();
            OffsetRect(&cut,-desktop.left,-desktop.top);
            RECT outline=cut;
            InflateRect(&outline,scale(2),scale(2));
            RECT edge=outline;
            InflateRect(&edge,scale(1),scale(1));
            brush(edge,RGB(0,0,0));
            brush(outline,RGB(255,255,255));
            brush(cut,transparentKey);
            LONG w=scale(191),h=scale(36);
            LONG left=std::clamp(cut.left,0L,std::max(0L,r.right-w));
            LONG top=cut.top>h+scale(8)?cut.top-h-scale(7):cut.bottom+scale(7);
            if (top+h>r.bottom) top=std::max(0L,r.bottom-h);
            RECT badge{left,top,left+w,top+h};
            brush(badge,RGB(0,0,0));
            draw(badge,dimsText(sizeOf(cut)),15,DT_CENTER);
        } else {
            auto s=active.screen;
            OffsetRect(&s,-desktop.left,-desktop.top);
            LONG x=(s.left+s.right)/2,y=(s.top+s.bottom)/2;
            const LONG nx=std::min<LONG>(scale(i18n::current()<=2?260:347),std::max(1L,(s.right-s.left)/2-scale(8)));
            const int ny=scale(57);
            RECT box{x-nx,y-ny,x+nx,y+ny};
            brush(box,RGB(0,0,0));
            draw({box.left,y-scale(41),box.right,y+scale(4)},tooSmall?tr(L"区域过小，请重新选择"):tr(L"按住鼠标拖选录制区域"),21,DT_CENTER);
            draw({box.left,y+scale(6),box.right,y+scale(41)},tr(L"松开确认     ·     Shift 固定 16:9     ·     Esc 或右键取消"),14,DT_CENTER);
        }
        BitBlt(dc,0,0,width(r),height(r),memory,0,0,SRCCOPY);
        EndPaint(hwnd,&ps);
    }
    static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM wp,LPARAM lp) {
        auto* s=reinterpret_cast<Selector*>(GetWindowLongPtrW(h,GWLP_USERDATA));
        if (m==WM_NCCREATE) {
            s=static_cast<Selector*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(s));
        }
        if (!s) return DefWindowProcW(h,m,wp,lp);
        POINT pt{GET_X_LPARAM(lp)+s->desktop.left,GET_Y_LPARAM(lp)+s->desktop.top};
        switch (m) {
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:s->paint(h);return 0;
        case WM_RBUTTONDOWN:case WM_CLOSE:case WM_DISPLAYCHANGE:s->done=true;return 0;
        case WM_ACTIVATE:if (LOWORD(wp)==WA_INACTIVE) s->done=true;break;
        case WM_KEYDOWN:if (wp==VK_ESCAPE) s->done=true;return 0;
        case WM_LBUTTONDOWN:
            s->from=s->to=pt; s->active=s->under(pt);s->down=true;
            SetCapture(h);InvalidateRect(h,nullptr,FALSE);return 0;
        case WM_MOUSEMOVE: {
            HMONITOR prev=s->active.monitor;
            s->adjust(pt);
            if (s->down || prev!=s->active.monitor) InvalidateRect(h,nullptr,FALSE);
            return 0;
        }
        case WM_LBUTTONUP:
            if (s->down) {
                s->adjust(pt);
                s->down=false; ReleaseCapture();
                auto b=s->bounds();
                if (width(b)>=64 && height(b)>=64) {
                    s->active.mode=Mode::Area;s->active.area=b;
                    s->selected=s->active;s->done=true;
                } else {s->tooSmall=true;InvalidateRect(h,nullptr,FALSE);}
            }
            return 0;
        }
        return DefWindowProcW(h,m,wp,lp);
    }
};
}
std::optional<Target> pickArea(HWND parent,HINSTANCE instance) {
    Selector s;
    s.screens=displays();
    if(s.screens.empty()) return {};
    POINT pt{};GetCursorPos(&pt);s.active=s.under(pt);
    int x=GetSystemMetrics(SM_XVIRTUALSCREEN),y=GetSystemMetrics(SM_YVIRTUALSCREEN);
    int w=GetSystemMetrics(SM_CXVIRTUALSCREEN),h=GetSystemMetrics(SM_CYVIRTUALSCREEN);
    s.desktop={x,y,x+w,y+h};
    WNDCLASSW cls{};
    cls.hCursor=LoadCursorW(nullptr,IDC_CROSS); cls.lpfnWndProc=Selector::proc;
    cls.hInstance=instance; cls.lpszClassName=L"QingFrame.Selector";
    RegisterClassW(&cls);
    HWND overlay=CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW|WS_EX_LAYERED,cls.lpszClassName,tr(L"框选录制区域"),
        WS_POPUP,x,y,w,h,parent,nullptr,instance,&s);
    if(!overlay) fail(tr(L"无法打开区域选择器。"));
    SetLayeredWindowAttributes(overlay,transparentKey,176,LWA_COLORKEY|LWA_ALPHA);
    ShowWindow(overlay,SW_SHOW);
    SetForegroundWindow(overlay);
    MSG msg{};
    while(!s.done && GetMessageW(&msg,nullptr,0,0)>0) {TranslateMessage(&msg); DispatchMessageW(&msg);}
    if (msg.message==WM_QUIT) PostQuitMessage(int(msg.wParam));
    if (GetCapture()==overlay) ReleaseCapture();
    DestroyWindow(overlay);
    return s.selected;
}
} // namespace qf
