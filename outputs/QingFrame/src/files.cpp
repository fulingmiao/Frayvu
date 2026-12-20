#include "media.hpp"
#include <shlobj.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <fstream>
namespace qf {
namespace {
fs::path known(REFKNOWNFOLDERID id) {
    wchar_t* path{};
    // A fresh Windows profile may not have created its Videos directory yet.
    // Resolve the path here, then create it only when the user saves a file.
    check_hresult(SHGetKnownFolderPath(id,KF_FLAG_DONT_VERIFY,nullptr,&path));
    fs::path p=path;
    CoTaskMemFree(path);
    return p;
}
wstring windowTitle(HWND hwnd) {
    wchar_t s[512]{};
    int n=GetWindowTextW(hwnd,s,int(std::size(s)));
    return wstring(s,std::max(n,0));
}
bool queryMonitor(HMONITOR h, Target& t) {
    MONITORINFOEXW mi{};
    mi.cbSize=sizeof(mi);
    if (!GetMonitorInfoW(h,&mi)) return false;
    t.screen=mi.rcMonitor; t.monitor=h; t.device=mi.szDevice;
    t.primary=(mi.dwFlags&MONITORINFOF_PRIMARY)!=0;
    return true;
}
bool queryWindow(HWND hwnd, Target& t) {
    DWORD pid{};
    if (!IsWindow(hwnd) || !GetWindowThreadProcessId(hwnd,&pid) || (t.pid && t.pid!=pid)) return false;
    RECT r{};
    if (FAILED(DwmGetWindowAttribute(hwnd,DWMWA_EXTENDED_FRAME_BOUNDS,&r,sizeof r)) && !GetWindowRect(hwnd,&r)) return false;
    t.window=hwnd; t.pid=pid; t.screen=r; t.mode=Mode::Window;
    t.title=windowTitle(hwnd);
    return true;
}
com_ptr<IWICImagingFactory> wic() {
    com_ptr<IWICImagingFactory> factory;
    check_hresult(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.put())));
    return factory;
}
}
vector<Target> displays() {
    vector<Target> v;
    EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR h,HDC,LPRECT,LPARAM p)->BOOL {
        Target t;
        if (queryMonitor(h,t)) reinterpret_cast<vector<Target>*>(p)->push_back(t);
        return TRUE;
    },reinterpret_cast<LPARAM>(&v));
    std::stable_sort(v.begin(),v.end(),[](const auto& x,const auto& y){return x.primary && !y.primary;});
    int n=0;
    for (auto& t:v) t.title=L"显示器 "+to_wstring(++n);
    return v;
}
vector<Target> windows() {
    vector<Target> list;
    EnumWindows([](HWND hwnd, LPARAM p)->BOOL {
        if (!IsWindowVisible(hwnd) || hwnd==GetShellWindow() || (GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_TOOLWINDOW)) return TRUE;
        DWORD cloak{};
        if (SUCCEEDED(DwmGetWindowAttribute(hwnd,DWMWA_CLOAKED,&cloak,sizeof cloak)) && cloak) return TRUE;
        Target t;
        if (!queryWindow(hwnd,t) || t.pid==GetCurrentProcessId() || t.title.empty()) return TRUE;
        if (!IsIconic(hwnd) && (width(t.screen)<64 || height(t.screen)<64)) return TRUE;
        wchar_t c[128]{};
        GetClassNameW(hwnd,c,int(std::size(c)));
        if (!wcscmp(c,L"Progman") || !wcscmp(c,L"Shell_TrayWnd")) return TRUE;
        reinterpret_cast<vector<Target>*>(p)->push_back(t);
        return TRUE;
    },reinterpret_cast<LPARAM>(&list));
    return list;
}
bool validate(Target& t) {
    if (t.mode==Mode::Window) return queryWindow(t.window,t) && IsWindowVisible(t.window) && !IsIconic(t.window);
    Target live=t;
    if (!queryMonitor(t.monitor,live) || live.device!=t.device || !EqualRect(&live.screen,&t.screen)) return false;
    if (t.mode==Mode::Area) {
        RECT visible{};
        if (!IntersectRect(&visible,&t.screen,&t.area) || !EqualRect(&visible,&t.area) ||
            width(t.area)<2 || height(t.area)<2) return false;
    }
    return true;
}
fs::path configPath() {
#ifdef QF_TEST
    return fs::current_path()/L"test-config"/L"prefs.ini";
#else
    // Keep prior installs' preferences and opted-in cursor together. Do not
    // copy, move or overwrite any legacy files just by launching Frayvu.
    auto root=known(FOLDERID_LocalAppData);
    auto old=root/L"QingFrame",fresh=root/L"Frayvu";
    const auto hasData=[](const fs::path& p) {
        return GetFileAttributesW((p/L"prefs.ini").c_str())!=INVALID_FILE_ATTRIBUTES ||
               GetFileAttributesW((p/L"pointer.qfp").c_str())!=INVALID_FILE_ATTRIBUTES;
    };
    return (!hasData(fresh) && hasData(old)?old:fresh)/L"prefs.ini";
#endif
}
Options loadOptions() {
    Options o;
    auto p=configPath();
    const auto section=p.parent_path().filename()==L"QingFrame"?L"QingFrame":L"Frayvu";
    auto read=[&](const wchar_t* key) {
        wchar_t s[4096]{};
        GetPrivateProfileStringW(section,key,L"",s,DWORD(std::size(s)),p.c_str());
        return wstring(s);
    };
    auto num=[&](const wchar_t* key,int def,int lo,int hi) {
        int v=int(GetPrivateProfileIntW(section,key,def,p.c_str()));
        return v>=lo && v<=hi ? v : def;
    };
    auto choice=[&](const wchar_t* key,int def,std::initializer_list<int> allowed) {
        int v=num(key,def,0,8192);
        return std::find(allowed.begin(),allowed.end(),v)!=allowed.end()?v:def;
    };
    auto flag=[&](const wchar_t* key,bool def) { return num(key,def,0,1)!=0; };
    o.folder=read(L"folder");
    if (!o.folder.is_absolute()) {
#ifdef QF_TEST
        o.folder = fs::current_path()/L"test-clips";
#else
        auto video=known(FOLDERID_Videos);
        std::error_code ec;
        o.folder=fs::is_directory(video/L"轻帧录屏",ec)?video/L"轻帧录屏":video/L"Frayvu";
#endif
    }
    o.appearance=num(L"appearance",0,0,2);
    o.maxSide=choice(L"side",1920,{0,1280,1920,2560,3840});
    o.fps=choice(L"fps",30,{15,24,30,60});
    o.smoothFps=num(L"smoothFps",60,minOutputFps,maxOutputFps);
    o.quality=num(L"quality",1,0,2);
    o.countdown=choice(L"countdown",3,{0,3,5,10});
    o.limitMinutes=num(L"limit",0,0,1440);
    o.loopback=flag(L"system",true);
    o.mic=flag(L"mic",false); o.camera=flag(L"camera",false);
    o.micId=read(L"micId"); o.outputId=read(L"outputId"); o.cameraId=read(L"cameraId");
    o.mirror=flag(L"mirror",true);
    o.corner=num(L"corner",3,0,3); o.cameraSize=num(L"cameraSize",1,0,2);
    o.cursor=flag(L"cursor",true); o.ripple=flag(L"ripple",false);
    o.review=flag(L"chooseAfter",true);
    // Only the explicit direct mode skips saving pointer data. Bring older
    // automatic zoom setups to the new, unzoomed review screen on upgrade.
    bool first=read(L"chooseAfter").empty();
    o.studio=flag(L"studio",true) || (first && flag(L"follow",false));
    o.editCursor=o.studio && (o.review || flag(L"editCursor",true));
    o.follow=!o.studio && flag(L"follow",false); o.zoomPercent=num(L"zoom",150,110,450);
    o.engine=choice(L"engine",0,{0,1});
    o.flowScale=choice(L"flowScale",100,{50,75,100});
    o.turnGuard=flag(L"turnGuard",true);
    o.lsFolder=read(L"lsFolder");
    if(!fs::path(o.lsFolder).is_absolute())o.lsFolder.clear();
    auto& b=o.backdrop;
    b.style=num(L"frame",0,0,5);
    b.video=num(L"subjectScale",90,20,100);b.zoom=num(L"pageScale",100,20,300);
    b.x=num(L"subjectX",50,0,100);b.y=num(L"subjectY",50,0,100);
    b.bx=num(L"pageX",50,0,100);b.by=num(L"pageY",50,0,100);
    b.radius=num(L"subjectCorner",19,0,100);
    int w=num(L"canvasWidth",0,0,4096),h=num(L"canvasHeight",0,0,4096);
    if(Backdrop::canvasValid(w,h)){b.width=w;b.height=h;}
    if(b.external())b.file=read(L"pageFile");
    o.wallFolder=read(L"wallFolder");
    o.systemLevel=num(L"sysGain",85,0,150); o.micLevel=num(L"micGain",100,0,200);
    o.toolbar=flag(L"toolbar",true); o.shortcuts=flag(L"shortcuts",true);
    o.stopOnLock=flag(L"lock",true); o.gpu=flag(L"gpu",true); o.autoSmooth=flag(L"autoSmooth",false);
    for(int i=0;i<ShortcutCount;i++) {
        Binding def=i==RecordStop?o.keys[RecordStart]:o.keys[i];
        Binding readKey{UINT(num((L"key"+to_wstring(i)).c_str(),def.key,1,255)),
                        UINT(num((L"mods"+to_wstring(i)).c_str(),def.mods,0,7))};
        o.keys[i]=readKey.valid()?readKey:def;
    }
    return o;
}
void saveOptions(const Options& o) {
    auto p=configPath(), temp=p;
    fs::create_directories(p.parent_path());
    temp += L".new";
    wstring s=p.parent_path().filename()==L"QingFrame"?L"\xfeff[QingFrame]\r\n":L"\xfeff[Frayvu]\r\n";
    auto add=[&](const wstring& k, const wstring& v) {
        if (v.find_first_of(L"\r\n") == wstring::npos) s+=k+L"="+v+L"\r\n";
    };
    auto n=[&](const wstring& key,int val){add(key,to_wstring(val));};
    add(L"folder",o.folder.wstring()); add(L"outputId",o.outputId);
    add(L"micId",o.micId); add(L"cameraId",o.cameraId);
    n(L"side",o.maxSide); n(L"fps",o.fps); n(L"quality",o.quality); n(L"countdown",o.countdown);
    n(L"limit",o.limitMinutes); n(L"system",o.loopback); n(L"mic",o.mic); n(L"camera",o.camera);
    n(L"corner",o.corner); n(L"cameraSize",o.cameraSize); n(L"mirror",o.mirror);
    n(L"cursor",o.cursor); n(L"ripple",o.ripple); n(L"follow",o.follow); n(L"zoom",o.zoomPercent);
    n(L"appearance",o.appearance);n(L"smoothFps",o.smoothFps);
    n(L"chooseAfter",o.review);n(L"studio",o.studio);n(L"editCursor",o.editCursor); n(L"engine",o.engine); n(L"turnGuard",o.turnGuard);
    n(L"flowScale",o.flowScale); add(L"lsFolder",o.lsFolder);
    auto& b=o.backdrop;
    n(L"frame",b.style);n(L"subjectScale",b.video);n(L"pageScale",b.zoom);
    n(L"subjectX",b.x);n(L"subjectY",b.y);n(L"pageX",b.bx);n(L"pageY",b.by);
    n(L"canvasWidth",b.width);n(L"canvasHeight",b.height);
    n(L"subjectCorner",b.radius);add(L"pageFile",b.external()?b.file.wstring():L"");
    add(L"wallFolder",o.wallFolder.wstring());
    n(L"sysGain",o.systemLevel); n(L"micGain",o.micLevel);
    n(L"toolbar",o.toolbar); n(L"shortcuts",o.shortcuts); n(L"lock",o.stopOnLock); n(L"gpu",o.gpu); n(L"autoSmooth",o.autoSmooth);
    for(size_t i=0;i<o.keys.size();i++){
        n(L"key"+to_wstring(i),o.keys[i].key);
        n(L"mods"+to_wstring(i),o.keys[i].mods);
    }
    std::ofstream file(temp,std::ios::binary|std::ios::trunc);
    file.write(reinterpret_cast<const char*>(s.data()),std::streamsize(s.size()*sizeof(wchar_t)));
    file.close();
    if (!file || !MoveFileExW(temp.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        fail(L"无法保存偏好设置。");
}
fs::path newName(const fs::path& folder,bool png,bool trim) {
    SYSTEMTIME t{};
    GetLocalTime(&t);
    wchar_t name[80]{};
    swprintf_s(name,L"Frayvu_%04d%02d%02d_%02d%02d%02d",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
    wstring stem=name;
    if (trim) stem+=L"_剪辑";
    for (int i=0;i<10000;i++) {
        wstring base=stem+(i?L"_"+to_wstring(i):L"");
        wstring ext=png ? L".png" : L".mp4";
        auto p=folder/(base+ext);
        if (!fs::exists(p) && !fs::exists(folder/(L"."+base+L".partial"+ext))) return p;
    }
    fail(L"无法生成唯一文件名。");
}
void ensureSpace(const fs::path& dir,uint64_t minimum) {
    ULARGE_INTEGER avail{};
    if (!GetDiskFreeSpaceExW(dir.c_str(),&avail,nullptr,nullptr))
        fail(L"无法访问保存文件夹，请检查磁盘连接。",HRESULT_FROM_WIN32(GetLastError()));
    if (avail.QuadPart<minimum) fail(L"保存盘空间不足，请清理磁盘或更换文件夹。");
}
vector<fs::path> recent(const fs::path& dir) {
    vector<fs::path> paths;
    std::error_code ec;
    for (auto& d:fs::directory_iterator(dir,fs::directory_options::skip_permission_denied,ec)) {
        auto& p=d.path();
        auto filename=p.filename().wstring();
        if (!filename.starts_with(L"Frayvu_") && !filename.starts_with(L"轻帧_")) continue;
        if ((p.extension()==L".mp4" || p.extension()==L".png" || p.extension()==L".gif") && d.is_regular_file(ec))
            paths.push_back(p);
    }
    std::sort(paths.begin(),paths.end(),std::greater<>{});
    return paths;
}
wstring fileSizeText(const fs::path& p) {
    std::error_code ec;
    auto bytes=fs::file_size(p,ec);
    if (ec) return L"文件不可用";
    wchar_t s[32]{};
    if (bytes<1024*1024) swprintf_s(s,L"%.0f KB",bytes/1024.);
    else if (bytes < (1ull<<30)) swprintf_s(s,L"%.1f MB",bytes/1048576.);
    else swprintf_s(s,L"%.2f GB",bytes/1073741824.);
    return s;
}
void reveal(const fs::path& p,bool select) {
    if (select) {
        auto id=ILCreateFromPathW(p.c_str());
        if (id) {
            HRESULT hr=SHOpenFolderAndSelectItems(id,0,nullptr,0);
            ILFree(id);
            if (SUCCEEDED(hr)) return;
        }
        return reveal(p.parent_path(),false);
    }
    if (INT_PTR(ShellExecuteW(nullptr,L"open",p.c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
        fail(L"无法打开文件或文件夹，请检查默认应用。");
}
bool copyFile(HWND hwnd,const fs::path& p,bool asPath) {
    if (!fs::exists(p) || !OpenClipboard(hwnd)) return false;
    Finally close([] {CloseClipboard();});
    size_t header=asPath ? 0 : sizeof(DROPFILES);
    size_t bytes=(p.native().size()+2)*sizeof(wchar_t)+header;
    auto h=GlobalAlloc(GMEM_MOVEABLE|GMEM_ZEROINIT,bytes);
    if (!h) return false;
    auto raw=static_cast<BYTE*>(GlobalLock(h));
    if (!raw) { GlobalFree(h); return false; }
    if (!asPath) {
        auto drop=reinterpret_cast<DROPFILES*>(raw);
        drop->pFiles=sizeof(DROPFILES);
        drop->fWide=TRUE;
    }
    memcpy(raw+header,p.c_str(),p.native().size()*sizeof(wchar_t));
    GlobalUnlock(h);
    if (!EmptyClipboard() || !SetClipboardData(asPath?CF_UNICODETEXT:CF_HDROP,h)) { GlobalFree(h); return false; }
    return true;
}
fs::path pickFolder(HWND hwnd,const fs::path& folder,const wchar_t* title) {
    com_ptr<IFileOpenDialog> dialog;
    check_hresult(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_ALL,IID_PPV_ARGS(dialog.put())));
    DWORD flags{};
    dialog->GetOptions(&flags);
    dialog->SetOptions(flags|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM|FOS_PATHMUSTEXIST|FOS_DONTADDTORECENT);
    dialog->SetTitle(title);
    com_ptr<IShellItem> initial;
    if (SUCCEEDED(SHCreateItemFromParsingName(folder.c_str(),nullptr,IID_PPV_ARGS(initial.put()))))
        dialog->SetFolder(initial.get());
    if (FAILED(dialog->Show(hwnd))) return {};
    com_ptr<IShellItem> dest;
    check_hresult(dialog->GetResult(dest.put()));
    PWSTR path{};
    check_hresult(dest->GetDisplayName(SIGDN_FILESYSPATH,&path));
    fs::path out(path);
    CoTaskMemFree(path);
    return out;
}

fs::path pickVideo(HWND hwnd) {
    com_ptr<IFileOpenDialog> dialog;
    check_hresult(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_ALL,IID_PPV_ARGS(dialog.put())));
    COMDLG_FILTERSPEC filters[]={{L"视频和 Frayvu 工程",L"*.mp4;*.mp4.qfz"},{L"MP4 视频",L"*.mp4"},{L" Frayvu 工程",L"*.mp4.qfz"}};
    dialog->SetFileTypes(UINT(std::size(filters)),filters);
    dialog->SetOptions(FOS_FORCEFILESYSTEM|FOS_FILEMUSTEXIST|FOS_PATHMUSTEXIST|FOS_DONTADDTORECENT);
    dialog->SetTitle(L"选择本地视频或镜头工程");
    if (FAILED(dialog->Show(hwnd))) return {};
    com_ptr<IShellItem> dest;
    check_hresult(dialog->GetResult(dest.put()));
    PWSTR path{};
    check_hresult(dest->GetDisplayName(SIGDN_FILESYSPATH,&path));
    fs::path out(path);
    CoTaskMemFree(path);
    if (_wcsicmp(out.extension().c_str(),L".mp4")!=0) fail(L"请选择 MP4 视频。");
    return out;
}
void savePng(const fs::path& p,const Image& im) {
    if (!im) fail(L"截图缺少画面。");
    auto f=wic();
    com_ptr<IWICStream> stream;
    com_ptr<IWICBitmapEncoder> encoder;
    com_ptr<IWICBitmapFrameEncode> frame;
    check_hresult(f->CreateStream(stream.put()));
    check_hresult(stream->InitializeFromFilename(p.c_str(),GENERIC_WRITE));
    check_hresult(f->CreateEncoder(GUID_ContainerFormatPng,nullptr,encoder.put()));
    check_hresult(encoder->Initialize(stream.get(),WICBitmapEncoderNoCache));
    check_hresult(encoder->CreateNewFrame(frame.put(),nullptr));
    check_hresult(frame->Initialize(nullptr));
    check_hresult(frame->SetSize(im.w,im.h));
    WICPixelFormatGUID fmt=GUID_WICPixelFormat32bppBGRA;
    check_hresult(frame->SetPixelFormat(&fmt));
    if (fmt!=GUID_WICPixelFormat32bppBGRA) fail(L"无法创建 PNG 编码器。");
    check_hresult(frame->WritePixels(im.h,im.w*4,UINT(im.bgra.size()),const_cast<BYTE*>(im.bgra.data())));
    check_hresult(frame->Commit());
    check_hresult(encoder->Commit());
}
Image readPng(const fs::path& p,int cap,Dims* actual) {
    auto f=wic();
    com_ptr<IWICBitmapDecoder> decoder;
    com_ptr<IWICBitmapFrameDecode> frame;
    check_hresult(f->CreateDecoderFromFilename(p.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,decoder.put()));
    check_hresult(decoder->GetFrame(0,frame.put()));
    UINT w{},h{};
    check_hresult(frame->GetSize(&w,&h));
    if (!w || !h || w>32768 || h>32768 || UINT64(w)*h>120'000'000) fail(L"无效的图片尺寸。");
    if (actual) *actual={int(w),int(h)};
    auto size=cap?fit({int(w),int(h)},cap,false):Dims{int(w),int(h)};
    if(!size.w || !size.h)fail(L"图片的宽高比例无效。");
    com_ptr<IWICBitmapScaler> scaler;
    check_hresult(f->CreateBitmapScaler(scaler.put()));
    check_hresult(scaler->Initialize(frame.get(),size.w,size.h,WICBitmapInterpolationModeFant));
    com_ptr<IWICFormatConverter> conv;
    check_hresult(f->CreateFormatConverter(conv.put()));
    check_hresult(conv->Initialize(scaler.get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
    Image img{size.w,size.h,vector<BYTE>(size_t(size.w)*size.h*4)};
    check_hresult(conv->CopyPixels(nullptr,size.w*4,UINT(img.bgra.size()),img.bgra.data()));
    return img;
}
FrameFormat displayLayout(IMFMediaType* type,Dims preferred) {
    UINT w{},h{};
    check_hresult(MFGetAttributeSize(type,MF_MT_FRAME_SIZE,&w,&h));
    FrameFormat fmt{{int(w),int(h)},{0,0,LONG(w),LONG(h)},LONG(MFGetAttributeUINT32(type,MF_MT_DEFAULT_STRIDE,w*4))};
    // H.264 decoders can publish a macroblock-aligned surface (e.g. 1088
    // scanlines) on first read. Keep only the display aperture, including its offset.
    for (GUID key:{MF_MT_MINIMUM_DISPLAY_APERTURE,MF_MT_GEOMETRIC_APERTURE}) {
        MFVideoArea area{};
        if (SUCCEEDED(type->GetBlob(key,reinterpret_cast<BYTE*>(&area),UINT(sizeof area),nullptr))) {
            LONG x=area.OffsetX.value,y=area.OffsetY.value;
            if (x>=0 && y>=0 && area.Area.cx>0 && area.Area.cy>0 &&
                area.Area.cx<=LONG(w)-x && area.Area.cy<=LONG(h)-y) {
                fmt.crop={x,y,x+area.Area.cx,y+area.Area.cy};
                return fmt;
            }
        }
    }
    if (preferred.w>0 && preferred.h>0 && int(w)>=preferred.w && int(h)>=preferred.h &&
        int(w)-preferred.w<16 && int(h)-preferred.h<16)
        fmt.crop={0,0,preferred.w,preferred.h};
    return fmt;
}
Image sampleBgra(IMFSample* smp,Dims size,int stride,int cap,RECT visible,Image im) {
    if (size.w<1 || size.h<1 || size.w>16384 || size.h>16384) fail(L"无效的视频画面尺寸。");
    com_ptr<IMFMediaBuffer> buff;
    check_hresult(smp->ConvertToContiguousBuffer(buff.put()));
    BYTE* row{};
    LONG step=stride;
    auto buf=buff.try_as<IMF2DBuffer>();
    if (buf) check_hresult(buf->Lock2D(&row,&step));
    else {
        DWORD len{};
        check_hresult(buff->Lock(&row,nullptr,&len));
        if (step==0) step=size.w*4;
        if (uint64_t(std::abs(int64_t(step)))*size.h>len) {
            buff->Unlock(); fail(L"视频数据不完整。");
        }
        if (step<0) row+=size_t(-step)*(size.h-1);
    }
    Finally release([&]{ if(buf) buf->Unlock2D(); else buff->Unlock(); });
    if (abs(int64_t(step)) < size.w*4) fail(L"视频数据格式无效。");
    if (!IsRectEmpty(&visible)) {
        if (visible.left<0 || visible.top<0 || visible.right>size.w || visible.bottom>size.h)
            fail(L"无法读取视频可见区域。");
        row+=ptrdiff_t(visible.top)*step+visible.left*4;
        size=sizeOf(visible);
    }
    Dims dst=cap?fit(size,cap,false):size;
    im.w=dst.w;im.h=dst.h;
    im.bgra.resize(size_t(dst.w)*dst.h*4);
    for (int y=0;y<dst.h;y++) {
        const auto* src=reinterpret_cast<const UINT*>(row+ptrdiff_t(y*size.h/dst.h)*step);
        auto* dest=reinterpret_cast<UINT*>(im.bgra.data())+size_t(y)*dst.w;
        if (dst.w==size.w) {
            for (int x=0;x<dst.w;x++) dest[x]=src[x]|0xff000000;
        } else {
            for (int x=0;x<dst.w;x++) dest[x]=src[x*size.w/dst.w]|0xff000000;
        }
    }
    return im;
}
Image readVideo(const fs::path& p,Tick when,int cap,Clip* info) {
    auto a=attributes();
    check_hresult(a->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE));
    com_ptr<IMFSourceReader> r;
    require(MFCreateSourceReaderFromURL(p.c_str(),a.get(),r.put()),L"无法读取视频。");
    constexpr DWORD stream=DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
    r->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS),FALSE);
    check_hresult(r->SetStreamSelection(stream,TRUE));
    auto rgb=typeOf(MFMediaType_Video,MFVideoFormat_RGB32);
    check_hresult(r->SetCurrentMediaType(stream,nullptr,rgb.get()));
    com_ptr<IMFMediaType> current;
    check_hresult(r->GetCurrentMediaType(stream,current.put()));
    UINT w{},h{};
    check_hresult(MFGetAttributeSize(current.get(),MF_MT_FRAME_SIZE,&w,&h));
    auto initial=displayLayout(current.get());
    PROPVARIANT duration{};
    Tick total=0;
    if (SUCCEEDED(r->GetPresentationAttribute(DWORD(MF_SOURCE_READER_MEDIASOURCE),MF_PD_DURATION,&duration))) {
        total=duration.hVal.QuadPart;
        PropVariantClear(&duration);
    }
    if (info) {
        info->file=p; info->duration=total; info->size={int(w),int(h)}; info->png=false;
        UINT rate{},div{};
        if (SUCCEEDED(MFGetAttributeRatio(current.get(),MF_MT_FRAME_RATE,&rate,&div)) && div)
            info->fps=double(rate)/div;
        com_ptr<IMFMediaType> audio;
        info->hasAudio=SUCCEEDED(r->GetNativeMediaType(DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM),0,audio.put()));
    }
    Tick offset=0;
    if (when>0) {
        if (total>0) when=std::min(when,std::max<Tick>(0,total-1));
        com_ptr<IMFSample> first;
        DWORD flags{};
        check_hresult(r->ReadSample(stream,0,nullptr,&flags,&offset,first.put()));
        if(!first)offset=0;
        first=nullptr;
        PROPVARIANT seek{}; seek.vt=VT_I8; seek.hVal.QuadPart=std::max<Tick>(0,when-125*ms);
        if (FAILED(r->SetCurrentPosition(GUID_NULL,seek))) when=0;
    }
    com_ptr<IMFSample> last;
    // Allow for two-second GOPs at 240 fps plus the seek preroll.
    UINT fpsN{},fpsD{};
    int limit=360;
    if(SUCCEEDED(MFGetAttributeRatio(current.get(),MF_MT_FRAME_RATE,&fpsN,&fpsD)) && fpsD)
        limit=std::clamp(int(std::min(720.,std::ceil(2.5*fpsN/fpsD))),360,720);
    for (int i=0;i<limit;i++) {
        com_ptr<IMFSample> smp;
        DWORD flags{}; LONGLONG ts{};
        check_hresult(r->ReadSample(stream,0,nullptr,&flags,&ts,smp.put()));
        if (smp) {
            if(last && ts-offset>when+ms/10)break;
            last=std::move(smp);
            if(ts-offset+ms/10>=when)break;
        }
        if (flags&(MF_SOURCE_READERF_ENDOFSTREAM|MF_SOURCE_READERF_ERROR)) break;
    }
    if (last) {
        current=nullptr;
        check_hresult(r->GetCurrentMediaType(stream,current.put()));
        auto actual=displayLayout(current.get(),initial.visible());
        if (info) info->size=actual.visible();
        return actual.image(last.get(),cap);
    }
    fail(L"视频中没有可读取的画面。");
}
} // namespace qf
