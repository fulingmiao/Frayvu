#include "gpu.hpp"
#include "camera.hpp"
#include "triangle.h"
#include "locate.h"
#include "synth.h"
#include "realFrame.h"
#include "badge.h"
#include "shiftCost.h"

namespace live {
void Device::init(HMONITOR preferred){
    com_ptr<IDXGIFactory2> list;
    check_hresult(CreateDXGIFactory1(IID_PPV_ARGS(list.put())));
    com_ptr<IDXGIAdapter1> selected;
    for(UINT i=0;preferred && !selected;++i){
        com_ptr<IDXGIAdapter1> adapter;
        if(FAILED(list->EnumAdapters1(i,adapter.put())))break;
        for(UINT j=0;;++j){
            com_ptr<IDXGIOutput> output;
            if(FAILED(adapter->EnumOutputs(j,output.put())))break;
            DXGI_OUTPUT_DESC info{};
            if(SUCCEEDED(output->GetDesc(&info)) && info.Monitor==preferred){selected=adapter;break;}
        }
    }
    constexpr D3D_FEATURE_LEVEL levels[]{D3D_FEATURE_LEVEL_11_1,D3D_FEATURE_LEVEL_11_0};
    auto attempt=[&](IDXGIAdapter* adapter){
        gpu=nullptr;dc=nullptr;
        return D3D11CreateDevice(adapter,adapter?D3D_DRIVER_TYPE_UNKNOWN:D3D_DRIVER_TYPE_HARDWARE,
            nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,levels,UINT(std::size(levels)),
            D3D11_SDK_VERSION,gpu.put(),nullptr,dc.put());
    };
    if(FAILED(attempt(selected.get())) && (!selected || FAILED(attempt(nullptr))))
        fail(L"需要支持 Direct3D 11 的硬件显卡，请检查显卡驱动。");
    if(auto multi=dc.try_as<ID3D11Multithread>())multi->SetMultithreadProtected(TRUE);
    auto dx=gpu.as<IDXGIDevice>();
    com_ptr<IDXGIAdapter> a;
    check_hresult(dx->GetAdapter(a.put()));
    DXGI_ADAPTER_DESC desc{};check_hresult(a->GetDesc(&desc));name=desc.Description;
    check_hresult(a->GetParent(IID_PPV_ARGS(factory.put())));
}
Texture Device::image(Size size,DXGI_FORMAT format,UINT flags,int levels,bool readback) const{
    D3D11_TEXTURE2D_DESC d{};
    d.Width=size.w;d.Height=size.h;d.MipLevels=levels;
    d.Format=format;d.ArraySize=d.SampleDesc.Count=1;
    d.BindFlags=readback?0:flags;
    if(levels>1)d.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
    if(readback){d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;}
    Texture p;check_hresult(gpu->CreateTexture2D(&d,nullptr,p.put()));return p;
}
Target Device::target(ID3D11Texture2D* tex) const {
    Target p;check_hresult(gpu->CreateRenderTargetView(tex,nullptr,p.put()));return p;
}
Source Device::source(ID3D11Texture2D* tex) const {
    Source p;check_hresult(gpu->CreateShaderResourceView(tex,nullptr,p.put()));return p;
}
namespace {
using Shader=com_ptr<ID3D11PixelShader>;
struct Layer {
    Size size;
    Texture tex;
    Source srv;
    Target rtv;
};
struct Ray {
    float row[12]{};
    Ray()=default;
    Ray(const camera::Matrix& r,float src,float dst):row{
        r.x.x,r.x.y,r.x.z,src,r.y.x,r.y.y,r.y.z,dst,r.z.x,r.z.y,r.z.z,0}{}
};
struct Constants {
    float w{},h{},ix{},iy{};
    float cols{},rows{},spacing{},phase{};
    float lod{},coarse{},pose{},fast{};
    Ray a,b,am,bm;
};
static_assert(sizeof(Constants)==240);
struct Summary {
    camera::Grid gray;
    std::array<int,64> histogram{};
    vector<uint32_t> colors;
    void sample(D3D11_MAPPED_SUBRESOURCE p,Size sz) {
        gray.resize(sz.w,sz.h);
        colors.resize(size_t(sz.w)*sz.h);
        histogram.fill(0);
        for(int y=0;y<sz.h;y++) {
            auto row=static_cast<const BYTE*>(p.pData)+size_t(y)*p.RowPitch;
            for(int x=0;x<sz.w;x++){
                auto v=row+x*4;
                int i=y*sz.w+x;
                gray.y[i]=BYTE((v[0]+2*int(v[1])+v[2]+2)/4);
                colors[i]=v[0]|(v[1]<<8)|(v[2]<<16);
                ++histogram[(v[0]>>6)+((v[1]>>6)<<2)+((v[2]>>6)<<4)];
            }
        }
    }
};
struct Badge {
    Texture tex;
    Source srv;
    int lastIn{-1},lastOut{-1},lastDpi{};
    Size size;
    void update(Device& d,int in,int out,int dpi){
        if(tex && in==lastIn && out==lastOut && dpi==lastDpi)return;
        if(!tex || dpi!=lastDpi){
            size={MulDiv(162,dpi,96),MulDiv(34,dpi,96)};
            tex=d.image(size); srv=d.source(tex.get());
        }
        lastIn=in;lastOut=out;lastDpi=dpi;
        HDC dc=CreateCompatibleDC(nullptr);
        if(!dc)return;
        AtExit end{[&]{ DeleteDC(dc); }};
        BITMAPINFO fmt{};auto& h=fmt.bmiHeader;
        h.biSize=sizeof h;h.biWidth=size.w;h.biHeight=-size.h;
        h.biPlanes=1;h.biBitCount=32;
        void* data=nullptr;
        auto bmp=CreateDIBSection(dc,&fmt,DIB_RGB_COLORS,&data,nullptr,0);
        if(!bmp)return;
        auto oldBmp=SelectObject(dc,bmp);
        AtExit release{[&]{SelectObject(dc,oldBmp);DeleteObject(bmp);}};
        std::fill_n(static_cast<uint32_t*>(data),size.pixels(),0x00132139u);
        auto font=CreateFontW(-MulDiv(17,dpi,96),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
        auto old=SelectObject(dc,font);
        SetBkMode(dc,TRANSPARENT);
        auto label=[&](int left,int right,COLORREF color,const wstring& str){
            RECT r{MulDiv(left,dpi,96),0,MulDiv(right,dpi,96),size.h-1};
            SetTextColor(dc,color);
            DrawTextW(dc,str.c_str(),-1,&r,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
        };
        label(3,52,RGB(236,242,251),to_wstring(in));
        label(50,75,RGB(163,192,244),L"→");
        label(75,121,RGB(114,191,255),to_wstring(out));
        label(117,156,RGB(232,238,245),L"FPS");
        GdiFlush();
        d.dc->UpdateSubresource(tex.get(),0,nullptr,data,size.w*4,0);
        SelectObject(dc,old);DeleteObject(font);
    }
};
}
struct Interpolator::Data {
    Device& d;
    Options o;
    Size size,probe;
    int mip{},levels{},pitch{},percent{};
    bool previous{},ready{},easy{},canTurn{},usedTurn{},lighting{};
    camera::Estimate pose;
    static constexpr int radius=512;
    Texture scores,readScores;
    Target scoresView;
    std::array<Summary,2> summary;
    Layer before,after,incoming;
    Summary scratch;
    vector<Layer> field;
    Texture staging;
    com_ptr<ID3D11VertexShader> triangle;
    com_ptr<ID3D11SamplerState> filter;
    com_ptr<ID3D11Buffer> buffer;
    Shader original,find,frame,stamp,measure;
    Constants k;
    Badge label;
    Data(Device& device,const Options& opts):d(device),o(opts){
        check_hresult(d.gpu->CreateVertexShader(lv_triangle,sizeof lv_triangle,nullptr,triangle.put()));
        auto compile=[&](auto& shader,const auto& code){
            check_hresult(d.gpu->CreatePixelShader(code,sizeof(code),nullptr,shader.put()));
        };
        compile(original,lv_realFrame);compile(find,lv_locate);compile(frame,lv_synth);compile(stamp,lv_badge);compile(measure,lv_shiftCost);
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU=sampler.AddressV=sampler.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.MaxLOD=D3D11_FLOAT32_MAX;
        sampler.ComparisonFunc=D3D11_COMPARISON_NEVER;
        check_hresult(d.gpu->CreateSamplerState(&sampler,filter.put()));
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof k;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        check_hresult(d.gpu->CreateBuffer(&desc,nullptr,buffer.put()));
    }
    void textures(bool limited) {
        easy=limited;
        percent=o.analysis>0?o.analysis:(limited?50:(o.quality==Quality::Fine?100:(size.w>2150?75:100)));
        pitch=std::clamp((600+percent/2)/percent,6,16);
        ready=false;
        field.clear();
        for(int level=0;level<levels;level++){
            const int step=pitch<<level;
            Layer l;
            l.size={(size.w+step-1)/step,(size.h+step-1)/step};
            l.tex=d.image(l.size,DXGI_FORMAT_R16G16B16A16_FLOAT,D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET);
            l.srv=d.source(l.tex.get());l.rtv=d.target(l.tex.get());
            field.push_back(std::move(l));
            if(field.back().size.w<=8 || field.back().size.h<=5)break;
        }
    }
    void reset(Size s){
        if(!s.valid())fail(L"窗口尺寸超出支持范围，请调整窗口大小。");
        d.dc->ClearState();
        size=s;levelReset();
        mip=0;
        while((std::max(size.w,size.h)>>mip)>430 && (std::min(size.w,size.h)>>(mip+1))>=60)++mip;
        levels=std::max(mip+1,std::min(size.w,size.h)>=640?6:5);
        probe={s.w>>mip,s.h>>mip};
        incoming=before=after=Layer{};
        for(auto* l:{&before,&after,&incoming}){
            l->size=size;
            l->tex=d.image(size,bgra,D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET,levels);
            l->srv=d.source(l->tex.get());
        }
        staging=d.image(probe,bgra,0,1,true);
        textures(o.quality==Quality::Fast);
        k={};
        k.w=float(s.w);k.h=float(s.h);k.ix=1.f/k.w;k.iy=1.f/k.h;
    }
    void levelReset(){previous=ready=canTurn=usedTurn=false;pose={};}
    Change accept(ID3D11Texture2D* src,const RECT& area,bool discontinuity){
        if(discontinuity)levelReset();
        const Size sz{width(area),height(area)};
        if(sz!=size)reset(sz);
        D3D11_TEXTURE2D_DESC desc{};src->GetDesc(&desc);
        if(area.left<0 || area.top<0 || UINT(area.right)>desc.Width || UINT(area.bottom)>desc.Height ||
           desc.Format!=bgra)fail(L"输入画面格式或范围发生变化，请重新选择窗口。");
        D3D11_BOX box{UINT(area.left),UINT(area.top),0,UINT(area.right),UINT(area.bottom),1};
        d.dc->CopySubresourceRegion(incoming.tex.get(),0,0,0,0,src,0,&box);
        d.dc->GenerateMips(incoming.srv.get());
        d.dc->CopySubresourceRegion(staging.get(),0,0,0,0,incoming.tex.get(),mip,nullptr);
        Summary& a=summary[0];Summary& b=summary[1];
        {
            D3D11_MAPPED_SUBRESOURCE mapped{};
            check_hresult(d.dc->Map(staging.get(),0,D3D11_MAP_READ,0,&mapped));
            AtExit release{[&]{d.dc->Unmap(staging.get(),0);}};
            scratch.sample(mapped,probe);
        }
        // WGC may deliver the same frame again before all phases of a pair
        // have been presented. Keep the prior two live textures in that case.
        if(previous && b.colors==scratch.colors)return Change::Still;
        std::swap(before,after);std::swap(after,incoming);
        std::swap(a,b);std::swap(b,scratch);
        ready=usedTurn=canTurn=false;
        if(!previous){previous=true;return Change::Initial;}
        int active=0,large=0;
        int64_t difference=0,drift=0;
        int n=int(b.gray.y.size());
        for(int j=0;j<n;j++){
            int x=std::abs(int(a.gray.y[j])-b.gray.y[j]);
            active+=x>12;large+=x>38;difference+=x;
        }
        for(int j=0;j<64;j++)drift+=std::abs(a.histogram[j]-b.histogram[j]);
        lighting=false;
        if((drift>n*.68 && difference>n*32 && large>n*.24) ||
           (large>n*.82 && difference>n*103) || (drift>n*1.75 && difference>n*18)){
            // A flash or rapid exposure shift may change the colour histogram
            // while retaining most of the scene. Check the direction of the
            // change and require correlated structure in both images.
            double x=0,y=0,xx=0,yy=0,xy=0;
            for(int i=0;i<n;++i){
                int u=a.gray.y[i],v=b.gray.y[i];
                x+=u;y+=v;xx+=u*u;yy+=v*v;xy+=u*v;
            }
            const double varA=xx-x*x/n,varB=yy-y*y/n,cov=xy-x*y/n;
            lighting=std::abs(x-y)>.74*difference && std::min(varA,varB)>n*225.
                && cov>.48*std::sqrt(varA*varB);
            pose={};
            if(!lighting)return Change::Transition;
            canTurn=false;
            return Change::Normal;
        }
        canTurn=o.camera && active>n/10 && probe.w>=100 && probe.h>=70;
        return Change::Normal;
    }

    void project(Ray& a,Ray& b,float phase)const{
        const auto& m=pose.model;
        auto axis=m.r.log();
        float current=m.focal*std::pow(m.zoom,phase);
        a=Ray(camera::Matrix::turn(axis*(-phase)),current,m.focal);
        b=Ray(camera::Matrix::turn(axis*(1-phase)),current,m.focal*m.zoom);
    }
    void pass(ID3D11RenderTargetView* out,Size extent,ID3D11PixelShader* ps,
              ID3D11ShaderResourceView* fieldInput=nullptr,int x=0,int y=0,bool hud=false){
        auto* dc=d.dc.get();
        D3D11_VIEWPORT vp{float(x),float(y),float(extent.w),float(extent.h),0,1};
        dc->RSSetViewports(1,&vp);
        dc->OMSetRenderTargets(1,&out,nullptr);
        dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        dc->VSSetShader(triangle.get(),nullptr,0);
        dc->PSSetShader(ps,nullptr,0);
        ID3D11ShaderResourceView* images[]{hud?nullptr:before.srv.get(),hud?label.srv.get():after.srv.get(),fieldInput};
        dc->PSSetShaderResources(0,3,images);
        auto sampler=filter.get();dc->PSSetSamplers(0,1,&sampler);
        dc->UpdateSubresource(buffer.get(),0,nullptr,&k,0,0);
        auto buf=buffer.get();dc->PSSetConstantBuffers(0,1,&buf);
        dc->Draw(3,0);
        ID3D11ShaderResourceView* none[3]{};
        dc->PSSetShaderResources(0,3,none);
        dc->OMSetRenderTargets(0,nullptr,nullptr);
    }
    bool scrolling(){
        int axis=camera::scrollAxis(summary[0].gray,summary[1].gray);
        if(!axis)return false;
        const Size line{2*radius+1,1};
        if(!scores) {
            scores=d.image(line,DXGI_FORMAT_R32_FLOAT,D3D11_BIND_RENDER_TARGET);
            readScores=d.image(line,DXGI_FORMAT_R32_FLOAT,0,1,true);
            scoresView=d.target(scores.get());
        }
        k.am.row[0]=axis==1?1.f:0.f;
        k.am.row[1]=axis==2?1.f:0.f;
        k.am.row[2]=float(radius);
        pass(scoresView.get(),line,measure.get());
        d.dc->CopyResource(readScores.get(),scores.get());
        D3D11_MAPPED_SUBRESOURCE m{};
        check_hresult(d.dc->Map(readScores.get(),0,D3D11_MAP_READ,0,&m));
        AtExit release{[&]{d.dc->Unmap(readScores.get(),0);}};
        auto costs=static_cast<const float*>(m.pData);
        int at=int(std::min_element(costs,costs+line.w)-costs);
        if(at==radius || costs[at]>.16f)return false;
        float alternate=1.f;
        for(int i=0;i<line.w;i++)if(abs(i-at)>1)alternate=std::min(alternate,costs[i]);
        if(costs[at]>.75f*alternate || alternate<.0015f)return false;
        k.am.row[0]*=at-radius;
        k.am.row[1]*=at-radius;
        return true;
    }
    bool analyze(){
        if(ready)return usedTurn;
        if(lighting){
            k.pose=-1.f;ready=true;pose={};
            return false;
        }
        if(canTurn && scrolling()){
            pose={};k.pose=2.f;
            ready=true;return false;
        }
        if(canTurn){
            pose=camera::fit(summary[0].gray,summary[1].gray,pose.valid?&pose.model:nullptr,easy);
            usedTurn=pose.valid && pose.improvement>.36f && pose.votes>=8 && pose.coverage>.53f;
        }else pose={};
        k.pose=usedTurn?1.f:0.f;
        if(usedTurn)project(k.am,k.bm,.5f);
        k.fast=easy?1.f:0.f;
        k.phase=.5f;
        ID3D11ShaderResourceView* input=nullptr;
        k.cols=k.rows=1;
        const float sampling=std::log2(100.f/percent);
        for(int i=int(field.size())-1;i>=0;i--){
            auto& level=field[i];
            k.lod=std::min(float(levels-1),float(i)+sampling);
            k.coarse=input?0.f:1.f;
            k.spacing=float(pitch<<i);
            pass(level.rtv.get(),level.size,find.get(),input);
            input=level.srv.get();k.cols=float(level.size.w);k.rows=float(level.size.h);
        }
        ready=true;
        return usedTurn;
    }
    void draw(ID3D11RenderTargetView* out,float p){
        if(p>=.9999f || !ready)pass(out,size,original.get());
        else {
            k.phase=p;
            if(usedTurn)project(k.a,k.b,p);
            pass(out,size,frame.get(),field.front().srv.get());
        }
    }
    void hud(ID3D11RenderTargetView* out,int in,int fps,int dpi){
        if(!o.hud || size.w<210 || size.h<80)return;
        label.update(d,in,fps,std::clamp(dpi,96,std::min(192,(size.w-32)*96/162)));
        if(!label.tex)return;
        auto base=k;
        k.w=float(label.size.w);k.h=float(label.size.h);
        pass(out,label.size,stamp.get(),nullptr,12,12,true);
        k=base;
    }
};
Interpolator::Interpolator(Device& dev,const Options& opt):s(std::make_unique<Data>(dev,opt)){}
Interpolator::~Interpolator()=default;
void Interpolator::reset(Size size){s->reset(size);}
void Interpolator::lightweight(bool enabled){if(s->easy!=enabled)s->textures(enabled);}
Change Interpolator::accept(ID3D11Texture2D* src,const RECT& region,bool discontinuity){return s->accept(src,region,discontinuity);}
bool Interpolator::analyze(){return s->analyze();}
void Interpolator::draw(ID3D11RenderTargetView* out,float phase){s->draw(out,phase);}
void Interpolator::hud(ID3D11RenderTargetView* out,int input,int output,int dpi){s->hud(out,input,output,dpi);}
bool Interpolator::turning()const{return s->usedTurn;}
bool Interpolator::light()const{return s->easy;}
int Interpolator::scale()const{return s->percent;}
Size Interpolator::size()const{return s->size;}
}
