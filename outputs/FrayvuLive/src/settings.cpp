#include "settings.hpp"
#include <cwctype>
namespace live {
namespace {
#ifdef LIVE_TEST
// See tests/test.cpp. Exercise persistence under a test-only volatile key.
const wstring folder=L"Software\\WinkNyaLive.Tests\\"+to_wstring(GetCurrentProcessId());
constexpr auto lifetime=REG_OPTION_VOLATILE;
#else
// Profile IDs and this internal storage key stay stable across upgrades.
const wstring folder=L"Software\\FrayvuLive\\Preferences";
constexpr auto lifetime=REG_OPTION_NON_VOLATILE;
#endif
wstring path(const wstring& id){return id.empty()?folder:folder+L"\\Profiles\\"+id;}
struct Key {
    HKEY key{};
    ~Key(){if(key)RegCloseKey(key);}
    bool view(const wstring& id){
        return RegOpenKeyExW(HKEY_CURRENT_USER,path(id).c_str(),0,KEY_QUERY_VALUE,&key)==ERROR_SUCCESS;
    }
    bool open(const wstring& id){
        return RegCreateKeyExW(HKEY_CURRENT_USER,path(id).c_str(),0,nullptr,lifetime,KEY_SET_VALUE,nullptr,&key,nullptr)==ERROR_SUCCESS;
    }
    DWORD read(const wchar_t* name,DWORD fallback)const{
        DWORD value{},len=sizeof(value);
        return RegGetValueW(key,nullptr,name,RRF_RT_REG_DWORD,nullptr,&value,&len)==ERROR_SUCCESS?value:fallback;
    }
    bool set(const wchar_t* name,DWORD val)const{
        return RegSetValueExW(key,name,0,REG_DWORD,reinterpret_cast<const BYTE*>(&val),sizeof val)==ERROR_SUCCESS;
    }
    void readFlow(Options& o)const{
        uint64_t adapter{};
        DWORD len=sizeof adapter;
        if(RegGetValueW(key,nullptr,L"Adapter",RRF_RT_REG_QWORD,nullptr,&adapter,&len)==ERROR_SUCCESS)
            o.adapter=adapter;
        o.multiplier=int(read(L"Multiplier",o.multiplier));
        o.target=int(read(L"Target",o.target));
        o.quality=Quality(read(L"Quality",UINT(o.quality)));
        o.analysis=int(read(L"Analysis",o.analysis));
        o.camera=read(L"Pan",o.camera)!=0;
        o.hud=read(L"HUD",o.hud)!=0;
        o.smooth=read(L"Queue",o.smooth)!=0;
    }
    bool writeFlow(Options v)const{
        auto o=canonical(v);
        return RegSetValueExW(key,L"Adapter",0,REG_QWORD,reinterpret_cast<const BYTE*>(&o.adapter),
                               sizeof o.adapter)==ERROR_SUCCESS
             && set(L"Multiplier",o.multiplier) && set(L"Target",o.target)
             && set(L"Quality",UINT(o.quality)) && set(L"Analysis",o.analysis)
             && set(L"Pan",o.camera) && set(L"HUD",o.hud) && set(L"Queue",o.smooth);
    }
};
template<size_t N>bool contains(const int(&items)[N],int i){
    return std::find(std::begin(items),std::end(items),i)!=std::end(items);
}
}
bool validKey(UINT mods,UINT key){
    if((mods & ~modsAllowed) || (mods==emergencyMask && key==emergencyKey))return false;
    if(key>=VK_F1 && key<=VK_F11)return !(key==VK_F4 && (mods&MOD_ALT));
    if(!(mods&(MOD_CONTROL|MOD_ALT)))return false;
    return (key>='A' && key<='Z') || (key>='0' && key<='9') || key==VK_HOME || key==VK_END || key==VK_INSERT;
}
wstring hotkey(const Options& o){
    wstring txt;
    if(o.mods&MOD_CONTROL)txt+=L"Ctrl + ";
    if(o.mods&MOD_ALT)txt+=L"Alt + ";
    if(o.mods&MOD_SHIFT)txt+=L"Shift + ";
    if(o.key>=VK_F1 && o.key<=VK_F11)return txt+L"F"+to_wstring(o.key-VK_F1+1);
    if(o.key==VK_HOME)return txt+L"Home";
    if(o.key==VK_END)return txt+L"End";
    if(o.key==VK_INSERT)return txt+L"Insert";
    return txt+wchar_t(o.key);
}
Options canonical(Options o){
    o.language=i18n::valid(o.language);
    if(o.multiplier<2 || o.multiplier>4)o.multiplier=2;
    if(o.target && !contains(goals,o.target))o.target=0;
    if(!contains(analysisLevels,o.analysis))o.analysis=0;
    if(!contains(delays,o.delay))o.delay=3;
    if(UINT(o.quality)>2)o.quality=Quality::Adaptive;
    if(!validKey(o.mods,o.key)){o.mods=toggleMask;o.key='G';}
    return o;
}
wstring profileId(WindowRef ref){
    if(!ref.alive())return {};
    Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,ref.pid));
    if(!process)return {};
    wchar_t file[4096]{};
    DWORD len=DWORD(std::size(file));
    if(!QueryFullProcessImageNameW(process.get(),0,file,&len) || !len)return {};
    // Retain only a local lookup key. No file name, title or play history.
    uint64_t id=14695981039346656037ull;
    CharLowerBuffW(file,len);
    for(DWORD i=0;i<len;i++)id=(id^uint64_t(file[i]))*1099511628211ull;
    wchar_t result[18]{};swprintf_s(result,L"%016llX",id);
    return result;
}
Options loadOptions(){
    Options o;
    Key k;
    if(k.view({})){
        k.readFlow(o);
        o.mods=k.read(L"Modifiers",o.mods);
        o.key=k.read(L"Key",o.key);
        o.tray=k.read(L"Tray",o.tray)!=0;
        o.delay=int(k.read(L"Delay",o.delay));
        o.perApp=k.read(L"PerApp",o.perApp)!=0;
        o.language=int(k.read(L"Language",0));
    }
    return canonical(o);
}
bool saveOptions(Options o){
    Key k;
    o=canonical(o);
    return k.open({}) && k.writeFlow(o) && k.set(L"Modifiers",o.mods) && k.set(L"Key",o.key)
        && k.set(L"Tray",o.tray) && k.set(L"Delay",o.delay) && k.set(L"PerApp",o.perApp)
        && k.set(L"Language",DWORD(o.language));
}
bool restoreProfile(const wstring& id,Options& o){
    Key k;
    if(id.empty() || !k.view(id))return false;
    k.readFlow(o);o=canonical(o);
    return true;
}
bool storeProfile(const wstring& id,const Options& o){
    Key k;return !id.empty() && k.open(id) && k.writeFlow(o);
}
bool forgetProfile(const wstring& id){
    if(id.empty())return false;
    auto result=RegDeleteKeyW(HKEY_CURRENT_USER,path(id).c_str());
    return result==ERROR_SUCCESS || result==ERROR_FILE_NOT_FOUND;
}
}
