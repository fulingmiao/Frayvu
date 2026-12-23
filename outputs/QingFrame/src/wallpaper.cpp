#include "wallpaper.hpp"
#include <shobjidl.h>
#include <fstream>
#include <set>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>
namespace qf {
static fs::path registry(HKEY key,const wchar_t* path,const wchar_t* value) {
    wchar_t s[4096]{};
    DWORD bytes=sizeof s;
    if(RegGetValueW(key,path,value,RRF_RT_REG_SZ,nullptr,s,&bytes)!=ERROR_SUCCESS)return {};
    return fs::path(s);
}
vector<fs::path> steamLibraries() {
    vector<fs::path> dirs;
    auto steam=registry(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",L"SteamPath");
    if(steam.empty())steam=registry(HKEY_LOCAL_MACHINE,L"SOFTWARE\\WOW6432Node\\Valve\\Steam",L"InstallPath");
    if (!steam.is_absolute())return dirs;
    auto add=[&](const fs::path& p){
        if(!p.is_absolute())return;
        auto library=p.lexically_normal();
        for(auto& d:dirs)if(!_wcsicmp(d.c_str(),library.c_str()))return;
        dirs.push_back(library);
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

Placement place(const Backdrop& b,Dims canvas,Dims media,float fitX,float fitY) {
    auto aligned=[](float w,float h,int x,int y)->Layer{
        return {(1-w)*(.01f*x),(1-h)*(.01f*y),w,h};
    };
    if(!b.style)return {aligned(fitX,fitY,50,50),{},0};
    if(!b.valid())fail(tr(L"背景布局超出范围。"));
    float scale=.01f*b.video,zoom=.01f*b.zoom;
    float w=zoom,h=zoom;
    if(b.external() && media.w>0 && media.h>0 && canvas.w>0 && canvas.h>0) {
        float ratio=(float(media.w)/media.h)/(float(canvas.w)/canvas.h);
        w*=std::max(1.f,ratio);h*=std::max(1.f,1.f/ratio);
    }
    return {aligned(fitX*scale,fitY*scale,b.x,b.y),aligned(w,h,b.bx,b.by),
        std::min(.001f*b.radius,.5f*scale*std::min(fitX,fitY))};
}
bool stillFormat(const fs::path& path) {
    auto ext=path.extension();
    for(auto type:{L".png",L".jpg",L".jpeg",L".bmp",L".gif",L".webp",L".jfif",L".tif",L".tiff"})
        if(!_wcsicmp(ext.c_str(),type))return true;
    return false;
}
bool movieFormat(const fs::path& path) {
    auto ext=path.extension();
    return !_wcsicmp(ext.c_str(),L".mp4") || !_wcsicmp(ext.c_str(),L".m4v");
}
namespace {
bool local(const fs::path& p) {
    auto& v=p.native();
    return v.size()>=3 && v.size()<32760 && iswalpha(v[0]) && v[1]==L':' && (v[2]==L'\\'||v[2]==L'/')
        && v.find(L':',2)==wstring::npos;
}
bool plain(const fs::path& p,bool folder=false) {
    if(!local(p))return false;
    DWORD f=GetFileAttributesW(p.c_str());
    return f!=INVALID_FILE_ATTRIBUTES && !(f&(FILE_ATTRIBUTE_DEVICE|FILE_ATTRIBUTE_REPARSE_POINT)) &&
        bool(f&FILE_ATTRIBUTE_DIRECTORY)==folder;
}
// Project metadata is untrusted. Only follow simple relative media paths,
// never URLs, executables, device names, junctions or parent traversals.
fs::path asset(const fs::path& root,const wstring& name) {
    if(name.empty() || name.size()>1600 || name.find_first_of(L":*?\"<>|\r\n")!=wstring::npos ||
        name.find(wchar_t{})!=wstring::npos)return {};
    fs::path leaf(name);
    if(leaf.has_root_path() || (!stillFormat(leaf) && !movieFormat(leaf)))return {};
    auto full=root;
    int depth=0;
    for(auto& part:leaf) {
        if(part==L".")continue;
        if(part.empty() || part==L".." || part.native().back()==L'.' || part.native().back()==L' ' || ++depth>10)return {};
        full/=part;
        DWORD attr=GetFileAttributesW(full.c_str());
        if(attr==INVALID_FILE_ATTRIBUTES || attr&FILE_ATTRIBUTE_REPARSE_POINT)return {};
    }
    return plain(full)?full:fs::path{};
}
bool describeWall(const fs::path& folder,Wallpaper& w) {
    using namespace winrt::Windows::Data::Json;
    auto file=folder/L"project.json";
    if(!plain(folder,true) || !plain(file))return false;
    auto n=fs::file_size(file);
    if(n<2 || n>2*1024*1024)return false;
    std::ifstream in(file,std::ios::binary);
    std::string s(size_t(n),'\0');
    if(!in.read(s.data(),std::streamsize(n)))return false;
    if(s.starts_with("\xEF\xBB\xBF"))s.erase(0,3);
    JsonObject data{nullptr};
    if(!JsonObject::TryParse(winrt::to_hstring(s),data))return false;
    auto field=[&](const wchar_t* key){return wstring(data.GetNamedString(key,L""));};
    auto primary=asset(folder,field(L"file")),thumb=asset(folder,field(L"preview"));
    if(!stillFormat(thumb))thumb.clear();
    auto type=field(L"type");
    if(movieFormat(primary)) {
        w.movie=true;w.kind=tr(L"视频");w.media=primary;
    } else if(stillFormat(primary)) {
        w.kind=tr(L"图片");w.media=primary;
    } else {
        if(thumb.empty())return false;
        w.kind=!_wcsicmp(type.c_str(),L"web")?tr(L"网页预览图"):!_wcsicmp(type.c_str(),L"scene")?tr(L"场景预览图"):tr(L"静态预览图");
        w.previewOnly=true;w.media=thumb;
    }
    w.thumb=thumb.empty()?w.media:thumb;
    w.name=field(L"title").substr(0,120);
    std::replace_if(w.name.begin(),w.name.end(),[](wchar_t c){return c<32;},L' ');
    if(w.name.empty() || w.name.starts_with(L"ui_") || w.name.starts_with(L"WE_"))w.name=folder.filename().wstring();
    return true;
}
}
bool mediaAvailable(const Backdrop& b) {
    return !b.external() || ((b.style==3?stillFormat(b.file):movieFormat(b.file)) && plain(b.file));
}
fs::path desktopWallpaper() {
    wchar_t name[32768]{};
    if(SystemParametersInfoW(SPI_GETDESKWALLPAPER,UINT(std::size(name)),name,0) && plain(name) && stillFormat(name))return name;
    auto file=registry(HKEY_CURRENT_USER,L"Control Panel\\Desktop",L"WallPaper");
    if(plain(file)&&stillFormat(file))return file;
    fail(tr(L"没有找到系统桌面图片。可从 Wallpaper Engine 或本地文件选择。"));
}
vector<Wallpaper> wallpapers(const fs::path& folder) {
    vector<Wallpaper> result;
    std::set<wstring> scanned;
    auto inspect=[&](const fs::path& p) {
        if(result.size()>=10000 || !local(p))return;
        auto key=p.lexically_normal().wstring();
        CharLowerBuffW(key.data(),DWORD(key.size()));
        if(!scanned.insert(key).second)return;
        try {
            Wallpaper wall;
            if(describeWall(p,wall))result.push_back(std::move(wall));
        } catch (...) { /* A broken subscription must not hide other entries. */ }
    };
    auto library=[&](const fs::path& p) {
        if(!plain(p,true))return;
        if(plain(p/L"project.json")){inspect(p);return;}
        std::error_code ec;
        fs::directory_iterator it(p,fs::directory_options::skip_permission_denied,ec),end;
        for(int i=0;!ec && it!=end && i<20000 && result.size()<10000;it.increment(ec),++i)
            if(it->is_directory(ec))inspect(it->path());
    };
    auto engine=[&](const fs::path& p){
        for(auto sub:{L"myprojects",L"defaultprojects"})library(p/sub);
    };
    auto steam=[&](const fs::path& apps){
        library(apps/L"workshop"/L"content"/L"431960");
        engine(apps/L"common"/L"wallpaper_engine"/L"projects");
    };
    if(folder.empty()){
        for(auto& root:steamLibraries())steam(root/L"steamapps");
    } else if(local(folder)) {
        library(folder);
        engine(folder);engine(folder/L"projects");
        steam(folder);steam(folder/L"steamapps");
        if(!_wcsicmp(folder.filename().c_str(),L"wallpaper_engine"))
            library(folder.parent_path().parent_path()/L"workshop"/L"content"/L"431960");
    }
    std::stable_sort(result.begin(),result.end(),[](const Wallpaper& a,const Wallpaper& b){
        if(a.movie!=b.movie)return a.movie;
        return _wcsicmp(a.name.c_str(),b.name.c_str())<0;
    });
    return result;
}
fs::path pickBackdrop(HWND owner) {
    com_ptr<IFileOpenDialog> dlg;
    check_hresult(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_ALL,IID_PPV_ARGS(dlg.put())));
    COMDLG_FILTERSPEC types[]={
        {tr(L"背景图片或视频"),L"*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp;*.jfif;*.tif;*.tiff;*.mp4;*.m4v"},
        {tr(L"图片（动图取首帧）"),L"*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp;*.jfif;*.tif;*.tiff"},
        {tr(L"视频（静音循环）"),L"*.mp4;*.m4v"}};
    dlg->SetFileTypes(UINT(std::size(types)),types);
    dlg->SetOptions(FOS_FORCEFILESYSTEM|FOS_FILEMUSTEXIST|FOS_PATHMUSTEXIST|FOS_DONTADDTORECENT);
    dlg->SetTitle(tr(L"导入本地背景"));
    if(FAILED(dlg->Show(owner)))return {};
    com_ptr<IShellItem> item;
    check_hresult(dlg->GetResult(item.put()));
    PWSTR name{};
    check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH,&name));
    Finally freeName([&]{CoTaskMemFree(name);});
    return fs::path(name);
}
} // namespace qf
