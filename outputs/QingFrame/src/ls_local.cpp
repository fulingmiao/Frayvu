#include "ls_local.hpp"
#include <fstream>
#include <bcrypt.h>
#include <dxgi1_2.h>
#pragma comment(lib, "bcrypt.lib")
namespace qf {
namespace {
using SR=ID3D11ShaderResourceView;
using UAV=ID3D11UnorderedAccessView;
using Sampler=ID3D11SamplerState;
struct Archive {
    HMODULE file{};
    struct Bytecode {const BYTE* data{};DWORD size{};};
    std::array<Bytecode,48> kernels{};
    ~Archive(){if(file)FreeLibrary(file);}
    bool open(const fs::path& name) {
        if (!name.is_absolute() || _wcsicmp(name.filename().c_str(),L"Lossless.dll"))return false;
        file=LoadLibraryExW(name.c_str(),nullptr,LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE|LOAD_LIBRARY_AS_IMAGE_RESOURCE);
        if (!file) return false;
        vector<BYTE> joined;
        joined.reserve(277148);
        for(int id=255;id<=302;id++) {
            if (id>256 && id<280)continue;
            auto entry=FindResourceW(file,MAKEINTRESOURCEW(id),RT_RCDATA);
            if(!entry)return false;
            auto bytes=SizeofResource(file,entry);
            auto blob=static_cast<const BYTE*>(LockResource(LoadResource(file,entry)));
            if(!blob || bytes<64 || bytes>64000 || memcmp(blob,"DXBC",4))return false;
            kernels[id-255]={blob,bytes};
            joined.insert(joined.end(),blob,blob+bytes);
        }
        // SHA-256 of the supported resource ABI on Windows. Only a digest is
        // stored. Nothing is extracted to disk or shipped in the installer.
        constexpr BYTE supported[]={0x98,0x11,0x85,0xfb,0xcc,0x13,0x40,0x60,0x35,0xd7,0xdc,0x19,0x57,0x45,0x70,0x27,
                                    0x1a,0xe6,0xd8,0x1d,0x9e,0xec,0xa9,0xe4,0x22,0x34,0xde,0x14,0x11,0x28,0x29,0x97};
        BYTE hash[32]{};
        return joined.size()==277148 && BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,joined.data(),ULONG(joined.size()),hash,32)==0
            && memcmp(hash,supported,32)==0;
    }
};
fs::path registry(HKEY key,const wchar_t* path,const wchar_t* value) {
    wchar_t s[4096]{};
    DWORD bytes=sizeof s;
    if(RegGetValueW(key,path,value,RRF_RT_REG_SZ,nullptr,s,&bytes)!=ERROR_SUCCESS)return {};
    return fs::path(s);
}
vector<fs::path> locations() {
    vector<fs::path> dirs;
    auto installed=registry(HKEY_LOCAL_MACHINE,L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 993090",L"InstallLocation");
    if(!installed.empty())dirs.push_back(installed);
    auto steam=registry(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",L"SteamPath");
    if(steam.empty())steam=registry(HKEY_LOCAL_MACHINE,L"SOFTWARE\\WOW6432Node\\Valve\\Steam",L"InstallPath");
    if (!steam.is_absolute())return dirs;
    auto add=[&](const fs::path& p){
        if(p.is_absolute())dirs.push_back(p/L"steamapps"/L"common"/L"Lossless Scaling");
    };
    add(steam);
    std::ifstream file(steam/L"steamapps"/L"libraryfolders.vdf",std::ios::binary);
    std::string line;
    for (int k=0;k<8192 && std::getline(file,line);k++) {
        size_t key=line.find("\"path\"");
        if(key==std::string::npos)continue;
        size_t p=line.find('"',key+6),end=line.rfind('"');
        if (p==std::string::npos || end<=p+1 || end-p>4096)continue;
        std::string directory;
        for(size_t i=p+1;i<end;i++){
            directory+=line[i];
            if(line[i]=='\\' && line[i+1]=='\\')i++;
        }
        try{add(fs::path(winrt::to_hstring(directory).c_str()));}catch(...){}
    }
    return dirs;
}
struct Plane {
    Dims size{};
    com_ptr<ID3D11ShaderResourceView> srv;
    com_ptr<ID3D11UnorderedAccessView> uav;
    operator SR*()const{return srv.get();}
    UAV* dst()const{return uav.get();}
};
struct Twin { Plane left,right; };
struct Band {
    Plane gray,mask,velocity;
    std::array<Twin,3> memory;
    std::array<Plane,2> half;
    std::array<Plane,5> exchange;
    std::array<Plane,2> extra;
};
struct Constants {
    UINT origin[2]{},top{},beginDetail{},colorspace{},wide{};
    float inverseScale{1},phase{.5f},threshold{.5f},pad[3]{};
};
static_assert(sizeof(Constants)==48);
}
EngineInfo findLocalEngine(const wstring& chosen) {
    try {
        auto dirs=chosen.empty()?locations():vector<fs::path>{fs::path(chosen)};
        EngineInfo result{{},false,L"未找到安装目录"};
        for(auto& dir:dirs) {
            if (!_wcsicmp(dir.filename().c_str(),L"Lossless.dll"))dir=dir.parent_path();
            auto dll=dir/L"Lossless.dll";
            std::error_code ec;
            if (!fs::is_regular_file(dll,ec) || !fs::is_regular_file(dir/L"LosslessScaling.exe",ec))continue;
            Archive files;
            if(files.open(dll)) return {dll,true,L"LSFG 3.1 可用"};
            result={dll,false,L"版本不兼容或无法读取"};
        }
        return result;
    }catch(...){return {{},false,L"找不到可用的本机引擎"};}
}

struct LocalFlow::Driver {
    ID3D11Device* device{};
    com_ptr<ID3D11DeviceContext> dc;
    com_ptr<Sampler> dark,pale,clamp;
    com_ptr<ID3D11Buffer> uniform;
    std::array<com_ptr<ID3D11ComputeShader>,48> shaders;
    std::array<Band,7> bands;
    Plane empty,output;
    Constants cfg{};
    int current{-1};
    bool detected{};
    static constexpr auto rgba=DXGI_FORMAT_R8G8B8A8_UNORM;
    static constexpr auto one=DXGI_FORMAT_R8_UNORM;
    static constexpr auto motion=DXGI_FORMAT_R16G16B16A16_FLOAT;
    Plane surface(Dims extent,DXGI_FORMAT format=rgba) const {
        D3D11_TEXTURE2D_DESC create{};
        create.Width=std::max(1,extent.w);create.Height=std::max(1,extent.h);
        create.MipLevels=create.ArraySize=create.SampleDesc.Count=1;
        create.Format=format;
        create.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
        com_ptr<ID3D11Texture2D> tex;
        check_hresult(device->CreateTexture2D(&create,nullptr,tex.put()));
        Plane result;
        result.size={int(create.Width),int(create.Height)};
        check_hresult(device->CreateShaderResourceView(tex.get(),nullptr,result.srv.put()));
        check_hresult(device->CreateUnorderedAccessView(tex.get(),nullptr,result.uav.put()));
        return result;
    }
    void start(CaptureGraph& graph,const fs::path& file,int scale) {
        device=graph.device();
        com_ptr<IDXGIDevice> dx;
        check_hresult(device->QueryInterface(IID_PPV_ARGS(dx.put())));
        com_ptr<IDXGIAdapter> adapter;
        check_hresult(dx->GetAdapter(adapter.put()));
        DXGI_ADAPTER_DESC1 details{};
        check_hresult(adapter.as<IDXGIAdapter1>()->GetDesc1(&details));
        if(details.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)fail(L"当前为软件渲染，LSFG 需要可用的硬件显卡。");
        device->GetImmediateContext(dc.put());
        Archive archive;
        if(!archive.open(file))fail(L"本机 LSFG 资源不匹配。");
        for(size_t i=0;i<shaders.size();i++){
            auto code=archive.kernels[i];
            if(code.data)check_hresult(device->CreateComputeShader(code.data,code.size,nullptr,shaders[i].put()));
        }
        D3D11_SAMPLER_DESC desc{};
        desc.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        desc.AddressU=desc.AddressV=desc.AddressW=D3D11_TEXTURE_ADDRESS_BORDER;
        desc.MaxLOD=D3D11_FLOAT32_MAX;desc.ComparisonFunc=D3D11_COMPARISON_NEVER;
        check_hresult(device->CreateSamplerState(&desc,dark.put()));
        for(float& v:desc.BorderColor)v=1;
        check_hresult(device->CreateSamplerState(&desc,pale.put()));
        desc.AddressU=desc.AddressV=desc.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        check_hresult(device->CreateSamplerState(&desc,clamp.put()));
        D3D11_BUFFER_DESC uniformDesc{};
        uniformDesc.ByteWidth=sizeof(Constants);
        uniformDesc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        check_hresult(device->CreateBuffer(&uniformDesc,nullptr,uniform.put()));
        auto size=graph.size();
        float ratio=std::clamp(scale*.01f,.25f,1.f);
        auto w=int(size.w*ratio),h=int(size.h*ratio);
        if (std::min(w,h)<128) {
            if(std::min(size.w,size.h)<128) fail(L"LSFG 需要短边至少为 128 像素。");
            ratio=1;w=size.w;h=size.h;
        }
        cfg.inverseScale=1.f/ratio;
        empty=surface({1,1},motion);
        const float zero[4]={};
        dc->ClearUnorderedAccessViewFloat(empty.dst(),zero);
        output=surface(size);
        Dims maskSize{(w+3)/4,(h+3)/4};
        for(int i=0;i<7;i++) {
            auto& b=bands[i];
            Dims full{w>>i,h>>i};
            Dims half{(full.w+1)/2,(full.h+1)/2};
            Dims grid{(full.w+3)/4,(full.h+3)/4};
            b.gray=surface(full,one);
            if (i<6)b.mask=surface({maskSize.w>>i,maskSize.h>>i},one);
            b.velocity=surface(grid,motion);
            for (auto& p:b.memory){p.left=surface(grid);p.right=surface(grid);}
            for (auto& p:b.half)p=surface(half);
            for (auto& p:b.exchange)p=surface(grid);
            if(i<3)for(auto& p:b.extra)p=surface(grid,motion);
        }
    }

    void bind() {
        auto c=uniform.get();
        dc->CSSetConstantBuffers(0,1,&c);
    }
    void run(int kernel,std::initializer_list<SR*> source,std::initializer_list<UAV*> dest,
             Dims size,int block=8,bool white=false) {
        auto count=UINT(source.size()),outputs=UINT(dest.size());
        Sampler* filters[]={white?pale.get():dark.get(),clamp.get()};
        dc->CSSetShader(shaders[kernel-255].get(),nullptr,0);
        dc->CSSetSamplers(0,2,filters);
        dc->CSSetShaderResources(0,count,source.begin());
        dc->CSSetUnorderedAccessViews(0,outputs,dest.begin(),nullptr);
        dc->Dispatch((size.w+block-1)/block,(size.h+block-1)/block,1);
        SR* noInputs[8]{};
        UAV* noOutputs[8]{};
        dc->CSSetShaderResources(0,count,noInputs);
        dc->CSSetUnorderedAccessViews(0,outputs,noOutputs,nullptr);
    }
    void constants(float t,bool coarse=false,bool fine=false) {
        cfg.phase=t;cfg.top=coarse;cfg.beginDetail=fine;
        dc->UpdateSubresource(uniform.get(),0,nullptr,&cfg,0,0);
    }
    void encode(SR* frame,bool startOver) {
        if(startOver)current=-1;
        current=(current+1)%3;
        bind();
        constants(0);
        run(255,{frame},{bands[0].gray.dst(),bands[1].gray.dst(),bands[2].gray.dst(),
                         bands[3].gray.dst(),bands[4].gray.dst(),bands[5].gray.dst(),bands[6].gray.dst()},
                         bands[0].gray.size,64);
        for (auto& b:bands) {
            auto& t=b.exchange;
            auto& save=b.memory[current];
            auto grid=save.left.size;
            run(290,{b.gray},{b.half[0].dst()},b.half[0].size);
            run(291,{b.half[0]},{b.half[1].dst()},b.half[1].size);
            run(292,{b.half[1]},{t[0].dst(),t[1].dst()},grid);
            run(293,{t[0],t[1]},{save.left.dst(),save.right.dst()},grid);
            if(startOver) {
                // The first pair has no earlier history. Repeat the earliest
                // real frame instead of feeding uninitialized video memory.
                for(auto& older:b.memory) if(&older!=&save) {
                    auto copy=[&](Plane& x,Plane& y) {
                        com_ptr<ID3D11Resource> d,s;
                        x.srv->GetResource(d.put());y.srv->GetResource(s.put());
                        dc->CopyResource(d.get(),s.get());
                    };
                    copy(older.left,save.left);copy(older.right,save.right);
                }
            }
        }
        detected=false;
    }
    void stationary() {
        auto& level=bands[0];
        auto& older=level.memory[(current+1)%3];
        auto& a=level.memory[(current+2)%3];
        auto& b=level.memory[current];
        auto& t=level.exchange;
        auto size=t[0].size;
        run(298,{older.left,older.right,a.left,a.right,b.left,b.right},{t[0].dst(),t[1].dst()},size,8,true);
        for(int k=0;k<3;k++){
            int r=(k&1)*2;
            run(299+k,{t[r],t[r+1]},{t[2-r].dst(),t[3-r].dst()},size);
        }
        constants(.5f);
        run(302,{t[2],t[3]},{bands[0].mask.dst(),bands[1].mask.dst(),bands[2].mask.dst(),
                bands[3].mask.dst(),bands[4].mask.dst(),bands[5].mask.dst()},size,32);
        detected=true;
    }
    void refine(int i,bool detail,float t) {
        Band& band=bands[i];
        bool head=i==(detail?2:6);
        auto& a=band.memory[(current+2)%3];
        auto& b=band.memory[current];
        auto& temp=band.exchange;
        Plane& guide=head?empty:bands[i+1].velocity;
        Plane& control=bands[std::min(5,i)].mask;
        Plane& result=detail?band.extra[0]:band.velocity;
        auto grid=result.size;
        constants(t,head&&!detail,head&&detail);
        run(280,{a.left,a.right,b.left,b.right,guide},{temp[0].dst(),temp[1].dst(),temp[2].dst()},grid,8,true);
        int op=detail?286:282;
        run(op,{temp[0],temp[1],temp[2]},{temp[3].dst(),temp[4].dst()},grid);
        run(op+1,{temp[3],temp[4]},{temp[0].dst(),temp[1].dst()},grid);
        run(op+2,{temp[0],temp[1]},{temp[3].dst(),temp[4].dst()},grid);
        run(op+3,{temp[3],temp[4],guide,control},{result.dst()},grid);
        if (!detail)return;
        Plane& old0=head?empty:bands[i+1].extra[0];
        Plane& old1=head?empty:bands[i+1].extra[1];
        run(281,{a.left,a.right,b.left,b.right,guide,old0},{temp[3].dst()},grid,8,true);
        run(294,{temp[3]},{temp[0].dst()},grid);
        run(295,{temp[0]},{temp[3].dst()},grid);
        run(296,{temp[3]},{temp[0].dst()},grid);
        run(297,{temp[0],old1},{band.extra[1].dst()},grid);
    }
    SR* render(SR* first,SR* last,float t) {
        bind();
        if(!detected)stationary();
        for(int i=6;i>=0;i--) {
            refine(i,false,t);
            if(i<=2)refine(i,true,t);
        }
        constants(t);
        run(256,{first,last,bands.front().velocity,bands.front().extra[0],bands.front().extra[1]},
            {output.dst()},output.size,16);
        dc->CSSetShader(nullptr,nullptr,0);
        return output;
    }
};
LocalFlow::LocalFlow(CaptureGraph& g,const fs::path& file,int scale) :driver(std::make_unique<Driver>()){
    driver->start(g,file,scale);
}
LocalFlow::~LocalFlow()=default;
void LocalFlow::feed(ID3D11ShaderResourceView* frame,bool restart){driver->encode(frame,restart);}
ID3D11ShaderResourceView* LocalFlow::make(ID3D11ShaderResourceView* a,ID3D11ShaderResourceView* b,float t) {
    return driver->render(a,b,t);
}
} // namespace qf

