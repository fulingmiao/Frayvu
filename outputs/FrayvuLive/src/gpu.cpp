#include "gpu.hpp"
#include "camera.hpp"
#include "triangle.h"
#include "locate.h"
#include "synth.h"
#include "realFrame.h"
#include "badge.h"
#include "shiftCost.h"
#include "fixedMask.h"
#include "restoreDetail.h"
#include "details.hpp"
#include "scatterPS.h"
#include "scatterVS.h"
#include "endpointFlow.h"

namespace live {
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
    float fit{},stableCamera{},padding{},hasHistory{};
    float pathW{},pathH{},pathStep{},dense{};
};
static_assert(sizeof(Constants)==272);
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
    Layer before,after,incoming,overlay,previousOverlay;
    bool trustOverlay{},continuing{};
    Summary scratch;
    vector<Layer> field;
    Texture staging;
    com_ptr<ID3D11VertexShader> triangle;
    com_ptr<ID3D11SamplerState> filter;
    com_ptr<ID3D11Buffer> buffer;
    Shader original,find,frame,stamp,measure,stationary,recover;
    detail::Tracker tracker;
    com_ptr<ID3D11BlendState> blend,additive;
    vector<Layer> directions;
    Layer paths;
    com_ptr<ID3D11VertexShader> scatter;
    Shader motion,splat;
    Constants k;
    Badge label;
    Data(Device& device,const Options& opts):d(device),o(opts){
        check_hresult(d.gpu->CreateVertexShader(lv_triangle,sizeof lv_triangle,nullptr,triangle.put()));
        auto compile=[&](auto& shader,const auto& code){
            check_hresult(d.gpu->CreatePixelShader(code,sizeof(code),nullptr,shader.put()));
        };
        compile(original,lv_realFrame);compile(find,lv_locate);compile(frame,lv_synth);compile(stamp,lv_badge);compile(measure,lv_shiftCost);
        compile(stationary,lv_fixedMask);
        compile(recover,lv_restoreDetail);
        D3D11_BLEND_DESC over{};
        auto& rt=over.RenderTarget[0];
        rt.BlendEnable=TRUE;
        rt.SrcBlend=D3D11_BLEND_SRC_ALPHA;rt.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;
        rt.BlendOp=rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;
        rt.SrcBlendAlpha=D3D11_BLEND_ZERO;rt.DestBlendAlpha=D3D11_BLEND_ONE;
        rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
        check_hresult(d.gpu->CreateBlendState(&over,blend.put()));
        rt.SrcBlend=rt.DestBlend=rt.SrcBlendAlpha=rt.DestBlendAlpha=D3D11_BLEND_ONE;
        check_hresult(d.gpu->CreateBlendState(&over,additive.put()));
        compile(motion,lv_endpointFlow);compile(splat,lv_scatterPS);
        check_hresult(d.gpu->CreateVertexShader(lv_scatterVS,sizeof lv_scatterVS,nullptr,scatter.put()));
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
        if(limited){directions.clear();paths=Layer{};tracker.clear();}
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
    void reset(Size s,bool borrowed=false){
        if(!s.valid())fail(tr(L"窗口尺寸超出支持范围，请调整窗口大小。"));
        if(!borrowed)d.dc->ClearState();
        size=s;levelReset();
        mip=0;
        while((std::max(size.w,size.h)>>mip)>430 && (std::min(size.w,size.h)>>(mip+1))>=60)++mip;
        levels=std::max(mip+1,std::min(size.w,size.h)>=640?6:5);
        probe={s.w>>mip,s.h>>mip};
        incoming=before=after=Layer{};
        if(!borrowed)for(auto* l:{&before,&after,&incoming}){
            l->size=size;
            l->tex=d.image(size,bgra,D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET,levels);
            l->srv=d.source(l->tex.get());
        }
        overlay=previousOverlay=Layer{};
        directions.clear();paths=Layer{};
        trustOverlay=false;
        staging=d.image(probe,bgra,0,1,true);
        textures(o.quality==Quality::Fast);
        k={};
        k.w=float(s.w);k.h=float(s.h);k.ix=1.f/k.w;k.iy=1.f/k.h;
    }
    void levelReset(){previous=ready=canTurn=usedTurn=trustOverlay=false;pose={};}
    Change accept(ID3D11Texture2D* src,const RECT& area,bool discontinuity){
        if(discontinuity)levelReset();
        const Size sz{width(area),height(area)};
        if(sz!=size || !incoming.tex)reset(sz);
        D3D11_TEXTURE2D_DESC desc{};src->GetDesc(&desc);
        if(area.left<0 || area.top<0 || UINT(area.right)>desc.Width || UINT(area.bottom)>desc.Height ||
           desc.Format!=bgra)fail(tr(L"输入画面格式或范围发生变化，请重新选择窗口。"));
        D3D11_BOX box{UINT(area.left),UINT(area.top),0,UINT(area.right),UINT(area.bottom),1};
        d.dc->CopySubresourceRegion(incoming.tex.get(),0,0,0,0,src,0,&box);
        d.dc->GenerateMips(incoming.srv.get());
        return classify(incoming.tex.get(),true);
    }
    Change acceptDecoded(ID3D11ShaderResourceView* input,bool discontinuity){
        // The recorder owns both full-size textures. Only read their tiny
        // analysis mip, without allocating or copying another capture ring.
        com_ptr<ID3D11Resource> resource;
        input->GetResource(resource.put());
        D3D11_TEXTURE2D_DESC desc{};
        resource.as<ID3D11Texture2D>()->GetDesc(&desc);
        Size sz{int(desc.Width),int(desc.Height)};
        if(sz!=size || incoming.tex)reset(sz,true);
        if(discontinuity)levelReset();
        if(desc.Format!=bgra || desc.MipLevels<UINT(levels) || desc.ArraySize!=1 || desc.SampleDesc.Count!=1)
            fail(tr(L"解码画面格式或纹理层级不匹配。"));
        incoming.srv.copy_from(input);
        return classify(resource.get(),false);
    }
    Change classify(ID3D11Resource* source,bool checkRepeat){
        d.dc->CopySubresourceRegion(staging.get(),0,0,0,0,source,mip,nullptr);
        Summary& a=summary[0];Summary& b=summary[1];
        {
            D3D11_MAPPED_SUBRESOURCE mapped{};
            check_hresult(d.dc->Map(staging.get(),0,D3D11_MAP_READ,0,&mapped));
            AtExit release{[&]{d.dc->Unmap(staging.get(),0);}};
            scratch.sample(mapped,probe);
        }
        // WGC may deliver the same frame again before all phases of a pair
        // have been presented. Keep the prior two live textures in that case.
        if(checkRepeat && previous && b.colors==scratch.colors)return Change::Still;
        std::swap(before,after);std::swap(after,incoming);
        std::swap(a,b);std::swap(b,scratch);
        continuing=ready && previous;
        trustOverlay=ready && usedTurn && k.stableCamera>.5f;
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
        ID3D11ShaderResourceView* images[]{hud?nullptr:before.srv.get(),hud?label.srv.get():after.srv.get(),fieldInput,
            k.stableCamera>.5f && ps==frame.get()?overlay.srv.get():
            trustOverlay && ps==stationary.get()?previousOverlay.srv.get():nullptr,
            ps==frame.get() && k.dense>.5f?paths.srv.get():nullptr};
        dc->PSSetShaderResources(0,5,images);
        auto sampler=filter.get();dc->PSSetSamplers(0,1,&sampler);
        dc->UpdateSubresource(buffer.get(),0,nullptr,&k,0,0);
        auto buf=buffer.get();dc->PSSetConstantBuffers(0,1,&buf);
        dc->Draw(3,0);
        ID3D11ShaderResourceView* none[5]{};
        dc->PSSetShaderResources(0,5,none);
        dc->OMSetRenderTargets(0,nullptr,nullptr);
    }
    void trajectories(){
        // Honor the manual analysis limit on both flow pyramids.
        const int step=(o.analysis>0 || size.pixels()>4608000) ? pitch : 6;
        if(directions.empty()){
            auto prepare=[&](Layer& l,Size extent){
                l.size=extent;
                l.tex=d.image(extent,DXGI_FORMAT_R16G16B16A16_FLOAT,D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET);
                l.rtv=d.target(l.tex.get());l.srv=d.source(l.tex.get());
            };
            for(int i=0;i<levels;i++){
                int stride=step<<i;
                Size extent{(size.w+stride-1)/stride,(size.h+stride-1)/stride};
                directions.emplace_back();
                prepare(directions.back(),extent);
                if(extent.w<=7 || extent.h<=5)break;
            }
            prepare(paths,directions.front().size);
        }
        auto saved=k;
        ID3D11ShaderResourceView* input=nullptr;
        k.cols=k.rows=1;
        for(int i=int(directions.size())-1;i>=0;--i){
            auto& level=directions[i];
            k.lod=std::min(float(levels-1),float(i)+.75f);
            k.coarse=input?0.f:1.f;
            k.spacing=float(step<<i);
            pass(level.rtv.get(),level.size,motion.get(),input);
            input=level.srv.get();k.cols=float(level.size.w);k.rows=float(level.size.h);
        }
        if(usedTurn){
            auto& m=pose.model;auto axis=m.r.log();
            float focal=m.focal*std::sqrt(m.zoom);
            k.a=Ray(camera::Matrix::turn(axis*.5f),m.focal,focal);
            k.b=Ray(camera::Matrix::turn(axis*(-.5f)),m.focal*m.zoom,focal);
        }
        auto dc=d.dc.get();
        auto extent=paths.size;
        const float clear[4]{};
        dc->ClearRenderTargetView(paths.rtv.get(),clear);
        D3D11_VIEWPORT vp{0,0,float(extent.w),float(extent.h),0,1};
        dc->RSSetViewports(1,&vp);
        auto rtv=paths.rtv.get();
        dc->OMSetRenderTargets(1,&rtv,nullptr);
        dc->OMSetBlendState(additive.get(),nullptr,~0u);
        dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        dc->VSSetShader(scatter.get(),nullptr,0);
        dc->PSSetShader(splat.get(),nullptr,0);
        ID3D11ShaderResourceView* inputs[]{before.srv.get(),after.srv.get(),input};
        dc->VSSetShaderResources(0,3,inputs);
        auto sampler=filter.get();dc->VSSetSamplers(0,1,&sampler);
        dc->UpdateSubresource(buffer.get(),0,nullptr,&k,0,0);
        auto buf=buffer.get();dc->VSSetConstantBuffers(0,1,&buf);
        dc->DrawInstanced(4,UINT(2*extent.pixels()),0,0);
        ID3D11ShaderResourceView* none[3]{};
        dc->VSSetShaderResources(0,3,none);
        dc->OMSetRenderTargets(0,nullptr,nullptr);
        dc->OMSetBlendState(nullptr,nullptr,~0u);
        k=saved;k.dense=1;k.pathW=float(extent.w);k.pathH=float(extent.h);k.pathStep=float(step);
    }
    void classifyOverlay(){
        std::swap(overlay,previousOverlay);
        if(!overlay.tex) {
            overlay.size={(size.w+1)/2,(size.h+1)/2};
            overlay.tex=d.image(overlay.size,bgra,D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE,5);
            overlay.srv=d.source(overlay.tex.get());
            overlay.rtv=d.target(overlay.tex.get());
        }
        k.hasHistory=trustOverlay?1.f:0.f;
        pass(overlay.rtv.get(),overlay.size,stationary.get());
        d.dc->GenerateMips(overlay.srv.get());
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
    bool analyze(POINT scrollOffset){
        if(ready)return usedTurn;
        if(!continuing)tracker.clear();
        k.dense=k.stableCamera=0;
        if(lighting){
            tracker.clear();k.pose=-1.f;ready=true;pose={};
            return false;
        }
        const bool scrolled=scrollOffset.x||scrollOffset.y;
        if(scrolled || (canTurn && scrolling())){
            if(scrolled) {
                k.am.row[0]=float(scrollOffset.x);
                k.am.row[1]=float(scrollOffset.y);
            }
            tracker.clear();pose={};k.pose=2.f;
            ready=true;return false;
        }
        if(canTurn){
            pose=camera::fit(summary[0].gray,summary[1].gray,pose.valid?&pose.model:nullptr,easy);
            usedTurn=pose.valid && pose.improvement>.36f && pose.votes>=8 && pose.coverage>.53f;
        }else pose={};
        k.pose=usedTurn?1.f:0.f;
        if(usedTurn)project(k.am,k.bm,.5f);
        k.fast=easy?1.f:0.f;
        k.fit=usedTurn?pose.improvement:0;
        // The endpoint flow uses transforms between the captured images.
        // Keep strong camera reprojection and the screen-space mask for
        // pairs with good support across a large part of the image.
        if(usedTurn){
            Ray identity;
            project(k.a,identity,1.f);
            project(identity,k.b,0.f);
            if(k.fit>.72f && pose.coverage>.74f){
                k.stableCamera=1.f;
                classifyOverlay();
            }
        }
        if(!easy && k.fit<.65f)trajectories();
        if(!easy && k.fit<.60f && probe.w>100 && probe.pixels()<=180000)
            tracker.match(summary[0].colors,summary[1].colors,probe);
        else tracker.clear();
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
    void details(ID3D11RenderTargetView* out,float phase){
        if(tracker.valid.empty())return;
        auto save=k;
        k.cols=float(probe.w);k.rows=float(probe.h);
        auto& context=d.dc;
        context->OMSetBlendState(blend.get(),nullptr,~0u);
        for(auto& track:tracker.valid) {
            const auto& l=track.a;const auto& r=track.b;
            float length=(1-phase)*l.length+phase*r.length;
            float halfWidth=(1-phase)*l.width+phase*r.width;
            auto prep=[&](Ray& t,const detail::Mark& m){
                auto a=t.row;
                a[0]=m.x;a[1]=m.y;a[2]=std::cos(m.theta);a[3]=std::sin(m.theta);
                a[4]=track.tracked?m.length:0.f;
                a[5]=std::clamp((m.width+.28f)/(halfWidth+.28f),.58f,1.75f);
                a[6]=m.u/m.strength;a[7]=m.v/m.strength;
            };
            prep(k.a,l);prep(k.b,r);
            float theta=(1-phase)*l.theta+phase*r.theta;
            auto a=k.am.row;
            float acceleration=.5f*phase*(phase-1);
            a[0]=(1-phase)*l.x+phase*r.x+acceleration*track.ax;
            a[1]=(1-phase)*l.y+phase*r.y+acceleration*track.ay;
            a[2]=std::cos(theta);a[3]=std::sin(theta);a[4]=length*2.15f+.7f;a[5]=halfWidth*2.3f+.66f;
            // Foreshortening and transient occlusions move a component's
            // centroid along its axis. Translation in the normal direction
            // is much better constrained than the apparent length.
            float along=(r.x-l.x)*a[2]+(r.y-l.y)*a[3];
            float slide=std::clamp(along,-length,length)*.74f;
            k.a.row[0]+=phase*slide*k.a.row[2];
            k.a.row[1]+=phase*slide*k.a.row[3];
            k.b.row[0]-=(1-phase)*slide*k.b.row[2];
            k.b.row[1]-=(1-phase)*slide*k.b.row[3];
            a[4]*=1.6f;
            // An almost stationary or nearly axial stroke already survives
            // the base warp. Avoid a redundant blend over UI and small text.
            float speed=std::abs((k.b.row[1]-k.a.row[1])*a[2]-(k.b.row[0]-k.a.row[0])*a[3]);
            float threshold=std::max(4.7f,std::max(k.cols*.018f,a[5]*2.2f));
            if(speed<threshold)continue;
            a[6]=track.quality;
            a[7]=speed/threshold;
            float dx=std::abs(a[2])*a[4]+std::abs(a[3])*a[5],dy=std::abs(a[3])*a[4]+std::abs(a[2])*a[5];
            int left=std::max(0,int((a[0]-dx)*k.w/k.cols)),top=std::max(0,int((a[1]-dy)*k.h/k.rows));
            int right=std::min(size.w,int(1+(a[0]+dx)*k.w/k.cols)),bottom=std::min(size.h,int(1+(a[1]+dy)*k.h/k.rows));
            if(right>left && bottom>top)pass(out,{right-left,bottom-top},recover.get(),nullptr,left,top);
        }
        context->OMSetBlendState(nullptr,nullptr,~0u);
        k=save;
    }
    void draw(ID3D11RenderTargetView* out,float p){
        if(p>=.9999f || !ready)pass(out,size,original.get());
        else {
            k.phase=p;
            if(usedTurn){
                project(k.a,k.b,p);
                if(p!=.5f){
                    // The field is defined at t=1/2. Map each output ray
                    // back to that time before looking up residual motion.
                    auto& model=pose.model;
                    float midF=model.focal*std::sqrt(model.zoom);
                    k.am=Ray(camera::Matrix::turn(model.r.log()*(.5f-p)),k.a.row[3],midF);
                }
            }
            pass(out,size,frame.get(),field.front().srv.get());
            details(out,p);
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
Change Interpolator::acceptDecoded(ID3D11ShaderResourceView* input,bool discontinuity){return s->acceptDecoded(input,discontinuity);}
bool Interpolator::analyze(POINT scrollOffset){return s->analyze(scrollOffset);}
void Interpolator::draw(ID3D11RenderTargetView* out,float phase){s->draw(out,phase);}
void Interpolator::hud(ID3D11RenderTargetView* out,int input,int output,int dpi){s->hud(out,input,output,dpi);}
bool Interpolator::turning()const{return s->usedTurn;}
bool Interpolator::light()const{return s->easy;}
int Interpolator::scale()const{return s->percent;}
Size Interpolator::size()const{return s->size;}
}
