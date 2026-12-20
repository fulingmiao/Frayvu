#pragma once
#include "common.hpp"

namespace live {
using Texture=com_ptr<ID3D11Texture2D>;
using Target=com_ptr<ID3D11RenderTargetView>;
using Source=com_ptr<ID3D11ShaderResourceView>;
constexpr auto bgra=DXGI_FORMAT_B8G8R8A8_UNORM;

struct Device {
    com_ptr<ID3D11Device> gpu;
    com_ptr<ID3D11DeviceContext> dc;
    com_ptr<IDXGIFactory2> factory;
    wstring name;
    void init(HMONITOR preferred=nullptr);
    Texture image(Size size,DXGI_FORMAT format=bgra,UINT flags=D3D11_BIND_SHADER_RESOURCE,
                  int levels=1,bool readback=false) const;
    Target target(ID3D11Texture2D* tex) const;
    Source source(ID3D11Texture2D* tex) const;
};
enum class Change { Initial,Still,Normal,Transition };
class Interpolator {
    struct Data;
    std::unique_ptr<Data> s;
public:
    Interpolator(Device& dev,const Options& opt);
    ~Interpolator();
    void reset(Size size);
    void lightweight(bool enabled);
    Change accept(ID3D11Texture2D* capture,const RECT& box,bool discontinuity);
    bool analyze();
    void draw(ID3D11RenderTargetView* out,float phase);
    void hud(ID3D11RenderTargetView* out,int input,int output,int dpi);
    bool turning() const;
    bool light() const;
    int scale() const;
    Size size()const;
};
}
