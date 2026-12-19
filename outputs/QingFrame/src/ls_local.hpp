#pragma once
#include "media.hpp"
namespace qf {
// Windows maps the installed DLL only as a data resource. The optional
// provider runs matching GPU shaders without calling the DLL's entry point.
struct EngineInfo {
    fs::path file;
    bool compatible{};
    wstring reason;
};
EngineInfo findLocalEngine(const wstring& chosen);
class LocalFlow {
    struct Driver;
    std::unique_ptr<Driver> driver;
public:
    LocalFlow(CaptureGraph&,const fs::path&,int scale);
    ~LocalFlow();
    void feed(ID3D11ShaderResourceView* frame,bool restart);
    ID3D11ShaderResourceView* make(ID3D11ShaderResourceView* oldFrame,
                                    ID3D11ShaderResourceView* newFrame,float t);
};
}

