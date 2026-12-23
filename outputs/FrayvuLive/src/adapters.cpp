#include "gpu.hpp"
#include <winternl.h>
#include <d3dkmthk.h>

namespace live {
namespace {
struct Candidate {
    AdapterChoice view;
    com_ptr<IDXGIAdapter1> adapter;
};
constexpr D3D_FEATURE_LEVEL levels[]{D3D_FEATURE_LEVEL_11_1,D3D_FEATURE_LEVEL_11_0};
HRESULT createDevice(IDXGIAdapter1* adapter,ID3D11Device** device,ID3D11DeviceContext** context){
    D3D_FEATURE_LEVEL level{};
    return D3D11CreateDevice(adapter,D3D_DRIVER_TYPE_UNKNOWN,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        levels,UINT(std::size(levels)),D3D11_SDK_VERSION,device,&level,context);
}
bool drives(IDXGIAdapter1* adapter,HMONITOR monitor){
    if(!monitor)return false;
    for(UINT j=0;;++j){
        com_ptr<IDXGIOutput> output;
        if(FAILED(adapter->EnumOutputs(j,output.put())))break;
        DXGI_OUTPUT_DESC d{};
        if(SUCCEEDED(output->GetDesc(&d)) && d.Monitor==monitor)return true;
    }
    return false;
}
// DXGI enumeration order can change after docking. Use the model and PCI
// location as a local lookup key. A LUID is used to query the driver now,
// never as a persistent identity across restarts.
uint64_t identity(const DXGI_ADAPTER_DESC1& d){
    uint64_t key=14695981039346656037ull;
    auto add=[&](UINT value){key=(key^value)*1099511628211ull;};
    add(d.VendorId);add(d.DeviceId);add(d.SubSysId);add(d.Revision);
    D3DKMT_OPENADAPTERFROMLUID open{};
    open.AdapterLuid=d.AdapterLuid;
    if(D3DKMTOpenAdapterFromLuid(&open)>=0){
        D3DKMT_ADAPTERADDRESS loc{};
        D3DKMT_QUERYADAPTERINFO q{};
        q.hAdapter=open.hAdapter;q.Type=KMTQAITYPE_ADAPTERADDRESS;
        q.pPrivateDriverData=&loc;q.PrivateDriverDataSize=sizeof loc;
        if(D3DKMTQueryAdapterInfo(&q)>=0){
            add(loc.BusNumber);add(loc.DeviceNumber);add(loc.FunctionNumber);
        }
        D3DKMT_ADAPTERTYPE type{};
        q.Type=KMTQAITYPE_ADAPTERTYPE;
        q.pPrivateDriverData=&type;q.PrivateDriverDataSize=sizeof type;
        bool known=D3DKMTQueryAdapterInfo(&q)>=0;
#ifdef LIVE_TEST
        if(GetEnvironmentVariableW(L"LIVE_LIST",nullptr,0))
            printf("Vendor %04x model %04x bus %u/%u/%u type %04x flags %04x\n",
                d.VendorId,d.DeviceId,loc.BusNumber,loc.DeviceNumber,loc.FunctionNumber,type.Value,d.Flags);
#endif
        D3DKMT_CLOSEADAPTER close{};close.hAdapter=open.hAdapter;
        (void)D3DKMTCloseAdapter(&close);
        if(known && (!type.RenderSupported || type.SoftwareDevice || type.IndirectDisplayDevice))return 0;
    }
    return key?key:1;
}
vector<Candidate> available(HMONITOR monitor,bool probe){
    com_ptr<IDXGIFactory2> factory;
    check_hresult(CreateDXGIFactory1(IID_PPV_ARGS(factory.put())));
    vector<Candidate> cards;
    for(UINT i=0;;++i){
        com_ptr<IDXGIAdapter1> adapter;
        HRESULT hr=factory->EnumAdapters1(i,adapter.put());
        if(hr==DXGI_ERROR_NOT_FOUND)break;
        check_hresult(hr);
        DXGI_ADAPTER_DESC1 info{};
        if(FAILED(adapter->GetDesc1(&info)) ||
           (info.Flags&(DXGI_ADAPTER_FLAG_SOFTWARE|DXGI_ADAPTER_FLAG_REMOTE)))continue;
        uint64_t id=identity(info);
        if(!id || (probe && FAILED(createDevice(adapter.get(),nullptr,nullptr))))continue;
        // Some drivers cannot report a bus location. Do not retain two
        // identical keys for otherwise indistinguishable physical cards.
        while(std::any_of(cards.begin(),cards.end(),[&](const auto& a){return a.view.id==id;}))
            id=id==UINT64_MAX?1:id+1;
        AdapterChoice view{id,info.Description,drives(adapter.get(),monitor)};
        cards.push_back({std::move(view),std::move(adapter)});
    }
    for(size_t i=0;i<cards.size();i++){
        auto& v=cards[i].view;
        size_t ordinal=1;
        for(size_t j=i+1;j<cards.size();j++)if(cards[j].view.label==v.label)
            cards[j].view.label=L"#"+to_wstring(++ordinal)+L"  "+cards[j].view.label;
        if(ordinal>1)v.label=L"#1  "+v.label;
    }
    return cards;
}
}
vector<AdapterChoice> adaptersFor(HMONITOR monitor,bool probe){
    vector<AdapterChoice> result;
    for(auto& a:available(monitor,probe))result.push_back(std::move(a.view));
    return result;
}
void Device::init(HMONITOR preferred,uint64_t requested){
    auto choices=available(preferred,false);
    auto priority=[&](const Candidate& c){
        if(c.view.id==requested)return 0;
        return c.view.drivesMonitor?1:2;
    };
    std::stable_sort(choices.begin(),choices.end(),[&](auto& a,auto& b){return priority(a)<priority(b);});
    for(auto& c:choices){
        gpu=nullptr;dc=nullptr;
        if(FAILED(createDevice(c.adapter.get(),gpu.put(),dc.put())))continue;
        if(auto multi=dc.try_as<ID3D11Multithread>())multi->SetMultithreadProtected(TRUE);
        auto dx=gpu.as<IDXGIDevice>();
        com_ptr<IDXGIAdapter> actual;
        check_hresult(dx->GetAdapter(actual.put()));
        DXGI_ADAPTER_DESC d{};check_hresult(actual->GetDesc(&d));
        DXGI_ADAPTER_DESC1 expected{};check_hresult(c.adapter->GetDesc1(&expected));
        if(d.AdapterLuid.LowPart!=expected.AdapterLuid.LowPart || d.AdapterLuid.HighPart!=expected.AdapterLuid.HighPart)
            continue;
        factory=nullptr;
        check_hresult(actual->GetParent(IID_PPV_ARGS(factory.put())));
        name=c.view.label;adapterId=c.view.id;
        fallback=requested && requested!=adapterId;
        return;
    }
    fail(tr(L"没有可用的 Direct3D 11 硬件显卡，请检查驱动。"));
}
}
