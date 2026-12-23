#include "media.hpp"
#include "wallpaper.hpp"
#include <d3d11_4.h>
#include <dxgi1_2.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include "quad.h"
#include "composite.h"
#include "planeY.h"
#include "planeUV.h"
#include "packed.h"
#include "studioFrame.h"

namespace qf {
namespace wc = winrt::Windows::Graphics::Capture;
namespace dx = winrt::Windows::Graphics::DirectX;
using D3DDevice = dx::Direct3D11::IDirect3DDevice;
using Tex = com_ptr<ID3D11Texture2D>;
using View = com_ptr<ID3D11ShaderResourceView>;
using RT = com_ptr<ID3D11RenderTargetView>;
using Shader = com_ptr<ID3D11PixelShader>;
constexpr auto wgcFormat = dx::DirectXPixelFormat::B8G8R8A8UIntNormalized;
constexpr auto bgra = DXGI_FORMAT_B8G8R8A8_UNORM;
struct Float4 { float x{}, y{}, z{}, w{}; };
struct Layout { Float4 canvas, crop, view, pulse, webcam, misc, center, paper, safe; };
static_assert(sizeof(Layout) == 144);

struct CaptureGraph::Impl {
    Target target;
    Options opt;
    bool still{},whiteOnly{};
    Dims out{}, input{}, camSize{};
    com_ptr<ID3D11Device> dev;
    com_ptr<ID3D11DeviceContext> dc;
    D3DDevice bridge{nullptr};
    wc::GraphicsCaptureItem item{nullptr};
    wc::Direct3D11CaptureFramePool pool{nullptr};
    wc::GraphicsCaptureSession session{nullptr};
    winrt::Windows::Graphics::SizeInt32 poolSize{};
    std::shared_ptr<std::atomic_bool> gone = std::make_shared<std::atomic_bool>();
    winrt::event_token token{};
    com_ptr<ID3D11VertexShader> vertex;
    com_ptr<ID3D11SamplerState> sampler;
    com_ptr<ID3D11Buffer> constant;
    Shader mix, luma, chroma, nv, studio;
    com_ptr<ID3D11Buffer> overlay;
    Tex intermediate;
    View back;
    Tex screen, cam, composed, planes, readable, stillPixels;
    View source, pip, finished,wall,tipTexture;
    std::shared_ptr<const Image> loadedIcon;
    Tex paper;
    Dims paperSize{};
    BackdropSource reader;
    RT colorTarget, packedTarget, sourceTarget;
    std::unique_ptr<Camera> camera;

    Tex inkPixels;
    View inkView;
    Dims inkSize{};
    bool whiteboard{}, cursorSuppressed{};
    void readInk(InkFeed& feed) {
        if (!feed.changed.load()) return;
        std::lock_guard lock(feed.guard);
        auto s=feed.size;
        if (!feed.visible || feed.pixels.empty()) {
            inkView=nullptr;inkPixels=nullptr;inkSize={};
        } else {
            RECT r=feed.dirty;
            if(!inkPixels || inkSize.w!=s.w || inkSize.h!=s.h) {
                auto next=texture(s,bgra,D3D11_BIND_SHADER_RESOURCE);
                View view;
                check_hresult(dev->CreateShaderResourceView(next.get(),nullptr,view.put()));
                inkPixels=std::move(next);inkView=std::move(view);inkSize=s;
                r={0,0,s.w,s.h};
            }
            if (!IsRectEmpty(&r)) {
                D3D11_BOX box{UINT(r.left),UINT(r.top),0,UINT(r.right),UINT(r.bottom),1};
                const auto start=feed.pixels.data()+size_t(r.top)*s.w+r.left;
                dc->UpdateSubresource(inkPixels.get(),0,&box,start,s.w*4,0);
            }
        }
        whiteboard=feed.white;
        feed.dirty={};feed.changed=false;
    }
    void suppressCursor(bool hide) {
        if(!opt.cursor || hide==cursorSuppressed || !session) return;
        if(auto v=session.try_as<wc::IGraphicsCaptureSession2>()) {
            try { v.IsCursorCaptureEnabled(!hide); } catch(const winrt::hresult_error&) {}
        }
        cursorSuppressed=hide;
    }

    ~Impl() {
        try { if (item && token.value) item.Closed(token); } catch (...) {}
        try { if (session) session.Close(); } catch (...) {}
        try { if (pool) pool.Close(); } catch (...) {}
        if (dc) { dc->ClearState(); dc->Flush(); }
    }
    void device() {
        D3D_FEATURE_LEVEL level;
        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
        auto init = [&](D3D_DRIVER_TYPE type, UINT f) {
#ifdef QF_TEST
            if(type!=D3D_DRIVER_TYPE_WARP && GetEnvironmentVariableW(L"QF_TEST_FORCE_WARP",nullptr,0))return E_FAIL;
#endif
            // Devices below shader model 5 should use the software path too.
            constexpr D3D_FEATURE_LEVEL supported[]{D3D_FEATURE_LEVEL_11_1,D3D_FEATURE_LEVEL_11_0};
#ifdef QF_TEST
            wchar_t selector[12]{};
            if(GetEnvironmentVariableW(L"QF_TEST_ADAPTER",selector,12)){
                if(type==D3D_DRIVER_TYPE_WARP)fail(L"Test adapter unavailable.");
                com_ptr<IDXGIFactory1> factory;
                check_hresult(CreateDXGIFactory1(__uuidof(IDXGIFactory1),factory.put_void()));
                auto id=std::wcstoul(selector,nullptr,16);
                com_ptr<IDXGIAdapter1> adapter;
                for(UINT index=0;SUCCEEDED(factory->EnumAdapters1(index,adapter.put()));++index) {
                    DXGI_ADAPTER_DESC1 desc{};
                    check_hresult(adapter->GetDesc1(&desc));
                    if(desc.VendorId!=id){adapter=nullptr;continue;}
                    HRESULT hr=D3D11CreateDevice(adapter.get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,f,supported,UINT(std::size(supported)),
                                                D3D11_SDK_VERSION,dev.put(),&level,dc.put());
                    if (SUCCEEDED(hr)) {
                        FILE* log{};
                        if(!_wfopen_s(&log,L"renderer.txt",L"at, ccs=UTF-8")){
                            fwprintf(log,L"%04x %ls\n",id,desc.Description);
                            fclose(log);
                        }
                    }
                    return hr;
                }
                fail(L"No such test adapter.");
            }
#endif
            return D3D11CreateDevice(nullptr,type,nullptr,f,supported,UINT(std::size(supported)),
                                      D3D11_SDK_VERSION,dev.put(),&level,dc.put());
        };
        if (FAILED(init(D3D_DRIVER_TYPE_HARDWARE,flags)) &&
            FAILED(init(D3D_DRIVER_TYPE_HARDWARE,D3D11_CREATE_DEVICE_BGRA_SUPPORT)))
            require(init(D3D_DRIVER_TYPE_WARP,D3D11_CREATE_DEVICE_BGRA_SUPPORT), tr(L"无法初始化 Direct3D 11。"));
        if (level < D3D_FEATURE_LEVEL_11_0) fail(tr(L"显卡不支持 Direct3D 11，请更新显卡驱动。"));
        if (auto multi = dc.try_as<ID3D11Multithread>()) multi->SetMultithreadProtected(TRUE);
        auto native = dev.as<IDXGIDevice>();
        com_ptr<IInspectable> obj;
        check_hresult(CreateDirect3D11DeviceFromDXGIDevice(native.get(),obj.put()));
        bridge = obj.as<D3DDevice>();
    }
    void startWhiteboard() {
        // Board-only sessions have no capture item, frame pool or desktop
        // texture. The constant source stays white even on a canvas failure.
        whiteOnly=true;
        input=target.size();
        out=fit(input,opt.maxSide);
        if(out.w<64 || out.h<64)fail(tr(L"白板尺寸不可用，请重新选择显示器。"));
        if(opt.camera)camera=std::make_unique<Camera>(opt.cameraId);
        constexpr uint32_t paperPixel=0xffffffffu;
        screen=texture({1,1},bgra,D3D11_BIND_SHADER_RESOURCE);
        dc->UpdateSubresource(screen.get(),0,nullptr,&paperPixel,4,0);
        check_hresult(dev->CreateShaderResourceView(screen.get(),nullptr,source.put()));
    }
    void start() {
#ifdef QF_TEST
        if(target.mode!=Mode::Window || target.pid!=GetCurrentProcessId())
            fail(L"Capture tests must target the owned window only.");
#endif
        if (!wc::GraphicsCaptureSession::IsSupported()) fail(tr(L"此设备不支持 Windows 图形捕获，请检查系统版本和录屏权限。"));
        auto factory = winrt::get_activation_factory<wc::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        const auto id = winrt::guid_of<wc::GraphicsCaptureItem>();
        HRESULT hr = target.mode == Mode::Window ?
            factory->CreateForWindow(target.window,id,winrt::put_abi(item)) :
            factory->CreateForMonitor(target.monitor,id,winrt::put_abi(item));
        require(hr,tr(L"无法捕获选定的画面，请检查录屏权限或重新选择。"));
        token = item.Closed([closed=gone](auto&&, auto&&) { *closed = true; });
        poolSize = item.Size();
        if (poolSize.Width < 2 || poolSize.Height < 2) fail(tr(L"录制对象没有可见画面，请先还原窗口。"));
        Dims original = target.mode == Mode::Area ? target.size() : Dims{poolSize.Width,poolSize.Height};
        out = still ? original : opt.backdrop.output(fit(original, opt.maxSide));
        if (!still && (out.w < 64 || out.h < 64)) fail(tr(L"画面太小，请选择更大的窗口或区域。"));
        if (target.mode != Mode::Window && (poolSize.Width != width(target.screen) || poolSize.Height != height(target.screen)))
            fail(tr(L"屏幕分辨率已经变化，请重新选择范围。"));
        if (!still && opt.camera) camera = std::make_unique<Camera>(opt.cameraId);
        pool = wc::Direct3D11CaptureFramePool::CreateFreeThreaded(bridge,wgcFormat,3,poolSize);
        session = pool.CreateCaptureSession(item);
        if (auto v2 = session.try_as<wc::IGraphicsCaptureSession2>()) v2.IsCursorCaptureEnabled(opt.cursor);
        else if(!still && opt.separateCursor())fail(tr(L"当前系统不支持隐藏指针，请将鼠标指针改为直接录入。"));
        // Limit work on high-refresh displays, leaving headroom for compositor
        // jitter. Older Windows builds just use the ordinary frame pool.
        if (!still) {
            if (auto pacing=session.try_as<wc::IGraphicsCaptureSession5>()) {
                try { pacing.MinUpdateInterval(winrt::Windows::Foundation::TimeSpan(sec/(2*opt.fps)-ms)); }
                catch (const winrt::hresult_error&) {}
            }
        }
        session.StartCapture();
    }
    Tex texture(Dims size, DXGI_FORMAT fmt, UINT flags) {
        D3D11_TEXTURE2D_DESC d{};
        d.Width = size.w; d.Height = size.h; d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
        d.Format = fmt; d.BindFlags = flags;
        if (!flags) { d.Usage = D3D11_USAGE_STAGING; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; }
        Tex tex;
        check_hresult(dev->CreateTexture2D(&d,nullptr,tex.put()));
        return tex;
    }
    void shaders() {
        check_hresult(dev->CreateVertexShader(qf_quad,sizeof qf_quad,nullptr,vertex.put()));
        auto load = [&](Shader& shader, const auto& bytes) {
            check_hresult(dev->CreatePixelShader(bytes,sizeof(bytes),nullptr,shader.put()));
        };
        load(mix,qf_composite); load(luma,qf_planeY); load(chroma,qf_planeUV); load(nv,qf_packed);
        D3D11_SAMPLER_DESC sd{};
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sd.MaxLOD = D3D11_FLOAT32_MAX;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        check_hresult(dev->CreateSamplerState(&sd,sampler.put()));
        D3D11_BUFFER_DESC bd{};
        bd.ByteWidth = sizeof(Layout); bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        check_hresult(dev->CreateBuffer(&bd,nullptr,constant.put()));
        composed = texture(out,bgra,D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE);
        check_hresult(dev->CreateRenderTargetView(composed.get(),nullptr,colorTarget.put()));
        check_hresult(dev->CreateShaderResourceView(composed.get(),nullptr,finished.put()));
    }
    void draw(const RT& dest, const Shader& pixel, const View& src, Dims size) {
        D3D11_VIEWPORT vp{0,0,float(size.w),float(size.h),0,1};
        dc->RSSetViewports(1,&vp);
        dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        dc->VSSetShader(vertex.get(),nullptr,0);
        dc->PSSetShader(pixel.get(),nullptr,0);
        ID3D11Buffer* cb = constant.get();
        dc->PSSetConstantBuffers(0,1,&cb);
        ID3D11SamplerState* s = sampler.get();
        dc->PSSetSamplers(0,1,&s);
        ID3D11RenderTargetView* rt = dest.get();
        dc->OMSetRenderTargets(1,&rt,nullptr);
        ID3D11ShaderResourceView* views[] = {src.get(),pip.get(),wall.get(),tipTexture.get(),inkView.get()};
        dc->PSSetShaderResources(0,UINT(std::size(views)),views);
        dc->Draw(3,0);
        views[0] = views[1] = views[2] = views[3] = views[4] = nullptr;
        dc->PSSetShaderResources(0,UINT(std::size(views)),views);
        dc->OMSetRenderTargets(0,nullptr,nullptr);
    }
    void updateCamera() {
        if (!camera) return;
        Image frame = camera->next();
        if (!frame) return;
        if (camSize.w != frame.w || camSize.h != frame.h) {
            camSize = {frame.w,frame.h};
            cam = texture(camSize,bgra,D3D11_BIND_SHADER_RESOURCE);
            check_hresult(dev->CreateShaderResourceView(cam.get(),nullptr,pip.put()));
        }
        dc->UpdateSubresource(cam.get(),0,nullptr,frame.bgra.data(),frame.w*4,0);
    }
    bool acquire() {
        if (whiteOnly)return true;
        if (gone->load()) return false;
        // Drain at most one pool. Holding only the latest frame avoids growing latency.
        wc::Direct3D11CaptureFrame fresh{nullptr};
        for (int n=0;n<3;n++) {
            auto f = pool.TryGetNextFrame();
            if (!f) break;
            if (fresh) fresh.Close();
            fresh = std::move(f);
        }
        if (!fresh) return true;
        auto sz = fresh.ContentSize();
        if (sz.Width <= 0 || sz.Height <= 0) { fresh.Close(); return true; }
        if (poolSize.Width != sz.Width || poolSize.Height != sz.Height) {
            fresh.Close();
            if (target.mode != Mode::Window) fail(tr(L"录制期间显示器分辨率发生了变化。"));
            poolSize = sz;
            pool.Recreate(bridge,wgcFormat,3,poolSize);
            return true;
        }
        auto surface = fresh.Surface().as<Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
        Tex tex;
        check_hresult(surface->GetInterface(__uuidof(ID3D11Texture2D),tex.put_void()));
        if (input.w != sz.Width || input.h != sz.Height) {
            input = {sz.Width,sz.Height};
            screen = texture(input,bgra,D3D11_BIND_SHADER_RESOURCE);
            check_hresult(dev->CreateShaderResourceView(screen.get(),nullptr,source.put()));
        }
        D3D11_BOX box{0,0,0,UINT(input.w),UINT(input.h),1};
        dc->CopySubresourceRegion(screen.get(),0,0,0,0,tex.get(),0,&box);
        fresh.Close();
        return true;
    }

    void bindPointer(const std::shared_ptr<const Image>& icon) {
        if(loadedIcon==icon)return;
        loadedIcon.reset();tipTexture=nullptr;
        if(!icon)return;
        if(!*icon || icon->w>256 || icon->h>256 || icon->bgra.size()!=size_t(icon->w)*icon->h*4)
            fail(tr(L"鼠标图片无效。"));
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=icon->w;desc.Height=icon->h;desc.ArraySize=1;
        desc.Format=bgra;desc.SampleDesc.Count=1;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
        desc.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
        Tex cursor;
        check_hresult(dev->CreateTexture2D(&desc,nullptr,cursor.put()));
        dc->UpdateSubresource(cursor.get(),0,nullptr,icon->bgra.data(),icon->w*4,0);
        check_hresult(dev->CreateShaderResourceView(cursor.get(),nullptr,tipTexture.put()));
        dc->GenerateMips(tipTexture.get());loadedIcon=icon;
    }
    void loadBackdrop(const Backdrop& b,Tick at) {
        if(!b.external()) {
            if(wall){wall=nullptr;paper=nullptr;paperSize={};reader.reset();}
            return;
        }
        // Upload still images only once, even when the movie is 60 fps.
        auto frame=reader.frame(b,at,4096);
        if(!frame)return;
        if(frame->w!=paperSize.w || frame->h!=paperSize.h) {
            wall=nullptr;paperSize={frame->w,frame->h};
            paper=texture(paperSize,bgra,D3D11_BIND_SHADER_RESOURCE);
            check_hresult(dev->CreateShaderResourceView(paper.get(),nullptr,wall.put()));
        }
        dc->UpdateSubresource(paper.get(),0,nullptr,frame->bgra.data(),frame->w*4,0);
    }
    void arrange(Layout& u,const Backdrop& b,float fx=1,float fy=1) const {
        auto box=place(b,out,paperSize,fx,fy);
        auto& f=box.front;auto& r=box.back;
        u.canvas={float(out.w),float(out.h),f.w,f.h};
        u.misc.z=float(b.style);
        u.view.w=box.radius*std::min(out.w,out.h);
        u.center={f.x+.5f*f.w,f.y+.5f*f.h,0,0};
        u.paper={r.x,r.y,r.w,r.h};
    }
    Layout layout(Effects fx) const {
        const float w = float(out.w), h = float(out.h), side = std::min(w,h);
        const float tw = float(input.w), th = float(input.h);
        float x = 0, y = 0, sw = tw, sh = th;
        if (target.mode == Mode::Area) {
            x = float(target.area.left-target.screen.left); y = float(target.area.top-target.screen.top);
            sw = float(width(target.area)); sh = float(height(target.area));
        }
        Layout u{};
        u.crop = {x/tw,y/th,sw/tw,sh/th};
        u.safe = {(x+.5f)/tw,(y+.5f)/th,(x+sw-.5f)/tw,(y+sh-.5f)/th};
        float fitX = 1, fitY = 1;
        if (std::abs(sw/sh-w/h) > .004f) {
            const float ratio = (sw/sh) / (w/h);
            fitX = std::min(1.f,ratio); fitY = std::min(1.f,1.f/ratio);
        }
        u.view = {fx.originX,fx.originY,fx.span,0};
        u.pulse = {fx.pulseX,fx.pulseY,fx.phase,std::max(13.f,.027f*side)};
        arrange(u,still?Backdrop{}:opt.backdrop,fitX,fitY);
        if (pip) {
            float radius = (.083f + opt.cameraSize*.029f)*side, gap = .03f*side + radius;
            u.webcam = {(opt.corner&1) ? w-gap : gap,(opt.corner&2) ? h-gap : gap,radius,opt.mirror ? -1.f:1.f};
            u.misc.x = std::min(1.f,float(camSize.h)/camSize.w); u.misc.y = std::min(1.f,float(camSize.w)/camSize.h);
        }
        return u;
    }
    void readback(ID3D11Texture2D* tex, BYTE* dest, UINT stride, UINT rows) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        dc->CopyResource(readable.get(),tex);
        check_hresult(dc->Map(readable.get(),0,D3D11_MAP_READ,0,&mapped));
        for (UINT i=0;i<rows;i++)
            memcpy(dest+size_t(stride)*i,static_cast<BYTE*>(mapped.pData)+size_t(mapped.RowPitch)*i,stride);
        dc->Unmap(readable.get(),0);
    }
};

CaptureGraph::CaptureGraph(const Target& t, const Options& opt, bool still,bool whiteOnly) : g(std::make_unique<Impl>()) {
    g->target = t; g->opt = opt; g->still = still;
    g->device();
    if(whiteOnly)g->startWhiteboard();else g->start();
    g->shaders();
}
CaptureGraph::CaptureGraph(Dims source,Dims output) : g(std::make_unique<Impl>()) {
    const auto size=output.w&&output.h?output:source;
    g->input=source;g->out=size;
    g->device();
    g->shaders();
    // Interpolation always runs in original pixels, independent of the
    // destination's aspect ratio. Reuse the studio texture for its output.
    if(source.w!=size.w || source.h!=size.h) {
        g->intermediate=g->texture(source,bgra,D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE);
        check_hresult(g->dev->CreateRenderTargetView(g->intermediate.get(),nullptr,g->sourceTarget.put()));
        check_hresult(g->dev->CreateShaderResourceView(g->intermediate.get(),nullptr,g->back.put()));
    }
    Layout u{};
    u.canvas={float(size.w),float(size.h),1,1};
    g->dc->UpdateSubresource(g->constant.get(),0,nullptr,&u,0,0);
}
CaptureGraph::~CaptureGraph() = default;
ID3D11RenderTargetView* CaptureGraph::destination() const {
    return g->sourceTarget?g->sourceTarget.get():g->colorTarget.get();
}
Dims CaptureGraph::sourceSize() const {return g->sourceTarget?g->input:g->out;}
ID3D11Device* CaptureGraph::device() const { return g->dev.get(); }
Dims CaptureGraph::size() const { return g->out; }
bool CaptureGraph::update(bool start, State& state) {
    if (!g->still) g->suppressCursor(state.ink.drawing.load());
    const Tick until = clockNow()+ (g->camera ? 9 : 5)*sec;
    for (;;) {
        if (state.finish && start) return false;
        if (!g->acquire()) return false;
        g->updateCamera();
        if (!start || (g->source && (!g->camera || g->pip))) return true;
        if (clockNow() >= until) {
            if (g->source) fail(tr(L"摄像头没有返回画面。请关闭其他使用摄像头的程序，或关闭画中画。"));
            fail(tr(L"未收到画面，请还原窗口并确认应用允许被录制。"));
        }
        Sleep(5);
    }
}
void CaptureGraph::refreshFirstFrame() {
    if (!g->session) return; // board-only and offline frames are already composed
    if (!g->acquire()) fail(tr(L"准备录制时目标已关闭。"));
    g->updateCamera();
    render({});
}
Pointer CaptureGraph::mapPointer(Pointer p) const {
    if (!p.inside)return p;
    auto layout=g->layout({});
    p.x=(p.x-.5f)*layout.canvas.z+layout.center.x;p.y=(p.y-.5f)*layout.canvas.w+layout.center.y;
    return p;
}
void CaptureGraph::upload(const Image& frame) {
    auto source=sourceSize();
    if(frame.w!=source.w || frame.h!=source.h || frame.bgra.size()!=size_t(frame.w)*frame.h*4)
        fail(tr(L"视频的画面尺寸已改变。"));
    g->dc->UpdateSubresource(g->sourceTarget?g->intermediate.get():g->composed.get(),0,nullptr,frame.bgra.data(),frame.w*4,0);
}
void CaptureGraph::apply(const FocusFrame& look) {
    if(!look.active() && !g->sourceTarget)return;
    if(look.shape==5 && look.tip.inside && !look.art)fail(tr(L"缺少自定义鼠标图片。"));
    if(look.art)g->bindPointer(look.art);
    g->loadBackdrop(look.backdrop,look.time);
    Layout layout{};
    auto src=sourceSize();
    auto fit=letterbox(src,g->out);
    g->arrange(layout,look.backdrop,fit.w,fit.h);
    // In the studio shader these are the sample dimensions. The capture
    // shader uses the same pair of constants for the webcam shape.
    layout.misc.x=float(src.w);layout.misc.y=float(src.h);
    g->dc->UpdateSubresource(g->constant.get(),0,nullptr,&layout,0,0);
    struct Overlay {
        float x,y,span; UINT count;
        Float4 pointer,tip,pulse,tint,art;
        std::array<std::array<float,4>,maxCovers> covers;
    };
    static_assert(sizeof(Overlay)==608);
    if(!g->studio) {
        if(!g->intermediate){
            g->intermediate=g->texture(src,bgra,D3D11_BIND_SHADER_RESOURCE);
            check_hresult(g->dev->CreateShaderResourceView(g->intermediate.get(),nullptr,g->back.put()));
        }
        D3D11_BUFFER_DESC bd{};bd.ByteWidth=sizeof(Overlay);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        check_hresult(g->dev->CreateBuffer(&bd,nullptr,g->overlay.put()));
        check_hresult(g->dev->CreatePixelShader(qf_studioFrame,sizeof qf_studioFrame,nullptr,g->studio.put()));
    }
    if(!g->sourceTarget)g->dc->CopyResource(g->intermediate.get(),g->composed.get());
    float side=float(std::min(src.w,src.h));
    unsigned color=FocusFrame::colors[look.tint];
    Overlay cb{look.view.originX,look.view.originY,look.view.span,look.count,
        {look.halo.x,look.halo.y,look.halo.inside?.033f*side:0.f,float(look.shape)},
        {look.tip.x,look.tip.y,look.tipSize(side),look.click.inside?look.pulse:-1.f},
        {look.click.x,look.click.y,0,0},
        {float(color>>16)/255.f,float((color>>8)&255)/255.f,float(color&255)/255.f,0},
        {float(look.artSize().w),float(look.artSize().h),look.hotX,look.hotY},look.areas};
    ID3D11Buffer* settings=g->overlay.get();
    g->dc->UpdateSubresource(settings,0,nullptr,&cb,0,0);
    g->dc->PSSetConstantBuffers(1,1,&settings);
    g->draw(g->colorTarget,g->studio,g->back,g->out);
    settings=nullptr;
    g->dc->PSSetConstantBuffers(1,1,&settings);
}
void CaptureGraph::render(Effects fx,Tick at,InkFeed* ink) {
    if(!g->still)g->loadBackdrop(g->opt.backdrop,at);
    if(ink)g->readInk(*ink);
    auto cb = g->layout(ink && ink->drawing ? Effects{} : fx);
    if(g->inkView)cb.misc.w=g->whiteboard?2.f:1.f;
    g->dc->UpdateSubresource(g->constant.get(),0,nullptr,&cb,0,0);
    g->draw(g->colorTarget,g->mix,g->source,g->out);
}
Image CaptureGraph::pixels() {
    auto [w,h] = size();
    if(!g->stillPixels)g->stillPixels=g->texture({w,h},bgra,0);
    std::swap(g->readable,g->stillPixels);
    Finally swap([&]{std::swap(g->readable,g->stillPixels);});
    Image im{w,h,vector<BYTE>(size_t(w)*h*4)};
    g->readback(g->composed.get(),im.bgra.data(),w*4,h);
    return im;
}
void CaptureGraph::gpuSample(IMFSample* sample) {
    com_ptr<IMFMediaBuffer> buffer;
    check_hresult(sample->GetBufferByIndex(0,buffer.put()));
    auto dxbuf = buffer.as<IMFDXGIBuffer>();
    Tex dest;
    check_hresult(dxbuf->GetResource(__uuidof(ID3D11Texture2D),dest.put_void()));
    D3D11_TEXTURE2D_DESC d{};
    dest->GetDesc(&d);
    UINT sub{};
    check_hresult(dxbuf->GetSubresourceIndex(&sub));
    auto plane = [&](DXGI_FORMAT fmt) {
        D3D11_RENDER_TARGET_VIEW_DESC vd{};
        vd.Format = fmt;
        if (d.ArraySize == 1) vd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
        else {
            vd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
            vd.Texture2DArray.FirstArraySlice = sub; vd.Texture2DArray.ArraySize = 1;
        }
        RT rt;
        check_hresult(g->dev->CreateRenderTargetView(dest.get(),&vd,rt.put()));
        return rt;
    };
    auto [w,h] = size();
    g->draw(plane(DXGI_FORMAT_R8_UNORM),g->luma,g->finished,{w,h});
    g->draw(plane(DXGI_FORMAT_R8G8_UNORM),g->chroma,g->finished,{w/2,h/2});
    check_hresult(buffer->SetCurrentLength(DWORD(w*h*3/2)));
}
com_ptr<IMFSample> CaptureGraph::cpuSample() {
    auto [w,h] = size();
    Dims packed{w,h+h/2};
    if (!g->planes) {
        g->planes = g->texture(packed,DXGI_FORMAT_R8_UNORM,D3D11_BIND_RENDER_TARGET);
        g->readable = g->texture(packed,DXGI_FORMAT_R8_UNORM,0);
        check_hresult(g->dev->CreateRenderTargetView(g->planes.get(),nullptr,g->packedTarget.put()));
    }
    g->draw(g->packedTarget,g->nv,g->finished,packed);
    auto smp = makeSample(w*packed.h);
    com_ptr<IMFMediaBuffer> buff;
    check_hresult(smp->GetBufferByIndex(0,buff.put()));
    BYTE* bytes{};
    check_hresult(buff->Lock(&bytes,nullptr,nullptr));
    Finally unlock([&]{buff->Unlock();});
    g->readback(g->planes.get(),bytes,w,packed.h);
    return smp;
}
#ifdef QF_TEST
#include "../tests/composition.hpp"
#endif
} // namespace qf
