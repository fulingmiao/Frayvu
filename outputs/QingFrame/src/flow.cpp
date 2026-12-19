#include "media.hpp"
#include "objects.hpp"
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
}
struct Flow::Impl {
    ID3D11Device* device{};
    ID3D11RenderTargetView* destination{};
    com_ptr<ID3D11DeviceContext> dc;
    com_ptr<ID3D11VertexShader> vertex;
    com_ptr<ID3D11SamplerState> filter;
    com_ptr<ID3D11Buffer> uniform;
    Program direct,solve,blend;
    Surface a,b;
    vector<Surface> levels;
    Sketch current,previous;
    Image lastImage;
    motion::Tracker tracker;
    motion::Hints hints{};
    int count=0;
    bool scene{},prepared{},identical{};
    Dims res{};
    void make(Surface& surface,Dims s,bool rgb) {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=s.w; desc.Height=s.h;
        desc.Format=rgb?DXGI_FORMAT_B8G8R8A8_UNORM:DXGI_FORMAT_R16G16B16A16_FLOAT;
        desc.SampleDesc.Count=desc.ArraySize=1;
        desc.MipLevels=rgb?UINT(levels.size()):1;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
        if (rgb) desc.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
        check_hresult(device->CreateTexture2D(&desc,nullptr,surface.tex.put()));
        check_hresult(device->CreateShaderResourceView(surface.tex.get(),nullptr,surface.read.put()));
        if (!rgb) check_hresult(device->CreateRenderTargetView(surface.tex.get(),nullptr,surface.write.put()));
        surface.size=s;
    }
    void init(CaptureGraph& graph) {
        device=graph.device(); destination=graph.destination();
        device->GetImmediateContext(dc.put());
        res=graph.size();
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
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth=sizeof(Parameters); desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        check_hresult(device->CreateBuffer(&desc,nullptr,uniform.put()));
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
        dc->UpdateSubresource(uniform.get(),0,nullptr,&cb,0,0);
        D3D11_VIEWPORT vp{0,0,float(dim.w),float(dim.h),0,1};
        dc->RSSetViewports(1,&vp);
        dc->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        dc->VSSetShader(vertex.get(),nullptr,0);
        dc->PSSetShader(program.get(),nullptr,0);
        auto* buf=uniform.get(); auto* sam=filter.get();
        dc->PSSetConstantBuffers(0,1,&buf); dc->PSSetSamplers(0,1,&sam);
        ID3D11ShaderResourceView* input[]={a.read.get(),src.read.get(),prior?prior->read.get():nullptr};
        dc->PSSetShaderResources(0,3,input); dc->OMSetRenderTargets(1,&output,nullptr);
        dc->Draw(3,0);
        input[0]=input[1]=input[2]=nullptr;
        dc->PSSetShaderResources(0,3,input); dc->OMSetRenderTargets(0,nullptr,nullptr);
    }
};
Flow::Flow(CaptureGraph& graph) : impl(std::make_unique<Impl>()) {impl->init(graph);}
Flow::~Flow()=default;
void Flow::push(Image im) {
    auto& f=*impl;
    if (im.w!=f.res.w || im.h!=f.res.h || im.bgra.size()<size_t(im.w)*im.h*4)
        fail(L"视频分辨率发生了变化，无法继续补帧。");
    // A static desktop can spend minutes on exactly the same decoded pixels.
    // Reuse the current texture. Exact comparison keeps small pointer changes.
    f.identical=f.count>0 && im.bgra==f.lastImage.bgra;
    if (f.identical) {
        f.scene=f.prepared=false;
        f.tracker.reset();
        return;
    }
    std::swap(f.a,f.b);
    f.previous=f.current;
    f.current.read(im);
    f.scene=f.count>0 && f.current.transition(f.previous);
    if (f.scene) f.tracker.reset();
    f.dc->UpdateSubresource(f.b.tex.get(),0,nullptr,im.bgra.data(),im.w*4,0);
    f.dc->GenerateMips(f.b.read.get());
    f.hints=(f.count>0 && !f.scene)?f.tracker.find(f.lastImage,im):motion::Hints{};
    f.lastImage=std::move(im);
    f.prepared=false;
    ++f.count;
}
bool Flow::cut() const {return impl->scene;}
bool Flow::render(float phase) {
    auto& f=*impl;
    if (f.count<1) fail(L"无法读取补帧所需的画面。");
    // Never invent motion across an abrupt cut or when an actual frame exists.
    if (f.count==1 || phase<=.002f || phase>=.998f || f.scene || f.identical) {
        f.draw(f.destination,f.res,f.direct,f.identical || f.count==1 || phase>=.998f?f.b:f.a,nullptr,0,1);
        return false;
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

