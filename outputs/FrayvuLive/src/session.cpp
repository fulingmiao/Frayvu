#include "session.hpp"
#include "gpu.hpp"
#include "cadence.hpp"
#include <dcomp.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>

namespace live {
namespace {
namespace wc=winrt::Windows::Graphics::Capture;
namespace dx=winrt::Windows::Graphics::DirectX;
using Bridge=dx::Direct3D11::IDirect3DDevice;
constexpr auto captureFormat=dx::DirectXPixelFormat::B8G8R8A8UIntNormalized;
LRESULT CALLBACK sinkProc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    switch(msg) {
    case WM_NCHITTEST:return HTTRANSPARENT;
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
    case WM_ERASEBKGND:return 1;
    case WM_CLOSE:return 0;
    }
    return DefWindowProcW(h,msg,w,l);
}
RECT client(HWND h) {
    RECT r{};if(!GetClientRect(h,&r))return {};
    POINT p{0,0};if(!ClientToScreen(h,&p))return {};
    OffsetRect(&r,p.x,p.y);return r;
}
}
bool foreground(WindowRef ref){
    HWND h=GetForegroundWindow();
    return ref.alive() && (h==ref.hwnd || (h && GetAncestor(h,GA_ROOT)==ref.hwnd));
}
bool isTarget(WindowRef ref,bool allowSelf){
    auto h=ref.hwnd;
    if(!ref.alive() || (!allowSelf && ref.pid==GetCurrentProcessId()) || !IsWindowVisible(h) ||
       IsIconic(h) || h==GetDesktopWindow() || h==GetShellWindow() || GetAncestor(h,GA_ROOT)!=h)return false;
    if(GetWindowLongPtrW(h,GWL_EXSTYLE)&(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW))return false;
    DWORD cloaked=0;
    DwmGetWindowAttribute(h,DWMWA_CLOAKED,&cloaked,sizeof cloaked);
    if(cloaked)return false;
    wchar_t name[128]{}; GetClassNameW(h,name,int(std::size(name)));
    for(auto c:{L"Progman",L"WorkerW",L"Shell_TrayWnd",L"Shell_SecondaryTrayWnd",
                L"Windows.UI.Core.CoreWindow",L"#32768",L"tooltips_class32",appClass,surfaceClass})
        if(_wcsicmp(c,name)==0)return false;
    RECT r=client(h);
    return Size{width(r),height(r)}.valid();
}
wstring windowTitle(WindowRef ref){
    wchar_t title[320]{};
    if(!ref.alive())return {};
    GetWindowTextW(ref.hwnd,title,int(std::size(title)));
    if(!*title)GetClassNameW(ref.hwnd,title,int(std::size(title)));
    wstring s(title);
    for(auto& c:s)if(c<32)c=' ';
    return s;
}
double refreshRate(HMONITOR monitor){
    MONITORINFOEXW mi{};mi.cbSize=sizeof mi;
    DEVMODEW dm{};dm.dmSize=sizeof dm;
    if(monitor && GetMonitorInfoW(monitor,&mi) && EnumDisplaySettingsW(mi.szDevice,ENUM_CURRENT_SETTINGS,&dm)
       && dm.dmDisplayFrequency>=20 && dm.dmDisplayFrequency<=1000)return dm.dmDisplayFrequency;
    DWM_TIMING_INFO timing{};timing.cbSize=sizeof timing;
    if(SUCCEEDED(DwmGetCompositionTimingInfo(nullptr,&timing)) && timing.rateRefresh.uiDenominator)
        return std::clamp(double(timing.rateRefresh.uiNumerator)/timing.rateRefresh.uiDenominator,20.,1000.);
    return 60.;
}
WindowGeometry geometry(HWND h,Size actual){
    WindowGeometry result{};
    RECT full{},ext{},content=client(h);
    if(!actual.valid() || !GetWindowRect(h,&full) || !width(content) || !height(content))return {};
    if(FAILED(DwmGetWindowAttribute(h,DWMWA_EXTENDED_FRAME_BOUNDS,&ext,sizeof(ext))))ext=full;
    // WGC reports the visible frame on modern Windows. Some borderless and
    // older windows include invisible resize padding, or only the client.
    auto discrepancy=[&](RECT r){return abs(width(r)-actual.w)+abs(height(r)-actual.h);};
    RECT best=ext;
    for(auto bounds:{full,content})if(discrepancy(bounds)<discrepancy(best))best=bounds;
    if(discrepancy(best)>6)return {};
    RECT clip{};
    if(!IntersectRect(&clip,&content,&best))return {};
    result.target=clip;
    OffsetRect(&clip,-best.left,-best.top);
    clip.right=std::min(clip.right,LONG(actual.w));clip.bottom=std::min(clip.bottom,LONG(actual.h));
    result.sample=clip;
    result.target.right=result.target.left+width(clip);result.target.bottom=result.target.top+height(clip);
    result.valid=Size{width(clip),height(clip)}.valid();
    return result;
}
HWND createSink(HINSTANCE instance){
    WNDCLASSEXW wc{};wc.cbSize=sizeof wc;
    wc.hInstance=instance;wc.lpfnWndProc=sinkProc;wc.lpszClassName=surfaceClass;
    if(!RegisterClassExW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)fail(tr(L"无法建立显示层。"));
    auto hwnd=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TRANSPARENT|WS_EX_LAYERED,
        surfaceClass,tr(L"WinkNya Live · 帧生成"),WS_POPUP,0,0,32,32,nullptr,nullptr,instance,nullptr);
    if(!hwnd)fail(tr(L"无法创建显示窗口。"));
    if(!SetLayeredWindowAttributes(hwnd,0,255,LWA_ALPHA)){
        DestroyWindow(hwnd);fail(tr(L"当前系统不支持透明输入层。"));
    }
    return hwnd;
}
namespace {
struct Signal {
    Handle arrived{CreateEventW(nullptr,FALSE,FALSE,nullptr)};
    std::atomic<bool> closed{};
    Signal(){if(!arrived)fail(tr(L"窗口捕获事件初始化失败。"));}
};
struct Capture {
    Bridge bridge{nullptr};
    wc::GraphicsCaptureItem item{nullptr};
    wc::Direct3D11CaptureFramePool pool{nullptr};
    wc::GraphicsCaptureSession session{nullptr};
    winrt::event_token closeToken{},frameToken{};
    std::shared_ptr<Signal> events=std::make_shared<Signal>();
    Size buffer;
    void init(Device& dev,WindowRef ref) {
#ifdef LIVE_TEST
        if(ref.pid!=GetCurrentProcessId())fail(L"测试程序只能捕获自己创建的窗口。");
#endif
        if(!wc::GraphicsCaptureSession::IsSupported())fail(tr(L"这个系统不支持窗口捕获。请检查系统版本和屏幕捕获权限。"));
        auto native=dev.gpu.as<IDXGIDevice>();
        com_ptr<IInspectable> inspectable;
        check_hresult(CreateDirect3D11DeviceFromDXGIDevice(native.get(),inspectable.put()));
        bridge=inspectable.as<Bridge>();
        auto factory=winrt::get_activation_factory<wc::GraphicsCaptureItem,IGraphicsCaptureItemInterop>();
        if(FAILED(factory->CreateForWindow(ref.hwnd,winrt::guid_of<wc::GraphicsCaptureItem>(),winrt::put_abi(item))))
            fail(tr(L"无法捕获此窗口。请切换至窗口化或无边框模式后重试。"));
        auto resolution=item.Size();
        buffer={resolution.Width,resolution.Height};
        if(!buffer.valid())fail(tr(L"窗口过小、过大或已最小化，请检查后重试。"));
        closeToken=item.Closed([s=events](auto&&,auto&&){s->closed=true;SetEvent(s->arrived.get());});
        pool=wc::Direct3D11CaptureFramePool::CreateFreeThreaded(bridge,captureFormat,3,resolution);
        frameToken=pool.FrameArrived([s=events](auto&&,auto&&){SetEvent(s->arrived.get());});
        session=pool.CreateCaptureSession(item);
        if(auto v=session.try_as<wc::IGraphicsCaptureSession2>())v.IsCursorCaptureEnabled(false);
        else fail(tr(L"请使用 Windows 10 2004 或更高版本，以免重复显示指针。"));
        // Capture timing is driven by the window, not a fixed polling loop.
        if(auto speed=session.try_as<wc::IGraphicsCaptureSession5>()){
            try{speed.MinUpdateInterval(winrt::Windows::Foundation::TimeSpan(10000));}
            catch(const winrt::hresult_error&){}
        }
        session.StartCapture();
    }
    ~Capture(){
        try{if(pool && frameToken.value)pool.FrameArrived(frameToken);}catch(...){}
        try{if(item && closeToken.value)item.Closed(closeToken);}catch(...){}
        try{if(session)session.Close();}catch(...){}
        try{if(pool)pool.Close();}catch(...){}
    }
    wc::Direct3D11CaptureFrame newest(){
        auto frame=pool.TryGetNextFrame();
        for(int i=0;frame && i<2;i++){
            auto next=pool.TryGetNextFrame();
            if(!next)break;
            frame.Close();
            frame=std::move(next);
        }
        return frame;
    }
    void resize(Size next){
        pool.Recreate(bridge,captureFormat,3,{next.w,next.h});buffer=next;
    }
};
struct Display {
    Device& dev;
    com_ptr<IDXGISwapChain1> chain;
    com_ptr<IDCompositionDevice> composition;
    com_ptr<IDCompositionTarget> link;
    com_ptr<IDCompositionVisual> visual;
    Target target;
    Size size;
    UINT flags{};
    Handle available;
    DWORD waitMs{2};
    explicit Display(Device& d):dev(d){}
    void init(HWND hwnd,Size resolution,bool smooth){
        auto gd=dev.gpu.as<IDXGIDevice>();
        check_hresult(DCompositionCreateDevice(gd.get(),IID_PPV_ARGS(composition.put())));
        check_hresult(composition->CreateTargetForHwnd(hwnd,TRUE,link.put()));
        check_hresult(composition->CreateVisual(visual.put()));
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width=resolution.w;desc.Height=resolution.h;
        desc.Format=bgra;desc.BufferCount=smooth?3:2;desc.SampleDesc.Count=1;
        desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.AlphaMode=DXGI_ALPHA_MODE_PREMULTIPLIED;
        desc.Scaling=DXGI_SCALING_STRETCH;
        UINT depth=smooth?2u:1u;
        waitMs=smooth?4u:2u;
        desc.Flags=DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
        if(SUCCEEDED(dev.factory->CreateSwapChainForComposition(dev.gpu.get(),&desc,nullptr,chain.put()))){
            auto swap=chain.try_as<IDXGISwapChain2>();
            if(swap && SUCCEEDED(swap->SetMaximumFrameLatency(depth)))
                available.reset(swap->GetFrameLatencyWaitableObject());
        }
        if(!available){
            // Keep the composition path on drivers without waitable chains.
            chain=nullptr;desc.Flags=0;
            auto queue=dev.gpu.as<IDXGIDevice1>();queue->SetMaximumFrameLatency(depth);
            check_hresult(dev.factory->CreateSwapChainForComposition(dev.gpu.get(),&desc,nullptr,chain.put()));
        }
        flags=desc.Flags;
        check_hresult(visual->SetContent(chain.get()));
        check_hresult(link->SetRoot(visual.get()));
        check_hresult(composition->Commit());
        refresh(resolution);
    }
    void refresh(Size resolution){
        if(resolution==size)return;
        if(target){
            dev.dc->OMSetRenderTargets(0,nullptr,nullptr);target=nullptr;
            check_hresult(chain->ResizeBuffers(0,resolution.w,resolution.h,DXGI_FORMAT_UNKNOWN,flags));
        }
        Texture back;
        check_hresult(chain->GetBuffer(0,IID_PPV_ARGS(back.put())));
        target=dev.target(back.get());size=resolution;
    }
    bool beginFrame(HANDLE stop){
        if(!available)return true;
        HANDLE waits[]{stop,available.get()};
        auto signal=WaitForMultipleObjects(2,waits,FALSE,waitMs);
        if(signal==WAIT_FAILED)fail(tr(L"无法等待显示队列。"));
        return signal==WAIT_OBJECT_0+1;
    }
    bool submit(){
        HRESULT r=chain->Present(0,DXGI_PRESENT_DO_NOT_WAIT);
        if(r==DXGI_ERROR_WAS_STILL_DRAWING || r==DXGI_STATUS_OCCLUDED)return false;
        check_hresult(r);return true;
    }
};
}

#ifdef LIVE_TEST
// A second WGC session sees only this program's own output. Check that
// the compositor accepted the image, not merely the Present() call.
uint64_t Playback::testSignature(const BYTE* pixels,UINT pitch) {
    uint64_t sum=0;
    // This stripe is below the DPI-scaled badge even at 200%.
    for(int y=82;y<112;y+=2)for(int x=0;x<256;x+=2){
        const BYTE* p=pixels+y*pitch+4*x;
        sum=sum*37+int(p[0])+3*int(p[1])+p[2];
    }
    return sum;
}
int Playback::testVisual(HWND window,int ms,const vector<uint64_t>& sourceSignatures) {
    auto ref=WindowRef::from(window);
    if(ref.pid!=GetCurrentProcessId())fail(L"显示验证只能使用自测窗口。");
    Device d;d.init(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST));
    Capture observer;observer.init(d,ref);
    int count=0,valid=0,moving=0,real=0,between=0;uint64_t last=0;
    double previous=0;
    vector<double> gaps;
    auto sample=d.image({256,112},bgra,0,1,true);
    double start=now();
    while(1000*(now()-start)<ms){
        if(WaitForSingleObject(observer.events->arrived.get(),60)!=WAIT_OBJECT_0)continue;
        auto fr=observer.newest();if(!fr)continue;
        auto sz=fr.ContentSize();if(sz.Width<256 || sz.Height<112)continue;
        auto native=fr.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
        Texture tex;check_hresult(native->GetInterface(IID_PPV_ARGS(tex.put())));
        D3D11_BOX box{0,0,0,256,112,1};
        d.dc->CopySubresourceRegion(sample.get(),0,0,0,0,tex.get(),0,&box);
        double timestamp=fr.SystemRelativeTime().count()*1.e-7;
        fr.Close();
        D3D11_MAPPED_SUBRESOURCE m{};
        check_hresult(d.dc->Map(sample.get(),0,D3D11_MAP_READ,0,&m));
        auto sum=testSignature(static_cast<const BYTE*>(m.pData),m.RowPitch);
        if(!sourceSignatures.empty()){
            if(sum!=last){
                ++moving;
                bool match=std::find(sourceSignatures.begin(),sourceSignatures.end(),sum)!=sourceSignatures.end();
                real+=match;between+=!match;
                if(previous && timestamp>previous)gaps.push_back(1000*(timestamp-previous));
                previous=timestamp;
            }
            count++;valid+=sum!=0;last=sum;
            d.dc->Unmap(sample.get(),0);
            continue;
        }
        int dark=0,light=0;
        // Ignore the FPS badge. Count only changes in the moving pattern.
        for(int y=82;y<112;y+=2)for(int x=0;x<256;x+=2){
            const BYTE* p=static_cast<const BYTE*>(m.pData)+y*m.RowPitch+4*x;
            dark+=int(p[0])+p[1]+p[2]<240;
            light+=int(p[0])+p[1]+p[2]>400;
        }
        auto row=static_cast<const BYTE*>(m.pData)+96*m.RowPitch;
        int original=0,synthesized=0;
        int xloc=0,bright=0,countLit=0,ix=0;
        for(int x=1;x<255;++x){
            auto v=row[x*4+1];if(v>bright){xloc=x;bright=v;}if(v>=205)++countLit;
        }
        for(int x=1;x<255;){
            if(row[x*4+1]<205){++x;continue;}
            int begin=x;
            while(x<255 && row[x*4+1]>=205)++x;
            if(begin==1 || x==255 || x-begin<3 || x-begin>7)continue;
            if(!ix)ix=begin;
            int phase=((begin+x-1)/2+10)%12;
            if(phase>=2 && phase<=10)++synthesized;
            else ++original;
        }
        if(count<22 && GetEnvironmentVariableW(L"LIVE_TRACE",nullptr,0))
            printf("marker %2d start %3d at %3d peak %3d lit %2d real %d intermediate %d\n",count,ix,xloc,bright,countLit,original,synthesized);
        d.dc->Unmap(sample.get(),0);
        bool good=dark>75 && light>30;
        valid+=good;
        if(last!=sum && good){
            ++moving;
            between+=synthesized>original;
            real+=original>synthesized;
            if(previous && timestamp>previous)gaps.push_back(1000*(timestamp-previous));
            previous=timestamp;
        }
        last=sum;count++;
    }
    std::sort(gaps.begin(),gaps.end());
    double p50=gaps.empty()?0:gaps[gaps.size()/2];
    double p95=gaps.empty()?0:gaps[gaps.size()*95/100];
    printf("compositor samples %d valid %d distinct %d %s input %d intermediate %d gaps %.2f/%.2f ms, %.2f s\n",
           count,valid,moving,sourceSignatures.empty()?"markers":"stripe",real,between,p50,p95,now()-start);
    return between>=5 && (sourceSignatures.empty() || real>=5)?std::min(valid,moving):0;
}
#endif

Playback::Playback(HWND panel,WindowRef ref,Options options):owner(panel),source(ref),
    stop(CreateEventW(nullptr,TRUE,FALSE,nullptr)){
    if(!stop)fail(tr(L"无法建立停止信号。"));
#ifdef LIVE_TEST
    checkFocus=false;
    if(!isTarget(ref,true) || ref.pid!=GetCurrentProcessId())fail(L"测试窗口不符合要求。");
#else
    if(!isTarget(ref) || !foreground(ref))fail(tr(L"先切换到要补帧的窗口，再按快捷键。"));
#endif
    sink=createSink(GetModuleHandleW(nullptr));
    try{task=std::thread(&Playback::run,this,options);}
    catch(...){DestroyWindow(sink);throw;}
}
Playback::~Playback(){
    cancel();if(task.joinable())task.join();
    if(sink)DestroyWindow(sink);
}
void Playback::cancel(){
    requested=true;SetEvent(stop.get());
    if(visible){ShowWindow(sink,SW_HIDE);visible=false;}
}
void Playback::ready(Size s){
    uint64_t val=(uint64_t(UINT(s.w))<<32)|UINT(s.h);
    auto prev=latestSize.exchange(val);
    auto last=lastFrame.exchange(counter());
    if((!last || prev!=val) && owner)PostMessageW(owner,msgPresent,0,0);
}
void Playback::position(){
    if(requested || done || !source.alive() || !IsWindowVisible(source.hwnd) || IsIconic(source.hwnd)
       || (checkFocus && !foreground(source))){
        cancel();return;
    }
    // Empty or stale overlays must never mask an application that is still
    // usable. Returning to the real client requires no display mode changes.
    uint64_t v=latestSize.load();
    auto g=geometry(source.hwnd,Size{int(v>>32),int(v&0xffffffffu)});
    const double age=(counter()-lastFrame.load())/frequency();
    if(!g.valid || age>.45){
        if(visible){ShowWindow(sink,SW_HIDE);visible=false;}
        return;
    }
    const auto& r=g.target;
    if(!visible || !EqualRect(&placed,&r)){
#ifdef LIVE_TEST
        HWND above=GetWindow(source.hwnd,GW_HWNDPREV);
        if(above==sink)above=GetWindow(sink,GW_HWNDPREV);
        if(!above)above=HWND_TOP;
#else
        HWND above=HWND_TOPMOST;
#endif
        SetWindowPos(sink,above,r.left,r.top,width(r),height(r),
            SWP_SHOWWINDOW|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
        placed=r;visible=true;
    }
}
void Playback::run(Options opt){
    Result info;
    info.factor=opt.multiplier;info.goal=opt.target;info.quality=opt.quality;
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        AtExit uninit{[]{winrt::uninit_apartment();}};
        auto monitor=MonitorFromWindow(source.hwnd,MONITOR_DEFAULTTONEAREST);
        info.refresh=refreshRate(monitor);
        Device dev;dev.init(monitor,opt.adapter);
        info.gpu=dev.name;info.adapter=dev.adapterId;info.adapterFallback=dev.fallback;
        Capture input;
        Display output(dev);
        Interpolator flow(dev,opt);
        input.init(dev,source);
        HANDLE wake=input.events->arrived.get();
        Handle timer(CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS));
        if(!timer)timer.reset(CreateWaitableTimerW(nullptr,FALSE,nullptr));
        if(!timer)fail(tr(L"高精度帧计时器不可用。"));
        HANDLE waits[]{stop.get(),wake,timer.get()};
        Cadence plan;
        LoadControl load;
        int dropped=0;
#ifdef LIVE_TEST
        const bool tracing=GetEnvironmentVariableW(L"LIVE_TRACE",nullptr,0)>0;
        double traceOrigin=now();
#endif
        double lastSeen=now(),statsAt=lastSeen,average=0,workSum=0,began=0;
        int baseCount=0,displayCount=0,newCount=0,changes=0,staleSurfaces=0;
        bool forceRestart=true,shown=false;
        double settle=std::numeric_limits<double>::infinity();
        int dpi=96;
        auto publish=[&](double t){
            double span=t-statsAt;
            if(span<.8)return;
            info.source=(info.totalFrames-baseCount)/span;
            info.output=(info.presents-displayCount)/span;
            info.inserted=(info.generated-newCount)/span;
            info.workMs=changes?workSum/changes*1000:0;
            info.reduced=flow.light();
            if(auto m=MonitorFromWindow(source.hwnd,MONITOR_DEFAULTTONEAREST)){
                monitor=m;info.refresh=refreshRate(monitor);
            }
            dpi=std::max(96,int(GetDpiForWindow(source.hwnd)));
            result.publish(info);
            baseCount=info.totalFrames;displayCount=info.presents;newCount=info.generated;
            workSum=0;changes=0;statsAt=t;
        };
        auto show=[&](float p){
#ifdef LIVE_TEST
            if(tracing)printf("draw %.3f %d %.3f guard %.2f\n",(now()-traceOrigin)*1000,info.totalFrames,p,(plan.deadline()-now())*1000);
#endif
            if(!output.beginFrame(stop.get())){
                ++info.skipped;
                settle=now()+std::max(.012,plan.period());
                return;
            }
            flow.draw(output.target.get(),p);
            if(opt.hud && info.source>0 && info.output>0)flow.hud(output.target.get(),int(std::round(info.source)),int(std::round(info.output)),dpi);
            if(output.submit()){
                ++info.presents;
                if(p<.9999f)++info.generated;
                ready(input.buffer);
                shown=true;
                settle=p<.9999f ? now()+std::max(.040,plan.period()*1.32)
                                : std::numeric_limits<double>::infinity();
            }else {
                ++info.skipped;
                settle=now()+std::max(.012,plan.period());
            }
        };
        auto next=[&](double t){
            info.late+=plan.catchUp(t);
            float p=float(plan.fraction());
            show(p);plan.submitted();
        };
        while(!requested) {
            double t=now();
            if(input.events->closed || !source.alive()){info.reason=tr(L"目标窗口已关闭");break;}
            if(!IsWindowVisible(source.hwnd) || IsIconic(source.hwnd) || (checkFocus && !foreground(source))){
                info.reason=tr(L"离开目标窗口，已停止补帧");break;
            }
            if(!shown && t-lastSeen>3.5)fail(tr(L"没有收到画面。请使用窗口化或无边框模式，并检查捕获权限。"));
            publish(t);
            if(plan.waiting() && plan.deadline()<=t+.00008){next(t);continue;}
            if(!plan.waiting() && t>=settle){
                show(1);continue;
            }
            DWORD n=2;
            const double deadline=plan.waiting()?plan.deadline():settle;
            if(std::isfinite(deadline)){
                LARGE_INTEGER due{};
                due.QuadPart=-std::max<int64_t>(1,llround((deadline-t)*1.e7));
                need(SetWaitableTimer(timer.get(),&due,0,nullptr,nullptr,FALSE),tr(L"无法设定显示时间。"));
                n=3;
            }
            DWORD signal=WaitForMultipleObjects(n,waits,FALSE,100);
            if(signal==WAIT_OBJECT_0)break;
            if(signal==WAIT_FAILED)fail(tr(L"等待新画面时发生错误。"));
            if(signal!=WAIT_OBJECT_0+1 || input.events->closed)continue;
            auto capture=input.newest();
            if(!capture)continue;
            auto content=capture.ContentSize();
            const Size size{content.Width,content.Height};
            if(!size.valid()){capture.Close();continue;}
            if(size!=input.buffer) {
                capture.Close();plan.clear();++info.resizes;forceRestart=true;
                latestSize=0;staleSurfaces=0;
                settle=std::numeric_limits<double>::infinity();
                input.resize(size);continue;
            }
            auto g=geometry(source.hwnd,size);
            if(!g.valid){capture.Close();continue;}
            auto start=now();
            auto systemTime=capture.SystemRelativeTime();
            double stamp=systemTime.count()>0?double(systemTime.count())*1.e-7:start;
            auto native=capture.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
            Texture tex;
            check_hresult(native->GetInterface(IID_PPV_ARGS(tex.put())));
            D3D11_TEXTURE2D_DESC actual{};tex->GetDesc(&actual);
            if(actual.Format!=bgra)fail(tr(L"该窗口的捕获格式不可用，请改用 SDR 窗口。"));
            if(g.sample.left<0 || g.sample.top<0 || UINT(g.sample.right)>actual.Width ||
               UINT(g.sample.bottom)>actual.Height){
                // During interactive resize WGC may report the new content
                // size on a surface still clipped to the preceding pool.
                // Never copy outside the texture or interpolate across it.
#ifdef LIVE_TEST
                printf("stale texture %u x %u content %d x %d crop %ld %ld %ld %ld\n",
                       actual.Width,actual.Height,size.w,size.h,
                       g.sample.left,g.sample.top,g.sample.right,g.sample.bottom);
#endif
                tex=nullptr;native=nullptr;capture.Close();
                plan.clear();forceRestart=true;latestSize=0;
                settle=std::numeric_limits<double>::infinity();
                if(++staleSurfaces==3)input.resize(size);
                if(staleSurfaces>60)fail(tr(L"调整尺寸后仍未收到完整画面，请重新选择窗口。"));
                continue;
            }
            staleSurfaces=0;
            Size area{width(g.sample),height(g.sample)};
            if(area!=info.size){
                info.size=area;
                if(!output.chain){
                    output.init(sink,area,opt.smooth);
#ifdef LIVE_TEST
                    if(tracing)printf("queue waitable %d\n",bool(output.available));
#endif
                }else output.refresh(area);
                dpi=std::max(96,int(GetDpiForWindow(source.hwnd)));
                forceRestart=true;
            }
            if(forceRestart){
                plan.clear();average=0;load={};dropped=info.skipped+info.late;
            }
            auto change=flow.accept(tex.get(),g.sample,forceRestart);
            tex=nullptr;native=nullptr;capture.Close();
            lastSeen=start;forceRestart=false;
            if(change==Change::Still){
                ++info.duplicates;
                if(!shown)show(1);
                continue;
            }
            if(!info.totalFrames){began=statsAt=start;}
            ++info.totalFrames;
            if(change==Change::Transition)++info.cuts;
            info.late+=plan.remaining();plan.cancel();
            bool cadence=plan.observe(stamp);
            bool can=cadence && change==Change::Normal;
            int desired=opt.target?4:std::clamp(opt.multiplier,2,4);
            double cap=opt.target?std::min(info.refresh,double(opt.target)):info.refresh;
            if(opt.quality==Quality::Adaptive && average>0 && can){
                const int lost=info.skipped+info.late;
                bool light=load.observe(flow.light(),average,plan.period(),lost-dropped);
                dropped=lost;
                flow.lightweight(light);
                info.everReduced|=light;
            }
            settle=std::numeric_limits<double>::infinity();
            [[maybe_unused]] int count=plan.schedule(desired,cap,start,can,average*.62,average);
#ifdef LIVE_TEST
            if(tracing)printf("recv %.3f %d %.3f grab %.3f estimate %.2f remaining %d light %d\n",(start-traceOrigin)*1000,info.totalFrames,(stamp-traceOrigin)*1000,(now()-start)*1000,plan.period()*1000,count,flow.light());
#endif
            if(plan.interpolate() && flow.analyze())++info.cameras;
            if(plan.deadline()<=now()+.00008)next(now());
            double used=now()-start;
            if(can){
                // Keep observing cheap real-frame passes when a heavy pair
                // exhausted the budget. Otherwise the first stall would
                // disable interpolation until the next window resize.
                double cost=std::min(1.5*plan.period(),used);
                if(!plan.interpolate())cost=std::min(cost,.9*average);
                average=average ? .92*average+.08*cost : cost;
            }
            workSum+=used;++changes;
            if(info.totalFrames==1)result.publish(info);
        }
        if(began>0)info.seconds=now()-began;
        if(info.reason.empty())info.reason=tr(L"已停止实时补帧");
    }catch(...){
        info.error=!requested;
        info.reason=info.error?currentError():tr(L"已停止实时补帧");
    }
    result.publish(info);
    done=true;
    if(owner)PostMessageW(owner,msgDone,0,0);
}
}
