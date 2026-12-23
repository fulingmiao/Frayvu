#include "media.hpp"
#include "objects.hpp"
#include "ls_local.hpp"
#include "view_motion.hpp"
#include "../../FrayvuLive/src/gpu.hpp"
#include "stationary.h"
#include "expandUI.h"
#include "reproject.h"
#include "residual.h"
#include "endpoint.h"
#include "quad.h"
#include "original.h"
#include "estimate.h"
#include "interpolate.h"

namespace qf {
namespace {
using Tex=com_ptr<ID3D11Texture2D>;
using View=com_ptr<ID3D11ShaderResourceView>;
using TargetView=com_ptr<ID3D11RenderTargetView>;
using Program=com_ptr<ID3D11PixelShader>;
constexpr int tile=6;
// Sample at fixed positions. Hard cuts change the global color distribution
// as well as individual pixels. A pan can change pixels but not the histogram.
struct Sketch {
    static constexpr int cols=96, rows=54, count=cols*rows;
    std::array<int,64> histogram{};
    std::array<std::array<BYTE,3>,count> rgb{};
    void read(const Image& src) {
        histogram.fill(0);
        for(int y=0;y<rows;y++) for(int x=0;x<cols;x++) {
            int ix=(2*x+1)*src.w/(cols*2), iy=(2*y+1)*src.h/(rows*2);
            auto* p=src.bgra.data()+4*(size_t(iy)*src.w+ix);
            rgb[y*cols+x]={p[0],p[1],p[2]};
            histogram[(p[0]>>6)+(p[1]>>6)*4+(p[2]>>6)*16]++;
        }
    }
    bool transition(const Sketch& prev) const {
        int changed=0,total=0,variation=0;
        for(int j=0;j<count;j++) {
            int dist=0;
            for(int ch=0;ch<3;ch++) dist+=abs(int(rgb[j][ch])-int(prev.rgb[j][ch]));
            if(dist>115) changed++;
            total+=dist;
        }
        for(int j=0;j<64;j++) variation+=abs(histogram[j]-prev.histogram[j]);
        return (variation>count*.68 && total>count*98 && changed>count*.26) ||
               (changed>count*.83 && total>count*315);
    }
    // A cut can leave similar block averages on both sides of a letterbox
    // or behind a fixed HUD. Test the original (unfiltered) samples too.
    // Retain exposure ramps only if the scene structure survives the change.
    bool sameExposurePattern(const Sketch& prev) const {
        double a=0,b=0,aa=0,ab=0,bb=0,delta=0;
        for(int j=0;j<count;++j){
            auto luma=[](const std::array<BYTE,3>& p){return (19*p[0]+183*p[1]+54*p[2])/256.;};
            double x=luma(prev.rgb[j]),y=luma(rgb[j]);
            a+=x;b+=y;aa+=x*x;bb+=y*y;ab+=x*y;delta+=std::abs(x-y);
        }
        double va=aa-a*a/count,vb=bb-b*b/count,cov=ab-a*b/count;
        return std::abs(a-b)>.70*delta && std::min(va,vb)>count*225. && cov>.46*std::sqrt(va*vb);
    }
    bool widespread(const Sketch& prev) const {
        int active=0;
        for (int i=0;i<count;i++){
            int sum=0;
            for(int j=0;j<3;j++)sum+=abs(int(rgb[i][j])-prev.rgb[i][j]);
            if(sum>48)active++;
        }
        return active>count/9;
    }
};
struct Surface {
    Tex tex;
    View read;
    TargetView write;
    Dims size{};
};
struct Parameters {
    float width,height,mip,phase,columns,rows,prior,step;
    motion::Hints hints{};
};
using motion::camera::V;
using motion::camera::Matrix;
struct Rays {
    float rows[12]{};
    Rays()=default;
    Rays(const Matrix& a,float f,float dst) :rows{a.x.x,a.x.y,a.x.z,f, a.y.x,a.y.y,a.y.z,dst, a.z.x,a.z.y,a.z.z,0}{}
};
struct TurnData {
    Rays toA,toB,ab,ba;
    float width{},height{},phase{},history{};
    float direction{},padding{},refine{},parallax{};
    Rays older,newer;
    float hasOlder{},hasNewer{},priorScreen{},laterScreen{};
};
static_assert(sizeof(TurnData)==336);
}
struct Flow::Impl {
    ID3D11Device* device{};
    ID3D11RenderTargetView* destination{};
    com_ptr<ID3D11DeviceContext> dc;
    com_ptr<ID3D11VertexShader> vertex;
    com_ptr<ID3D11SamplerState> filter;
    com_ptr<ID3D11Buffer> uniform;
    Program direct,solve,blend;
    Program lockUI,expand,rotate,parallax,trace;
    std::array<std::array<Surface,5>,2> endpoint;
    bool guided{};
    Surface seeds;
    com_ptr<ID3D11Buffer> turnData;
    Surface masks[2];
    std::array<Surface,3> nearField;
    bool turnGuard{true},steadyMask=false;
    motion::camera::Tracker camera;
    motion::camera::Estimate estimate,lastPose,olderPose,futurePose;
    bool futureKnown{},futureTiming{},pastTiming{true};
    Surface a,b;
    Surface older,newer;
    bool canExtend{true},haveOlder{},haveNewer{};
    vector<Surface> levels;
    Sketch current,previous;
    Image lastImage;
    motion::Tracker tracker;
    std::unique_ptr<LocalFlow> external;
    live::Device shared;
    std::unique_ptr<live::Interpolator> detail;
    bool resetDetail{true};
    POINT scroll{};
    Export* report{};
    motion::Hints hints{};
    int count=0;
    bool scene{},prepared{},identical{},layeredScene{};
    Dims res{};
    void make(Surface& surface,Dims s,bool rgb) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=s.w; desc.Height=s.h;
        desc.Format=rgb?DXGI_FORMAT_B8G8R8A8_UNORM:DXGI_FORMAT_R16G16B16A16_FLOAT;
        desc.SampleDesc.Count=desc.ArraySize=1;
        desc.MipLevels=rgb?std::max<UINT>(UINT(levels.size()),std::min(s.w,s.h)>=640?6:5):1;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
        if (rgb) desc.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
        check_hresult(device->CreateTexture2D(&desc,nullptr,surface.tex.put()));
        check_hresult(device->CreateShaderResourceView(surface.tex.get(),nullptr,surface.read.put()));
        if (!rgb) check_hresult(device->CreateRenderTargetView(surface.tex.get(),nullptr,surface.write.put()));
        surface.size=s;
    }
    // Keep only two extra single-level views. At 4K they use a lower mip
    // so their combined cost stays below 18 MiB. A memory-constrained GPU
    // can still finish using the normal pair.
    int historyMip() const {return int64_t(res.w)*res.h>2304000 ? 1 : 0;}
    bool historyView(Surface& surface) {
        if(surface.tex)return true;
        if(!canExtend)return false;
        int shift=historyMip();
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=res.w>>shift;desc.Height=res.h>>shift;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.ArraySize=desc.SampleDesc.Count=desc.MipLevels=1;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        if(FAILED(device->CreateTexture2D(&desc,nullptr,surface.tex.put())) ||
           FAILED(device->CreateShaderResourceView(surface.tex.get(),nullptr,surface.read.put()))) {
            surface={};canExtend=false;
            return false;
        }
        surface.size={int(desc.Width),int(desc.Height)};
        return true;
    }
    static bool usable(const motion::camera::Estimate& pose) {
        return pose.valid && pose.improvement>.62f && pose.coverage>.71f;
    }
    void cacheNext(const Image& frame) {
        if(!futurePose.valid||!historyView(newer))return;
        const BYTE* pixels=frame.bgra.data();
        vector<BYTE> scaled;
        if(historyMip()) {
            try {scaled.resize(size_t(newer.size.w)*newer.size.h*4);}
            catch(const std::bad_alloc&){canExtend=false;return;}
            for(int y=0;y<newer.size.h;y++) {
                auto* dst=scaled.data()+size_t(y)*newer.size.w*4;
                auto* row=pixels+size_t(y)*frame.w*8;
                for(int x=0;x<newer.size.w;++x) {
                    auto* block=row+x*8;
                    for(int j=0;j<4;j++)
                        dst[4*x+j]=BYTE((int(block[j])+block[j+4]+block[frame.w*4+j]+block[frame.w*4+j+4]+2)>>2);
                }
            }
            pixels=scaled.data();
        }
        dc->UpdateSubresource(newer.tex.get(),0,nullptr,pixels,newer.size.w*4,0);
        haveNewer=true;
    }
    void init(CaptureGraph& graph) {
        device=graph.device(); destination=graph.destination();
        device->GetImmediateContext(dc.put());
        res=graph.sourceSize();
        levels.resize(std::min(res.w,res.h)<192?3:std::min(res.w,res.h)<480?4:5);
        for (int i=0;i<int(levels.size());i++) {
            const int spacing=tile<<i;
            make(levels[i],{(res.w+spacing-1)/spacing,(res.h+spacing-1)/spacing},false);
        }
        make(a,res,true); make(b,res,true);
        check_hresult(device->CreateVertexShader(qf_quad,sizeof qf_quad,nullptr,vertex.put()));
        auto create=[&](Program& shader,const auto& bytes) {
            check_hresult(device->CreatePixelShader(bytes,sizeof(bytes),nullptr,shader.put()));
        };
        create(direct,qf_original); create(solve,qf_estimate); create(blend,qf_interpolate);
        create(lockUI,qf_stationary);create(rotate,qf_reproject);
        create(expand,qf_expandUI);create(parallax,qf_residual);create(trace,qf_endpoint);
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth=sizeof(Parameters); desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        check_hresult(device->CreateBuffer(&desc,nullptr,uniform.put()));
        desc.ByteWidth=sizeof(TurnData);
        check_hresult(device->CreateBuffer(&desc,nullptr,turnData.put()));
        D3D11_SAMPLER_DESC sd{};
        sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.ComparisonFunc=D3D11_COMPARISON_NEVER; sd.MaxLOD=D3D11_FLOAT32_MAX;
        check_hresult(device->CreateSamplerState(&sd,filter.put()));
    }
    void draw(ID3D11RenderTargetView* output,Dims dim,const Program& program,
              const Surface& src,const Surface* prior,int mip,float phase) {
        Dims grid=prior?prior->size:Dims{1,1};
        Parameters cb{float(res.w),float(res.h),float(mip),phase,float(grid.w),float(grid.h),prior?1.f:0.f,float(tile)};
        if(program.get()==blend.get()) cb.hints=hints;
        cb.hints.layered=layeredScene && !reliableTurn()?1:0;
        dc->UpdateSubresource(uniform.get(),0,nullptr,&cb,0,0);
        D3D11_VIEWPORT vp{0,0,float(dim.w),float(dim.h),0,1};
        dc->RSSetViewports(1,&vp);
        dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        dc->VSSetShader(vertex.get(),nullptr,0);
        dc->PSSetShader(program.get(),nullptr,0);
        auto* buf=uniform.get(); auto* sam=filter.get();
        dc->PSSetConstantBuffers(0,1,&buf); dc->PSSetSamplers(0,1,&sam);
        bool world=program.get()==rotate.get(),panel=program.get()==expand.get();
        bool history=world || panel || program.get()==lockUI.get();
        ID3D11ShaderResourceView* input[]={a.read.get(),src.read.get(),prior?prior->read.get():nullptr,
                world?masks[0].read.get():panel && steadyMask?masks[1].read.get():nullptr,
                world||panel?nearField.front().read.get():nullptr,world?seeds.read.get():nullptr,
                history && haveOlder?older.read.get():nullptr,history && haveNewer?newer.read.get():nullptr,
                guided && (world || program.get()==parallax.get())?endpoint[0][1].read.get():nullptr,
                guided && (world || program.get()==parallax.get())?endpoint[1][1].read.get():nullptr};
        dc->PSSetShaderResources(0,10,input); dc->OMSetRenderTargets(1,&output,nullptr);
        dc->Draw(3,0);
        input[0]=input[1]=input[2]=input[3]=input[4]=input[5]=input[6]=input[7]=input[8]=input[9]=nullptr;
        dc->PSSetShaderResources(0,10,input); dc->OMSetRenderTargets(0,nullptr,nullptr);
    }
    bool reliableTurn() const {
        if(scene || identical)return false;
        const auto& t=estimate;
        // Impacts can reverse the apparent rotation at each sample. A weak
        // camera fit then moves the player with a distant wall. Keep the
        // screen-space search for this pair unless the fit is decisive.
        if(layeredScene && t.improvement<.50f && t.coverage<.68f &&
           lastPose.votes>=12 && lastPose.improvement>.20f) {
            auto now=t.model.r.log(),before=lastPose.model.r.log();
            float w=now.length(),z=before.length();
            if(z>.007f && w>.009f && now.dot(before)<-.42f*w*z)return false;
        }
        // Translation and rotation together can hide the far plane at a
        // foreground edge. Reserve the wider search for many distributed
        // correspondences, even when fewer of them agree with one depth.
        if(layeredScene && t.votes>=12 && t.votes*9>=t.found && t.model.focal<=1.45f &&
           t.improvement>.235f && t.coverage>.42f && !t.model.variable) {
            float displacement=t.model.r.log().length()*t.model.focal;
            if(displacement>.036f || (displacement>.017f && t.improvement>.355f &&
               t.votes*4>=t.found && t.model.focal>.33f))return true;
        }
        if(!estimate.valid)return false;
        // For short displacements ordinary block motion is a good alternative.
        // Require broader agreement before assuming a rotation. Large viewpoint
        // changes benefit even when some of the near scene has strong parallax.
        const float speed=estimate.model.r.log().length()*estimate.model.focal+.34f*abs(estimate.model.zoom-1.f);
        float confidence=.54f;
        if(speed<.018f)confidence=.69f;
        // Require well distributed feature support before handling a
        // lateral camera move with the wider parallax search.
        else if(speed>.030f && estimate.votes>=12 && estimate.votes*6>=estimate.found)confidence=.389f;
        else if(speed>.060f)confidence=.43f;
        return estimate.improvement>confidence && estimate.coverage>confidence+.09f;
    }
    void rotateView(float phase) {
        auto m=estimate.model;
        V total=m.r.log(),shift=total*phase;
        auto interval=[&](auto& pose){
            auto v=pose.model.r.log();
            float correction=std::clamp(pose.model.focal/m.focal,.8f,1.2f);
            v.x*=correction;v.y*=correction;
            return v;
        };
        // With a look-ahead, the velocities on both sides of a flick
        // distinguish a smooth reversal from a sudden stop. Back off on cuts,
        // irregular intervals and abrupt changes in acceleration.
        bool before=lastPose.valid && pastTiming,after=futurePose.valid && futureTiming;
        V prev=before?total-interval(lastPose):V{};
        V later=after?interval(futurePose)-total:V{};
        if(before || after) {
            V change=before&&after?(prev+later)*.5f:before?prev:later;
            float discontinuity=before&&after?(prev-later).length():0.f;
            float limit=before&&after?.067f:.025f;
            if(change.length()<.105f && change.length()<.72f*total.length()+limit && discontinuity<.07f) {
                float certainty=std::clamp((.07f-discontinuity)/.04f,0.f,1.f);
                shift=shift-change*(certainty*.5f*phase*(1-phase));
            }
        }
        // A sudden input change may occur anywhere between samples. If one
        // neighbour is near rest and the other is already moving, infer the
        // fraction spent at the newer angular velocity on the strongest axis.
        // Do not bend a smooth flick at its apex or fit a cut to this model.
        auto timed=[](const motion::camera::Estimate& pose) {
            if(pose.model.variable || pose.model.focal>1.45f || pose.votes<7)return false;
            // A nearly stationary interval can be too short to warrant
            // reprojection but useful for finding a stop on another axis.
            return usable(pose) || (pose.coverage>.70f &&
                (pose.improvement>.55f || (pose.improvement>.22f &&
                 pose.model.r.log().length()*pose.model.focal<.007f)));
        };
        if(pastTiming && futureTiming && timed(estimate) && timed(lastPose) && timed(futurePose) && timed(olderPose)) {
            V v0=interval(lastPose),v2=interval(futurePose),span=v2-v0;
            float high=std::max({abs(span.x),abs(span.y),abs(span.z)});
            if(high>.064f) {
                auto axis=[&](V w){return high==abs(span.y)?w.y:high==abs(span.x)?w.x:w.z;};
                auto entering=axis(v0-interval(olderPose));
                auto d0=total-v0,d2=v2-total;
                float jumpStrength=std::max(abs(axis(d0)),abs(axis(d2)));
                float mix=axis(d0)/axis(span);
                bool switchDirection=axis(v0)*axis(v2)<0;
                bool fromRest=std::min(abs(axis(v0)),abs(axis(v2)))<high*.16f;
                bool edge=mix<.06f || mix>.94f;
                bool stepped=abs(entering)<jumpStrength*(edge?.24f:.075f);
                bool restarted=abs(axis(v0))<high*.04f && abs(entering)>.4f*high &&
                               high>.21f && entering*axis(v2)>0.f;
                if((fromRest || switchDirection) && (stepped || restarted) && mix>-.05f && mix<1.05f) {
                    mix=std::clamp(mix,0.f,1.f);
                    float dt=phase*(1.f-phase);
                    float jump=-std::min(phase*mix,(1.f-phase)*(1.f-mix));
                    auto correction=[&](float d,float first,float second) {
                        float gain=std::clamp((abs(d)/high-.15f)*4.f,0.f,1.f);
                        float actual=abs(d)>.006f?first/d:mix;
                        if(actual>-.10f && actual<1.1f && abs(actual-mix)<.18f) {
                            if(abs(d)>.01f && abs(first-second)>.008f)gain=1.f;
                        } else gain=0.f;
                        return d*(gain*jump-(1.f-gain)*.25f*dt);
                    };
                    shift=total*phase+V{correction(span.x,d0.x,d2.x),correction(span.y,d0.y,d2.y),
                                        correction(span.z,d0.z,d2.z)};
                }
            }
        }
        Matrix inv=Matrix::turn(shift*(-1.f));
        float f=m.focal,endF=f*m.zoom;
        float z=std::log(m.zoom);
        float drift=0;
        if(before && after && abs(std::log(lastPose.model.zoom)-2*z+std::log(futurePose.model.zoom))<.07f)
            drift=.5f*(std::log(futurePose.model.zoom)-std::log(lastPose.model.zoom));
        float focal=f*std::exp(z*phase-.5f*drift*phase*(1-phase));
        TurnData params{{inv,focal,f},{m.r*inv,focal,endF},{m.r,f,endF},{m.r.transpose(),endF,f},
                        float(res.w),float(res.h),phase,steadyMask?1.f:0.f};
        params.priorScreen=before && haveOlder?1.f:0.f;
        params.laterScreen=after && haveNewer?1.f:0.f;
        if(before && haveOlder && usable(lastPose)) {
            const auto& back=lastPose.model;
            params.older=Rays(back.r.transpose(),back.focal*back.zoom,back.focal);
            params.hasOlder=1;
        }
        if(after && haveNewer && usable(futurePose)) {
            const auto& next=futurePose.model;
            params.newer=Rays(next.r,next.focal,next.focal*next.zoom);
            params.hasNewer=1;
        }
        bool refine=estimate.improvement<.875f || estimate.coverage<.91f;
        params.refine=refine?1.f:0.f;
        params.parallax=estimate.coverage<.79f?std::clamp((.81f-estimate.coverage)*5.f,0.f,1.f):0.f;
        auto* buf=turnData.get();
        dc->UpdateSubresource(buf,0,nullptr,&params,0,0);
        dc->PSSetConstantBuffers(1,1,&buf);
        if (!prepared) {
            guided=false;
            for(auto& mask:masks)if(!mask.tex) {
                D3D11_TEXTURE2D_DESC description{};
                description.Width=res.w;description.Height=res.h;
                description.ArraySize=description.MipLevels=description.SampleDesc.Count=1;
                description.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
                description.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
                check_hresult(device->CreateTexture2D(&description,nullptr,mask.tex.put()));
                check_hresult(device->CreateShaderResourceView(mask.tex.get(),nullptr,mask.read.put()));
                check_hresult(device->CreateRenderTargetView(mask.tex.get(),nullptr,mask.write.put()));
                mask.size=res;
            }
            if(!seeds.tex){
                make(seeds,res,true);
                check_hresult(device->CreateRenderTargetView(seeds.tex.get(),nullptr,seeds.write.put()));
            }
            std::swap(masks[0],masks[1]);
            draw(seeds.write.get(),res,lockUI,b,steadyMask?&masks[1]:nullptr,0,.5f);
            dc->GenerateMips(seeds.read.get());
            // This much smaller search stays near the display plane to find
            // foreground animation that moves independently of the camera.
            Surface* coarse=nullptr;
            for(int i=int(nearField.size())-1;i>=0;--i) {
                auto& dst=nearField[i];
                if(!dst.tex)make(dst,levels[i].size,false);
                draw(dst.write.get(),dst.size,solve,b,coarse,i,.5f);
                coarse=&dst;
            }
            draw(masks[0].write.get(),res,expand,b,&seeds,0,.5f);
            if(refine) {
                // Motion is estimated at the half-time pose. Only this final
                // reprojection changes with the output timestamp.
                TurnData mid=params;
                if(abs(phase-.5f)>.001f) {
                    auto half=Matrix::turn(total*(-.5f));
                    float halfF=std::sqrt(f*endF);
                    mid.toA=Rays(half,halfF,f);mid.toB=Rays(m.r*half,halfF,endF);
                }
                // Large depth changes benefit from two endpoint fields.
                // Each starts at half resolution and stores one vector per
                // tile. Flat views and ordinary desktop captures skip both.
                if(params.parallax>.10f) {
                    for(int side=0;side<2;++side) {
                        mid.direction=side?1.f:-1.f;
                        dc->UpdateSubresource(buf,0,nullptr,&mid,0,0);
                        Surface* prior=nullptr;
                        for(int k=int(levels.size())-1;k>0;--k) {
                            auto& dst=endpoint[side][k];
                            if(!dst.tex)make(dst,levels[k].size,false);
                            draw(dst.write.get(),dst.size,trace,b,prior,k,.5f);
                            prior=&dst;
                        }
                    }
                    guided=true;
                    mid.direction=0;
                }
                dc->UpdateSubresource(buf,0,nullptr,&mid,0,0);
                Surface* last=nullptr;
                int depth=std::min(guided?4:2,int(levels.size())-1);
                for(int i=depth;i>=0;--i) {
                    auto& dst=levels[i];
                    draw(dst.write.get(),dst.size,parallax,b,last,i,.5f);
                    last=&dst;
                }
                if(abs(phase-.5f)>.001f)dc->UpdateSubresource(buf,0,nullptr,&params,0,0);
            }
            prepared=steadyMask=true;
            if(report)report->turns++;
        }
        draw(destination,res,rotate,b,refine?&levels[0]:nullptr,0,phase);
    }
};
Flow::Flow(CaptureGraph& graph,const Options* options,Export* report) : impl(std::make_unique<Impl>()) {
    impl->init(graph);
    impl->report=report;
    if(options)impl->turnGuard=options->turnGuard;
    if (report)report->activeEngine=1;
    if(options && options->engine==1){
        try {
            auto info=findLocalEngine(options->lsFolder);
            if(!info.compatible)fail(info.reason);
            impl->external=std::make_unique<LocalFlow>(graph,info.file,options->flowScale);
            if(report)report->activeEngine=2;
        }catch(...) {
            if(report){report->fallback=describe();report->activeEngine=3;}
        }
    }
    auto& f=*impl;
    // Use the same D3D device and the same two mip chains throughout
    // decoding, interpolation, project composition and NV12 conversion.
    if(!f.external && live::Size{f.res.w,f.res.h}.valid()) {
        f.shared.gpu.copy_from(f.device);
        f.shared.dc=f.dc;
        live::Options config;
        config.camera=f.turnGuard;
        f.detail=std::make_unique<live::Interpolator>(f.shared,config);
    }
}
Flow::~Flow()=default;
Image Flow::push(Image im,bool anticipated) {
    auto& f=*impl;
    if (im.w!=f.res.w || im.h!=f.res.h || im.bgra.size()<size_t(im.w)*im.h*4)
        fail(tr(L"视频分辨率发生了变化，无法继续补帧。"));
    // A static desktop can spend minutes on exactly the same decoded pixels.
    // Reuse the current texture. Exact comparison keeps small pointer changes.
    f.identical=f.count>0 && im.bgra==f.lastImage.bgra;
    if (f.identical) {
        f.scene=f.prepared=false;
        f.futureKnown=false;f.futurePose={};
        f.tracker.reset();
        f.olderPose=f.lastPose=f.estimate={};f.camera.reset();f.steadyMask=false;
        f.resetDetail=true;
        if(f.external)f.external->feed(f.b.read.get(),false);
        return im;
    }
    // An anticipated full-size view is already in GPU memory. History
    // above 2.3 MP only carries the lower mip, so upload the real pixels.
    bool cached=anticipated && f.futureKnown && f.haveNewer && f.historyMip()==0;
    std::swap(f.a,f.b);
    f.previous=f.current;
    f.current.read(im);
    f.scene=f.count>0 && f.current.transition(f.previous);
    f.olderPose=f.pastTiming?f.lastPose:motion::camera::Estimate{};
    f.lastPose=f.estimate;
    f.estimate={};
    if(f.turnGuard && f.count>0 && f.res.w>=300 && f.res.h>=180 && f.current.widespread(f.previous)) {
        f.estimate=f.futureKnown?f.futurePose:f.camera.find(f.lastImage,im);
        if(f.estimate.model.focal>1.45f)f.estimate.valid=false;
        if(f.estimate.valid && f.estimate.improvement>.54f)f.scene=false;
    } else f.camera.reset();
    f.layeredScene=f.estimate.layered;
    f.futureKnown=f.futureTiming=false;f.futurePose={};f.pastTiming=true;
    f.haveOlder=f.haveNewer=false;
    if (!f.reliableTurn())f.steadyMask=false;
    else if(f.count>1 && f.lastPose.valid && f.historyView(f.older)) {
        f.dc->CopySubresourceRegion(f.older.tex.get(),0,0,0,0,f.b.tex.get(),f.historyMip(),nullptr);
        f.haveOlder=true;
    }
    if (f.scene) f.tracker.reset();
    if(cached) f.dc->CopySubresourceRegion(f.b.tex.get(),0,0,0,0,f.newer.tex.get(),0,nullptr);
    else f.dc->UpdateSubresource(f.b.tex.get(),0,nullptr,im.bgra.data(),im.w*4,0);
    f.dc->GenerateMips(f.b.read.get());
    if(f.external)f.external->feed(f.b.read.get(),f.count==0||f.scene);
    else if(f.detail && f.reliableTurn()) {
        // The look-ahead path does not consume Live's motion fields. Skip
        // the probe readback and seed it from the preceding real image once
        // the camera settles. Never reuse a stale overlay or color track.
        f.resetDetail=true;
    }
    else if(f.detail) {
        if(f.count>0 && f.resetDetail)f.detail->acceptDecoded(f.a.read.get(),true);
        auto change=f.detail->acceptDecoded(f.b.read.get(),f.count==0);
        f.resetDetail=false;
        // Correlated changes of exposure are interpolated. Strong global
        // motion can also account for an apparent cut in the thumbnail.
        bool cut=change==live::Change::Transition || (f.scene && !f.current.sameExposurePattern(f.previous));
        f.scene=cut && !(f.estimate.valid && f.estimate.improvement>.54f);
        if(f.scene)f.resetDetail=true;
        f.scroll=f.count>0 && !f.scene?f.tracker.scrollOffset(f.lastImage,im):POINT{};
    }
    else if(f.reliableTurn())f.tracker.reset();
    else f.hints=(f.count>0 && !f.scene)?f.tracker.find(f.lastImage,im,f.layeredScene):motion::Hints{};
    std::swap(f.lastImage,im);
    f.prepared=false;
    ++f.count;
    return im;
}
bool Flow::cut() const {return impl->scene;}
bool Flow::turning() const {return impl->reliableTurn();}
void Flow::anticipate(const Image& image,Tick previous,Tick gap,Tick future) {
    auto& f=*impl;
    f.pastTiming=abs(previous-gap)<gap/8;
    if(!turning() || f.futureKnown || abs(gap-future)>gap/8 || image.w!=f.res.w || image.h!=f.res.h ||
       image.bgra.size()<size_t(image.w)*image.h*4)return;
    Sketch next;next.read(image);
    if(!next.widespread(f.current)||next.transition(f.current))return;
    f.futurePose=f.camera.find(f.lastImage,image);
    f.futureKnown=true;
    if(f.futurePose.model.focal>1.45f)f.futurePose.valid=false;
    f.futureTiming=true;
    f.cacheNext(image);
}
bool Flow::render(float phase) {
    auto& f=*impl;
    if (f.count<1) fail(tr(L"无法读取补帧所需的画面。"));
    // Never invent motion across an abrupt cut or when an actual frame exists.
    if (f.count==1 || phase<=.002f || phase>=.998f || f.scene || f.identical) {
        f.draw(f.destination,f.res,f.direct,f.identical || f.count==1 || phase>=.998f?f.b:f.a,nullptr,0,1);
        return false;
    }
    if (f.reliableTurn()) {
        f.rotateView(phase);
        return true;
    }
    if (f.external) {
        Surface generated;
        generated.read.copy_from(f.external->make(f.a.read.get(),f.b.read.get(),phase));
        f.draw(f.destination,f.res,f.direct,generated,nullptr,0,1);
        if(f.report) f.report->localFrames++;
        return true;
    }
    if(f.detail) {
        if(!f.prepared) {
            if(f.detail->analyze(f.scroll) && f.report)f.report->turns++;
            f.prepared=true;
        }
        f.detail->draw(f.destination,phase);
        return true;
    }
    if (!f.prepared) {
        Surface* prev=nullptr;
        for (int i=int(f.levels.size())-1;i>=0;i--) {
            auto& dst=f.levels[i];
            f.draw(dst.write.get(),dst.size,f.solve,f.b,prev,i,.5f);
            prev=&dst;
        }
        f.prepared=true;
    }
    f.draw(f.destination,f.res,f.blend,f.b,&f.levels[0],0,phase);
    return true;
}
} // namespace qf
