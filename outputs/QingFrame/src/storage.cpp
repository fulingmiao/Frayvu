#include "base.hpp"

namespace qf {
namespace {
// Stable category names are part of the on-disk format. Only localize the
// label after parsing a known recording, never the subject or the actual path.
constexpr const wchar_t* modes[]={
    L"全屏录制",L"窗口录制",L"区域录制",L"白板录制",L"白板与屏幕",
    L"全屏截图",L"窗口截图",L"区域截图",L"白板截图"
};
// Leave space for .mp4.qfz.<ticks>.tmp, hidden working files and collisions.
constexpr size_t pathBudget=222;
bool category(const wstring& s) {
    return std::find(std::begin(modes),std::end(modes),s)!=std::end(modes);
}
bool day(const wstring& s) {
    return s.size()==10 && s[4]==L'-' && s[7]==L'-' &&
           s.find_first_not_of(L"0123456789-")==wstring::npos && std::count(s.begin(),s.end(),L'-')==2;
}
wstring modeOf(const Target& t,BoardSession board,bool png) {
    if(board!=BoardSession::Off)return modes[png?8:board==BoardSession::WithScreen?4:3];
    return modes[(png?5:0)+(t.mode==Mode::Area?2:t.mode==Mode::Window?1:0)];
}
wstring screenApp(RECT area) {
    // Prefer the top substantial application covering the centre of the captured
    // rectangle. No window or page title is needed for desktop/region recordings.
    struct Search {RECT area;DWORD pid;};
    Search result{area,0};
    EnumWindows([](HWND h,LPARAM data)->BOOL{
        auto& s=*reinterpret_cast<Search*>(data);
        DWORD pid=0,cloaked=0;
        if(!IsWindowVisible(h) || IsIconic(h) || h==GetShellWindow() ||
           !GetWindowThreadProcessId(h,&pid) || pid==GetCurrentProcessId() ||
           (GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOOLWINDOW) ||
           (SUCCEEDED(DwmGetWindowAttribute(h,DWMWA_CLOAKED,&cloaked,sizeof cloaked)) && cloaked))return TRUE;
        RECT r{},overlap{};
        const auto& a=s.area;
        if(!GetWindowRect(h,&r) || !IntersectRect(&overlap,&a,&r) ||
           !PtInRect(&overlap,{a.left+width(a)/2,a.top+height(a)/2}) ||
           int64_t(width(overlap))*height(overlap)*2<int64_t(width(a))*height(a))return TRUE;
        s.pid=pid;
        return FALSE;
    },reinterpret_cast<LPARAM>(&result));
    if(!result.pid)return {};
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,result.pid);
    if(!process)return {};
    wchar_t exe[2048]{};
    DWORD n=DWORD(std::size(exe));
    bool ok=QueryFullProcessImageNameW(process,0,exe,&n)!=FALSE;
    CloseHandle(process);
    return ok?fs::path(exe).stem().wstring():wstring{};
}
wstring subjectOf(const Options& o,const Target& t,BoardSession board) {
    if(o.storage!=0)return {};
    auto topic=safeSubject(o.topic);
    if(!topic.empty())return topic;
    if(board!=BoardSession::Off) {
        auto name=safeSubject(t.handout);
        return name.empty()?L"自由书写":name;
    }
    if(t.mode==Mode::Window){
        auto title=safeSubject(t.title);
        return title.empty()?L"未命名窗口":title;
    }
    auto name=safeSubject(screenApp(t.mode==Mode::Area?t.area:t.screen));
    if(!name.empty())return name;
    auto device=safeSubject(t.title);
    if(device.empty())device=L"桌面";
    if(t.mode==Mode::Area)device+=L" "+to_wstring(width(t.area))+L"×"+to_wstring(height(t.area));
    return device;
}
struct Parts {
    wstring stamp,date,mode,subject,extra;
    wstring stem() const {
        return stamp+(mode.empty()?L"":L"_"+mode)+(subject.empty()?L"":L"_"+subject)+extra;
    }
    fs::path path(const fs::path& root,const wstring& ext) const {
        auto dir=root;
        if(!mode.empty()){
            dir/=mode;
            if(!subject.empty())dir/=subject;
            dir/=date;
        }
        return dir/(stem()+ext);
    }
};
Parts timestamp(SYSTEMTIME t={}) {
    if(!t.wYear)GetLocalTime(&t);
    wchar_t stamp[48]{},date[16]{};
    swprintf_s(stamp,L"WinkNya_%04d%02d%02d_%02d%02d%02d",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
    swprintf_s(date,L"%04d-%02d-%02d",t.wYear,t.wMonth,t.wDay);
    return {stamp,date,{},{},{}};
}
Parts captureParts(const Options& o,const Target& t,BoardSession board,bool png,SYSTEMTIME time={}) {
    auto parts=timestamp(time);
    if(o.storage!=2)parts.mode=modeOf(t,board,png);
    parts.subject=subjectOf(o,t,board);
    return parts;
}
std::optional<Parts> parse(const fs::path& file) {
    auto parent=file.parent_path();
    Parts p;
    p.date=parent.filename().wstring();
    if(!day(p.date))return {};
    auto stem=file.stem().wstring();
    if(!stem.starts_with(L"WinkNya_") && !stem.starts_with(L"Frayvu_"))return {};
    const auto start=stem.find(L'_')+1;
    if(stem.size()<start+17 || stem[start+8]!=L'_' ||
       stem.substr(start+9,6).find_first_not_of(L"0123456789")!=wstring::npos ||
       stem.substr(start,8)!=p.date.substr(0,4)+p.date.substr(5,2)+p.date.substr(8))return {};
    p.stamp=stem.substr(0,start+15);
    auto level=parent.parent_path();
    // Try the longer layout first. The subject can equal the name of its category.
    for(bool withSubject:{true,false}){
        p.mode=(withSubject?level.parent_path():level).filename().wstring();
        if(!category(p.mode))continue;
        p.subject=withSubject?level.filename().wstring():L"";
        if(withSubject && (p.subject.empty() || safeSubject(p.subject)!=p.subject))continue;
        auto base=p.stem();
        if(stem.starts_with(base) && (stem.size()==base.size() || stem[base.size()]==L'_')){
            p.extra=stem.substr(base.size());
            return p;
        }
    }
    return {};
}
bool usableChild(const fs::path& path) {
    // Do not redirect recordings through an existing junction within a category.
    if(!CreateDirectoryW(path.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    DWORD flags=GetFileAttributesW(path.c_str());
    return flags!=INVALID_FILE_ATTRIBUTES && (flags&FILE_ATTRIBUTE_DIRECTORY) && !(flags&FILE_ATTRIBUTE_REPARSE_POINT);
}
fs::path available(const fs::path& folder,Parts p,const wstring& ext) {
    // A later _镜头_240帧 export must still fit in the same subject directory.
    // Up to five additional characters belong to a simultaneous recording's index.
    const size_t reserve=13-std::min<size_t>(13,p.extra.size());
    auto length=p.path(folder,ext).native().size()+reserve;
    if(length>pathBudget && !p.subject.empty()){
        size_t excess=(length-pathBudget+1)/2;
        p.subject=excess>=p.subject.size()?L"":safeSubject(p.subject,p.subject.size()-excess);
    }
    if(p.path(folder,ext).native().size()+reserve>pathBudget){
        p.subject.clear();p.mode.clear();
    }
    if(p.path(folder,ext).native().size()>pathBudget)
        fail(tr(L"保存路径太长，请在设置中选择较短的保存位置。"));
    fs::create_directories(folder);
    if(!p.mode.empty()){
        auto dir=folder;
        for(auto& component:{p.mode,p.subject,p.date}){
            if(component.empty())continue;
            dir/=component;
            if(!usableChild(dir)){
                // A conflicting file or an unsafe subdirectory must not prevent
                // recording. Use the selected root without crossing the link.
                p.mode.clear();p.subject.clear();break;
            }
        }
    }
    auto name=p.path(folder,ext);
    for(int i=0;i<10000;i++){
        auto file=i?name.parent_path()/(name.stem().wstring()+L"_"+to_wstring(i)+ext):name;
        if(!fs::exists(file) && !fs::exists(pendingName(file)) &&
           (ext!=L".mp4" || !fs::exists(fs::path(file.wstring()+L".qfz"))))return file;
    }
    fail(tr(L"无法生成唯一文件名。"));
}
}
wstring safeSubject(const wstring& source,size_t limit) {
    wstring out;
    bool gap=false;
    for(size_t i=0;i<source.size() && out.size()<limit;i++){
        auto c=source[i];
        if(c<=32 || c==127 || c==0x3000 || c==0x00a0 || (c>=0x2028 && c<=0x202e) ||
           (c>=0x2066 && c<=0x2069) || c==0x200e || c==0x200f || wcschr(L"<>:\"/\\|?*",c)){
            gap=!out.empty();continue;
        }
        if(c==L'.' && out.empty())continue;
        if(IS_LOW_SURROGATE(c))continue;
        if(IS_HIGH_SURROGATE(c) && (i+1>=source.size() || !IS_LOW_SURROGATE(source[i+1])))continue;
        size_t count=IS_HIGH_SURROGATE(c)?2:1;
        if(out.size()+size_t(gap)+count>limit)break;
        if(gap)out+=L' ';
        out+=c;gap=false;
        if(count==2)out+=source[++i];
    }
    while(!out.empty() && (out.back()==L' ' || out.back()==L'.'))out.pop_back();
    auto device=out.substr(0,out.find(L'.'));
    while(!device.empty() && device.back()==L' ')device.pop_back();
    for(auto& c:device)if(c>=L'a' && c<=L'z')c-=32;
    if(device==L"CON" || device==L"PRN" || device==L"AUX" || device==L"NUL" ||
       device==L"CONIN$" || device==L"CONOUT$" || device==L"CLOCK$" ||
       (device.size()==4 && (device.starts_with(L"COM") || device.starts_with(L"LPT")) &&
        wcschr(L"0123456789¹²³",device[3]))){
        if(out.size()==limit)return safeSubject(L"_"+out,limit);
        out.insert(out.begin(),L'_');
    }
    return out;
}
fs::path pendingName(const fs::path& p) {
    return p.parent_path()/(L"."+p.stem().wstring()+L".partial"+p.extension().wstring());
}
fs::path newName(const fs::path& folder,bool png,bool trim) {
    auto p=timestamp();
    if(trim)p.extra=L"_剪辑";
    return available(folder,p,png?L".png":L".mp4");
}
fs::path recordingName(const Options& o,const Target& t,BoardSession board,bool png,SYSTEMTIME time) {
    return available(o.folder,captureParts(o,t,board,png,time),png?L".png":L".mp4");
}
fs::path recordingExample(const Options& o) {
    Target t;t.mode=Mode::Window;t.title=tr(L"视频剪辑课");
    return captureParts(o,t,BoardSession::Off,false).path({},L".mp4");
}
fs::path derivedName(const Options& o,const fs::path& input,const wstring& suffix,const wstring& ext) {
    auto source=parse(input);
    auto p=source && o.storage!=2?*source:timestamp();
    if(o.storage==1)p.subject.clear();
    // Keep the original time and grouping, even after midnight. Do not grow
    // the filename indefinitely when a copy is edited or converted again.
    wstring sequence;
    if(p.extra.starts_with(L"_")){
        size_t end=p.extra.find(L'_',1);
        auto number=p.extra.substr(1,end==wstring::npos?end:end-1);
        if(!number.empty() && number.size()<=4 && number.find_first_not_of(L"0123456789")==wstring::npos)
            sequence=L"_"+number;
    }
    p.extra=sequence+suffix;
    return available(o.folder,p,ext);
}
RecordingLabel recordingLabel(const fs::path& path) {
    auto p=parse(path);
    if(!p)return {path.stem().wstring(),{}};
    const wstring mode=tr(p->mode.c_str());
    auto title=p->subject.empty()?mode:p->subject+L"  ·  "+mode;
    if(!p->extra.empty()){
        wstring extra=p->extra.substr(1);
        if(i18n::current()!=1){
            auto label=[](const wstring& part)->wstring{
                if(part==L"动图")return tr(L"动图");
                if(part==L"剪辑")return tr(L"剪辑");
                if(part==L"截图")return tr(L"截图");
                if(part==L"镜头")return tr(L"镜头");
                if(part.size()>1 && part.size()<=4 && part.back()==L'帧' &&
                   part.find_first_not_of(L"0123456789")==part.size()-1)
                    return part.substr(0,part.size()-1)+tr(L" 帧/秒");
                return part;
            };
            wstring translated;
            for(size_t start=0;;){
                auto end=extra.find(L'_',start);
                translated+=label(extra.substr(start,end-start));
                if(end==wstring::npos)break;
                translated+=L"_";
                start=end+1;
            }
            extra=std::move(translated);
        }
        title+=L"  ·  "+extra;
    }
    const auto time=p->stamp.substr(p->stamp.size()-6);
    return {title,p->date+L"  "+time.substr(0,2)+L":"+time.substr(2,2)+L":"+time.substr(4,2)};
}
vector<fs::path> recent(const fs::path& root) {
    struct Entry {fs::path file;FILETIME written;};
    vector<Entry> entries;
    // Inspect only our named categories, at most one subject and a date.
    // Flat 1.x libraries remain valid. Avoid walking unrelated user folders.
    auto scan=[&](auto& self,const fs::path& where,int depth)->void{
        WIN32_FIND_DATAW item{};
        HANDLE find=FindFirstFileExW((where/L"*").c_str(),FindExInfoBasic,&item,FindExSearchNameMatch,nullptr,0);
        if(find==INVALID_HANDLE_VALUE)return;
        Finally end([&]{FindClose(find);});
        do {
            if(item.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)continue;
            wstring name=item.cFileName;
            if(name==L"." || name==L"..")continue;
            if(item.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY){
                if(depth==0 && category(name))self(self,where/name,1);
                else if(depth==1 && safeSubject(name)==name)self(self,where/name,2);
                else if(depth==2 && day(name))self(self,where/name,3);
                continue;
            }
            if(depth==1 || (depth==2 && !day(where.filename().wstring())))continue;
            if(!name.starts_with(L"WinkNya_") && !name.starts_with(L"Frayvu_") && !name.starts_with(L"轻帧_"))continue;
            if(name.ends_with(L".partial.mp4") || name.ends_with(L".partial.png") || name.ends_with(L".partial.gif"))continue;
            if(name.ends_with(L".mp4") || name.ends_with(L".png") || name.ends_with(L".gif"))
                entries.push_back({where/name,item.ftLastWriteTime});
        }while(FindNextFileW(find,&item));
    };
    scan(scan,root,0);
    std::sort(entries.begin(),entries.end(),[](const Entry& a,const Entry& b){
        int cmp=CompareFileTime(&a.written,&b.written);
        return cmp?cmp>0:a.file>b.file;
    });
    vector<fs::path> paths;
    paths.reserve(entries.size());
    for(auto& entry:entries)paths.push_back(std::move(entry.file));
    return paths;
}
} // namespace qf
