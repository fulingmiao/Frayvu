#include "media.hpp"
#include <mftransform.h>
#include <bit>

namespace qf {
const frmedia::Api& codecApi(){
    // Load on first HEVC/AV1 use only. The H.264 recorder uses just Windows.
    static const auto api=[]{
        wchar_t exe[32768]{};
        DWORD n=GetModuleFileNameW(nullptr,exe,DWORD(std::size(exe)));
        if(!n || n>=std::size(exe))fail(tr(L"无法定位程序目录。"));
        auto library=fs::path(exe).parent_path()/L"WinkNyaMedia.dll";
        auto module=LoadLibraryExW(library.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!module)fail(tr(L"找不到内置 HEVC / AV1 组件。请修复安装，或改选 H.264。"));
        auto get=std::bit_cast<frmedia::GetApi>(GetProcAddress(module,"WinkNyaMedia"));
        auto p=get?get(frmedia::abi):nullptr;
        if(!p){FreeLibrary(module);fail(tr(L"视频组件与当前版本不匹配，请重新安装。"));}
        return p;
    }();
    return *api;
}
void codecCheck(int code,const wstring& msg){
    if(code>=0)return;
    char reason[256]{};
    codecApi().error(code,reason,int(sizeof reason));
    fail(msg+L"  "+winrt::to_hstring(reason).c_str());
}
bool systemEncoder(int codec){
    MFT_REGISTER_TYPE_INFO out{MFMediaType_Video,codec==1?MFVideoFormat_HEVC:codec==2?MFVideoFormat_AV1:MFVideoFormat_H264};
    IMFActivate** list{};UINT count{};
    if(FAILED(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER,MFT_ENUM_FLAG_HARDWARE,nullptr,&out,&list,&count)))return false;
    for(UINT i=0;i<count;i++)list[i]->Release();
    CoTaskMemFree(list);
    return count>0;
}
}
