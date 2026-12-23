#include "focus.hpp"
#include "wallpaper.hpp"
#include <bcrypt.h>
#include <fstream>
#include <limits>

namespace qf {
namespace {
float ease(float x) {
    x=std::clamp(x,0.f,1.f);
    return x*x*x*(10+x*(-15+6*x));
}
auto lower(const vector<Cue>& cues,Tick at) {
    return std::lower_bound(cues.begin(),cues.end(),at,[](const Cue& c,Tick t){return c.time<t;});
}
Pointer cursorAt(const vector<Cue>& cues,Tick t) {
    auto it=lower(cues,t+1);
    if(it==cues.begin())return {};
    auto& a=*(it-1);
    if(a.action==3)return {};
    if(it==cues.end()||it->action==3||it->time-a.time>120*ms)return {a.x,a.y,true,false};
    float u=float(t-a.time)/float(it->time-a.time);
    return {std::lerp(a.x,it->x,u),std::lerp(a.y,it->y,u),true,false};
}
// Evaluate independently for each output time, including scrubs and GIFs.
// Limit the neighbourhood to this continuous visit to the captured region.
// A click pins the hotspot to its recorded location, even during a fast sweep.
void pointerFrame(const Project& p,Tick t,FocusFrame& out) {
    const auto& style=p.edits.cursor;
    if(p.cues.empty() || (!style.separate && !p.edits.halo))return;
    const auto& track=p.cues;
    auto split=lower(track,t+1);
    auto pos=cursorAt(track,t);
    out.tint=style.color;
    Tick nearClick=sec,elapsed=sec;
    if(style.separate) {
        auto prior=split;
        Tick start=0,end=std::numeric_limits<Tick>::max();
        for(int i=0;i<64 && prior!=track.begin();i++) {
            const auto& c=*--prior;
            if(t-c.time>450*ms)break;
            if(c.action==3) {start=c.time;break;}
            if(c.action==1 && elapsed==sec) {
                nearClick=elapsed=t-c.time;
                if(style.pulse && elapsed<420*ms) {
                    out.click={c.x,c.y,true,false};
                    out.pulse=float(elapsed)/(420*ms);
                }
            }
        }
        auto next=split;
        for(int i=0;i<24 && next!=track.end() && next->time<=t+150*ms;i++,++next) {
            if(next->action==3){end=next->time;break;}
            if(next->action==1)nearClick=std::min(nearClick,next->time-t);
        }
        if(pos.inside && style.smooth>0 && nearClick>0) {
            const Tick radius=(style.smooth==1?72:138)*ms;
            float sx=0,sy=0,total=0;
            for(int i=-6;i<=6;++i) {
                Tick at=t+radius*i/6;
                if(at<start || at>=end)continue;
                auto point=cursorAt(track,at);
                if(!point.inside)continue;
                float weight=float(7-abs(i));
                sx+=weight*point.x;sy+=weight*point.y;total+=weight;
            }
            if(total>0) {
                float amount=ease(float(nearClick)/radius);
                pos.x=std::lerp(pos.x,sx/total,amount);
                pos.y=std::lerp(pos.y,sy/total,amount);
            }
        }
        if(style.shown() && pos.inside) {
            out.tip=pos;
            out.shape=style.shape;
            if(style.shape==5){out.art=style.art;out.hotX=style.hotX;out.hotY=style.hotY;}
            float bounce=1.f;
            if(style.pulse && elapsed<225*ms) {
                float u=float(elapsed)/(225*ms);
                bounce=1.f-.18f*std::sin(u*6.2831853f)*(1.f-u);
            }
            out.scale=style.scale*.01f*bounce;
        }
    }
    if(p.edits.halo)out.halo=pos;
}
// A symmetric temporal filter is possible in an offline editor. It anticipates
// a click and dampens rapid mouse jitter. Samples have uniform time weight even
// when capture dropped frames, was paused, or recorded only sparse positions.
Pointer aim(const Project& p,const Shot& s,Tick t) {
    Pointer start{s.x,s.y,true,false};
    if(!s.follow || p.cues.empty())return start;
    float sum=0,x=0,y=0;
    for(int i=-6;i<=6;i++) {
        Tick when=std::clamp<Tick>(t+50*ms+i*55*ms,s.begin,s.end);
        auto a=cursorAt(p.cues,when);
        if(!a.inside) {
            // Keep the last valid focus when the pointer leaves the source.
            auto it=lower(p.cues,when);
            if(it!=p.cues.begin() && (it-1)->action==3)--it;
            if(it==p.cues.begin())continue;
            a={(it-1)->x,(it-1)->y,true,false};
        }
        float w=float((7-abs(i))*(7-abs(i)));
        x+=w*a.x;y+=w*a.y;sum+=w;
    }
    if(sum<1)return start;
    x/=sum;y/=sum;
    auto pan=[&](float anchor,float pos){
        float d=pos-anchor;
        float hold=12.f/s.percent;
        float drift=d*ease((abs(d)-hold)/(1.6f*hold));
        return anchor+drift*ease(float(t-s.begin-260*ms)/(480*ms));
    };
    return {pan(s.x,x),pan(s.y,y),true,false};
}
} // namespace

void sampleCursor(Project& p,Pointer m,Tick at,bool manual) {
    auto& track=p.cues;
    if(track.size()>=maxCues || at<0 || (!track.empty() && at<track.back().time))return;
    if(!m.inside) {
        if(!track.empty() && track.back().action!=3) track.push_back({at,0,0,3});
        return;
    }
    if(!track.empty() && !manual && !m.clicked && track.back().action!=3) {
        auto& q=track.back();
        if(at-q.time<32*ms)return;
        if(at-q.time<350*ms && abs(m.x-q.x)+abs(m.y-q.y)<.00025f)return;
    }
    track.push_back({at,std::clamp(m.x,0.f,1.f),std::clamp(m.y,0.f,1.f),manual?2u:m.clicked?1u:0u});
}
void generateShots(Project& p,Tick duration,int percent) {
    auto& timeline=p.edits.shots;timeline.clear();p.edits.zoomMuted=false;
    if(duration<minShot)return;
    for(auto& c:p.cues) {
        if((c.action!=1 && c.action!=2) || c.time>=duration)continue;
        Tick begin=std::max<Tick>(0,c.time-320*ms);
        Tick end=std::min(duration,c.time+(c.action==2?2500:1960)*ms);
        if(!timeline.empty() && begin<=timeline.back().end+350*ms) {
            timeline.back().end=std::max(end,timeline.back().end);
        } else if(timeline.size()<maxShots) {
            timeline.push_back({begin,end,c.x,c.y,std::clamp(percent,110,450),true});
        }
    }
}
// Review mode starts with only deliberate shortcut marks. Sparse generation
// avoids extending a shot on every click. Reserve a clean gap around a manual
// mark, drop repeated clicks in one region and leave room between two zooms.
void chooseShots(Project& p,Tick duration,int percent,bool marksOnly) {
    auto& timeline=p.edits.shots;timeline.clear();p.edits.zoomMuted=false;
    if(duration<minShot)return;
    auto next=p.cues.begin();
    Tick last=-20*sec;
    float x=0,y=0;
    for(auto it=p.cues.begin();it!=p.cues.end() && timeline.size()<maxShots;++it){
        auto& c=*it;
        if(c.time>=duration)break;
        bool manual=c.action==2;
        if(!manual && (marksOnly || c.action!=1))continue;
        if(!manual) {
            if(c.time-last<6*sec)continue;
            if(c.time-last<12*sec && abs(c.x-x)+abs(c.y-y)<.12f)continue;
            if(next<it)next=it;
            while(next!=p.cues.end() && next->action!=2)++next;
            if(next!=p.cues.end() && next->time<duration && next->time-c.time<3*sec)continue;
        }
        Tick a=std::max<Tick>(0,c.time-280*ms);
        Tick b=std::min(duration,c.time+(manual?2300:1720)*ms);
        if(!timeline.empty() && a<=timeline.back().end+160*ms) {
            if(manual)timeline.back().end=std::max(timeline.back().end,b);
        } else if(b-a>=minShot) {
            timeline.push_back({a,b,c.x,c.y,std::clamp(percent,110,450),manual});
        }
        last=c.time;x=c.x;y=c.y;
    }
}
int shotAt(const Project& p,Tick at) {
    auto& shots=p.edits.shots;
    auto it=std::upper_bound(shots.begin(),shots.end(),at,[](Tick t,const Shot& s){return t<s.begin;});
    if(it==shots.begin() || at>=(it-1)->end)return -1;
    return int(it-shots.begin())-1;
}
FocusFrame viewAt(const Project& p,Tick t) {
    FocusFrame out;
    out.backdrop=p.edits.backdrop;out.time=t;
    int i=shotAt(p,t);
    if(i>=0 && !p.edits.zoomMuted) {
        auto& s=p.edits.shots[i];
        auto c=aim(p,s,t);
        Tick ramp=std::min<Tick>(p.edits.easing*ms,(s.end-s.begin)*2/5);
        float strength=ramp?ease(float(std::min(t-s.begin,s.end-t))/ramp):1.f;
        float target=100.f/s.percent;
        float width=1.f-(1.f-target)*strength;
        out.view.span=width;
        out.view.originX=std::clamp(c.x-target*.5f,0.f,1.f-target)*strength;
        out.view.originY=std::clamp(c.y-target*.5f,0.f,1.f-target)*strength;
    }
    pointerFrame(p,t,out);
    for(auto& a:p.edits.covers)if(a.begin<=t && t<a.end && out.count<maxCovers) {
        out.areas[out.count++]={a.left,a.top,a.right,a.bottom};
        auto hide=[&](Pointer& q){
            if(q.x>=a.left && q.x<=a.right && q.y>=a.top && q.y<=a.bottom)q.inside=false;
        };
        hide(out.click);hide(out.tip);hide(out.halo);
    }
    return out;
}

namespace {
constexpr uint64_t magic=0x0131465a46475151ull;
// New choices are encoded only when present. A 1.1/1.2 project without
// optional data retains the original on-disk layout. A custom cursor is a
// bounded, premultiplied bitmap in the project, never an external path.
constexpr auto choicesMagic=magic+0x0200000000000000ull;
struct TipRecord {uint32_t width{},height{};float hotX{},hotY{};};
static_assert(sizeof(TipRecord)==16);
bool validTip(const TipRecord& t){
    return t.width>0 && t.height>0 && t.width<=256 && t.height<=256 &&
           t.hotX>=0 && t.hotX<=1 && t.hotY>=0 && t.hotY<=1;
}
bool validPixels(const Image& im){
    bool seen=false;
    for(size_t i=0;i<im.bgra.size();i+=4){
        auto alpha=im.bgra[i+3];
        if(im.bgra[i]>alpha || im.bgra[i+1]>alpha || im.bgra[i+2]>alpha)return false;
        seen|=alpha!=0;
    }
    return seen;
}
struct FileHeader {
    uint64_t code{},bytes{},stamp{};
    Tick duration{};
    uint32_t cues{},shots{},areas{},easing{},halo{},reserved{};
};
struct Sample { Tick t; uint16_t x,y; uint32_t action; };
struct Segment { Tick begin,end; float x,y; int percent; uint32_t follow; };
static_assert(sizeof(FileHeader)==56 && sizeof(Sample)==16 && sizeof(Segment)==32 && sizeof(Cover)==32);
constexpr auto problem=L"镜头文件损坏、版本过旧或与视频不匹配。原片仍可播放。";
// A zero in the former reserved word represents a 1.1 recording.
// Only independent cursor tracks need the extension. The old video never
// acquires an extra arrow when opened in a newer version.
uint32_t encodeCursor(const CursorStyle& c) {
    if(!c.separate)return 0;
    if(c.scale<75 || c.scale>250 || c.scale%25 || c.scale==225 || c.shape<0 || c.shape>5 || c.color<0 || c.color>3 ||
        c.smooth<0 || c.smooth>2)fail(tr(problem));
    return 0x51000000u|unsigned(c.shape)|(unsigned(c.smooth)<<3)|(unsigned(c.pulse)<<5)|
        (unsigned(c.color)<<6)|(unsigned(c.scale)<<8);
}
CursorStyle decodeCursor(uint32_t flags) {
    CursorStyle c;
    if(!flags)return c;
    c.separate=true;c.shape=int(flags&7);c.smooth=int((flags>>3)&3);
    c.pulse=(flags&32)!=0;c.color=int((flags>>6)&3);c.scale=int((flags>>8)&255);
    if(encodeCursor(c)!=flags)fail(tr(problem));
    return c;
}
uint64_t fingerprint(const fs::path& path,uint64_t bytes) {
    std::ifstream f(path,std::ios::binary);
    uint64_t k=14695981039346656037ull;
    for(auto offset:std::array<uint64_t,3>{0,bytes/2,bytes>2048?bytes-2048:0}) {
        unsigned char buffer[2048];
        auto n=std::min<uint64_t>(sizeof buffer,bytes-offset);
        f.seekg(std::streamoff(offset));
        if(!f.read((char*)buffer,n)) fail(tr(L"读取原片失败，请检查视频文件。"));
        for (size_t i=0;i<n;++i)k=(k^buffer[i])*1099511628211ull;
    }
    return k;
}
// No paths from a .qfz are ever opened. The optional record identifies a
// companion file by content in a single directory next to the source movie.
// A missing companion does not discard cursor tracks or privacy masks.
struct CanvasRecord {
    int style{},video{},zoom{},x{},y{},bx{},by{},radius{};
    Tick offset{};
    uint32_t format{},dimensions{};
    uint64_t bytes{},stamp{};
    std::array<BYTE,32> id{};
};
static_assert(sizeof(CanvasRecord)==96);
constexpr auto framed=magic+0x0100000000000000ull;
constexpr const wchar_t* formats[]{L"",L".png",L".jpg",L".jpeg",L".bmp",L".gif",L".webp",L".jfif",L".tif",L".tiff",L".mp4",L".m4v"};
constexpr auto mediaProblem=L"背景素材缺失、已被替换或无法复制。请重新选择素材并检查原片文件夹。";
std::array<BYTE,32> digest(const fs::path& p) {
    BCRYPT_HASH_HANDLE hash{};
    if(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&hash,nullptr,0,nullptr,0,0)<0)fail(tr(mediaProblem));
    Finally cleanup([&]{BCryptDestroyHash(hash);});
    std::ifstream file(p,std::ios::binary);
    if(!file)fail(tr(mediaProblem));
    vector<BYTE> buffer(512*1024);
    while(file) {
        file.read((char*)buffer.data(),std::streamsize(buffer.size()));
        auto n=ULONG(file.gcount());
        if(n && BCryptHashData(hash,buffer.data(),n,0)<0)fail(tr(mediaProblem));
    }
    std::array<BYTE,32> result;
    if(!file.eof() || BCryptFinishHash(hash,result.data(),ULONG(result.size()),0)<0)fail(tr(mediaProblem));
    return result;
}
fs::path canvasPath(const fs::path& movie,const CanvasRecord& rec) {
    constexpr auto hex=L"0123456789abcdef";
    wstring name=L"bg-";
    for(BYTE n:rec.id){name+=hex[n>>4];name+=hex[n&15];}
    return movie.parent_path()/L"WinkNya Assets"/(name+formats[rec.format]);
}
bool ordinaryDirectory(const fs::path& folder) {
    auto attr=GetFileAttributesW(folder.c_str());
    return attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_DIRECTORY) && !(attr&FILE_ATTRIBUTE_REPARSE_POINT);
}
CanvasRecord archiveCanvas(const fs::path& movie,const Backdrop& b) {
    if(!b.valid() || !b.style)fail(tr(problem));
    CanvasRecord r{b.style,b.video,b.zoom,b.x,b.y,b.bx,b.by,b.radius,b.offset};
    r.dimensions=unsigned(b.width)|(unsigned(b.height)<<16);
    if(!b.external())return r;
    if(!mediaAvailable(b))fail(tr(mediaProblem));
    for(unsigned i=1;i<std::size(formats);++i)
        if(!_wcsicmp(formats[i],b.file.extension().c_str()))r.format=i;
    if(!r.format)fail(tr(mediaProblem));
    r.bytes=fs::file_size(b.file);r.stamp=fingerprint(b.file,r.bytes);r.id=digest(b.file);
    auto dest=canvasPath(movie,r),folder=dest.parent_path();
    fs::create_directories(folder);
    if(!ordinaryDirectory(folder))fail(tr(mediaProblem));
    if(fs::exists(dest)) {
        if((GetFileAttributesW(dest.c_str())&FILE_ATTRIBUTE_REPARSE_POINT) ||
           fs::file_size(dest)!=r.bytes || (!fs::equivalent(b.file,dest) && digest(dest)!=r.id))fail(tr(mediaProblem));
        return r;
    }
    ensureSpace(folder,r.bytes+1024*1024);
    auto temp=folder/(L".bg-"+to_wstring(GetCurrentProcessId())+L"-"+to_wstring(clockNow())+L".tmp");
    if(!CopyFileW(b.file.c_str(),temp.c_str(),TRUE))fail(tr(mediaProblem));
    Finally remove([&]{DeleteFileW(temp.c_str());});
    SetFileAttributesW(temp.c_str(),FILE_ATTRIBUTE_NORMAL);
    if(fs::file_size(temp)!=r.bytes || digest(temp)!=r.id ||
       !MoveFileExW(temp.c_str(),dest.c_str(),MOVEFILE_WRITE_THROUGH))fail(tr(mediaProblem));
    return r;
}
Backdrop restoreCanvas(const fs::path& movie,const CanvasRecord& r) {
    Backdrop b{r.style,r.video,r.zoom,r.x,r.y,r.bx,r.by,r.radius,r.offset,{}};
    b.width=int(r.dimensions&65535);b.height=int(r.dimensions>>16);
    if(!b.valid() || !b.style || r.format>=std::size(formats) ||
       b.external()!=bool(r.format) || (b.style!=4 && r.offset))fail(tr(problem));
    if(!b.external())return b;
    if(!r.bytes || (r.format>=10)!=(b.style==4))fail(tr(problem));
    auto path=canvasPath(movie,r);
    if(GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES) {
        for(auto dir:{L"Frayvu Assets",L"轻帧素材"}){
            auto legacy=movie.parent_path()/dir/path.filename();
            if(GetFileAttributesW(legacy.c_str())!=INVALID_FILE_ATTRIBUTES){path=legacy;break;}
        }
    }
    b.file=path;
    // A quick stamp (start/middle/end) avoids hashing a large movie on every
    // open. The complete SHA-256 is checked during archival and deduplication.
    try {
        if(!ordinaryDirectory(path.parent_path()) || !mediaAvailable(b) || fs::file_size(path)!=r.bytes ||
           r.stamp!=fingerprint(path,r.bytes))b.file.clear();
    } catch(...) {b.file.clear();}
    return b;
}
bool unit(float t) {return t>=0.f && t<=1.f;}
bool validRange(Tick a,Tick b,Tick duration) {return a>=0 && b<=duration && a<b;}
}
// A default is opt-in. It contains just the scaled, premultiplied bitmap,
// size and hotspot. Never remember which file or project supplied it.
namespace {
struct DefaultTip { uint32_t tag{},scale{};TipRecord info{}; };
constexpr auto defaultTag=0x31544651u;
fs::path defaultTipFile(){return configPath().parent_path()/L"pointer.qfp";}
}
CursorStyle preferredPointer() noexcept {
    try {
        auto path=defaultTipFile();
        auto flags=GetFileAttributesW(path.c_str());
        if(flags==INVALID_FILE_ATTRIBUTES || flags&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))return {};
        std::ifstream in(path,std::ios::binary);
        DefaultTip h;
        if(!in.read((char*)&h,sizeof h) || h.tag!=defaultTag || !validTip(h.info))return {};
        auto size=h.info.width*h.info.height*4;
        if(fs::file_size(path)!=sizeof h+size)return {};
        CursorStyle style;
        style.separate=true;style.shape=5;style.scale=int(h.scale);
        encodeCursor(style);
        style.hotX=h.info.hotX;style.hotY=h.info.hotY;
        auto image=std::make_shared<Image>();
        image->w=int(h.info.width);image->h=int(h.info.height);image->bgra.resize(size);
        if(!in.read((char*)image->bgra.data(),size) || !validPixels(*image))return {};
        style.art=std::move(image);
        return style;
    } catch (...) {return {};}
}
void saveDefaultPointer(const CursorStyle& s) {
    auto path=defaultTipFile();
    const auto error=tr(L"无法保存默认图案，请检查 WinkNya 设置目录的写入权限。");
    if(!s.art) {
        if(!DeleteFileW(path.c_str()) && GetLastError()!=ERROR_FILE_NOT_FOUND && GetLastError()!=ERROR_PATH_NOT_FOUND)fail(error);
        return;
    }
    const auto& im=*s.art;
    DefaultTip h{defaultTag,unsigned(s.scale),{unsigned(im.w),unsigned(im.h),s.hotX,s.hotY}};
    if(!s.separate || !encodeCursor(s) || !validTip(h.info) || im.bgra.size()!=size_t(im.w)*im.h*4 || !validPixels(im))fail(error);
    fs::create_directories(path.parent_path());
    auto temp=path;temp+=L"."+to_wstring(GetCurrentProcessId())+L"."+to_wstring(clockNow());
    HANDLE out=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(out==INVALID_HANDLE_VALUE)fail(error);
    Finally cleanup([&]{if(out!=INVALID_HANDLE_VALUE)CloseHandle(out);DeleteFileW(temp.c_str());});
    DWORD sent=0;
    if(!WriteFile(out,&h,sizeof h,&sent,nullptr) || sent!=sizeof h ||
       !WriteFile(out,im.bgra.data(),DWORD(im.bgra.size()),&sent,nullptr) || sent!=im.bgra.size() || !FlushFileBuffers(out))fail(error);
    CloseHandle(out);out=INVALID_HANDLE_VALUE;
    if(!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH|MOVEFILE_REPLACE_EXISTING))fail(error);
}
fs::path focusPath(const fs::path& movie) {
    fs::path path=movie;path+=L".qfz";
    return path;
}
bool loadProject(const Clip& clip,Project& dst) {
    auto path=focusPath(clip.file);
    if(!fs::exists(path))return false;
    if(!fs::is_regular_file(path) || GetFileAttributesW(path.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)fail(tr(problem));
    std::ifstream f(path,std::ios::binary);
    auto read=[&](auto& x){if(!f.read((char*)&x,sizeof x))fail(tr(problem));};
    FileHeader h;read(h);
    bool extended=h.code==choicesMagic;
    bool canvas=h.code==framed || (extended && (h.halo&8));
    bool art=extended && (h.halo&16);
    uint64_t body=sizeof h+h.cues*sizeof(Sample)+h.shots*sizeof(Segment)+h.areas*sizeof(Cover)+(canvas?sizeof(CanvasRecord):0);
    uint64_t bytes=fs::file_size(path);
    if((h.code!=magic && h.code!=framed && !extended) || h.cues>maxCues || h.shots>maxShots || h.areas>maxCovers ||
       h.duration<=0 || h.duration>72*3600*sec || abs(h.duration-clip.duration)>2*sec ||
       h.halo>(extended?31u:1u) || h.easing>1200 ||
       (art?(bytes<body+sizeof(TipRecord)+4 || bytes>body+sizeof(TipRecord)+256*256*4):bytes!=body) ||
       fs::file_size(clip.file)!=h.bytes || h.stamp!=fingerprint(clip.file,h.bytes))fail(tr(problem));
    Project next;
    auto& style=next.edits.cursor;
    style=decodeCursor(h.reserved);style.hidden=(h.halo&4)!=0;
    if((style.shape==5 && !art) || (!style.separate && (art || style.hidden)))fail(tr(problem));
    next.edits.zoomMuted=(h.halo&2)!=0;
    next.edits.easing=int(h.easing);next.edits.halo=(h.halo&1)!=0;
    next.cues.reserve(h.cues);
    Tick last=0;
    for(uint32_t i=0;i<h.cues;i++) {
        Sample c;read(c);
        if(c.action>3 || c.t<last || c.t>h.duration+2*sec)fail(tr(problem));
        last=c.t;
        next.cues.push_back({c.t,c.x/65535.f,c.y/65535.f,c.action});
    }
    last=0;
    for(uint32_t i=0;i<h.shots;i++) {
        Segment s;read(s);
        if(!validRange(s.begin,s.end,h.duration) || s.begin<last || s.follow>1 || !unit(s.x) || !unit(s.y) ||
            s.percent<110 || s.percent>450)fail(tr(problem));
        last=s.end;
        Tick end=s.end==h.duration?clip.duration:std::min(s.end,clip.duration);
        if(end-s.begin>=minShot)next.edits.shots.push_back({s.begin,end,s.x,s.y,s.percent,s.follow!=0});
    }
    for(uint32_t i=0;i<h.areas;i++) {
        Cover c;read(c);
        if(!validRange(c.begin,c.end,h.duration) || !unit(c.left) || !unit(c.top) || !unit(c.right) ||
            !unit(c.bottom) || c.right<=c.left || c.bottom<=c.top)fail(tr(problem));
        if(c.end==h.duration)c.end=clip.duration;
        c.end=std::min(clip.duration,c.end);
        if(c.begin<c.end)next.edits.covers.push_back(c);
    }
    if(canvas) {
        CanvasRecord layout;read(layout);
        next.edits.backdrop=restoreCanvas(clip.file,layout);
    }
    if(art){
        TipRecord info;read(info);
        if(!validTip(info) || bytes!=body+sizeof info+info.width*info.height*4)fail(tr(problem));
        auto im=std::make_shared<Image>();
        im->w=int(info.width);im->h=int(info.height);
        im->bgra.resize(info.width*info.height*4);
        if(!f.read((char*)im->bgra.data(),std::streamsize(im->bgra.size())) || !validPixels(*im))fail(tr(problem));
        style.hotX=info.hotX;style.hotY=info.hotY;style.art=std::move(im);
    }
    dst=std::move(next);return true;
}

void trimProject(const Clip& source,Tick start,Clip& excerpt) {
    // Trimming a studio recording keeps its companion timeline in sync. Only
    // samples belonging to the retained interval are written to the new file.
    Project p;
    try {
        if(!loadProject(source,p))return;
        Tick end=start+excerpt.duration;
        Project kept;
        auto& e=kept.edits;
        e.halo=p.edits.halo;e.zoomMuted=p.edits.zoomMuted;e.easing=p.edits.easing;e.cursor=p.edits.cursor;
        e.backdrop=p.edits.backdrop;
        if(e.backdrop.style==4)e.backdrop.offset+=start;
        auto cursor=cursorAt(p.cues,start);
        if(cursor.inside)sampleCursor(kept,cursor,0,false);
        for(auto sample:p.cues)if(sample.time>=start && sample.time<end && kept.cues.size()<maxCues) {
            sample.time-=start;kept.cues.push_back(sample);
        }
        for(auto lens:p.edits.shots) {
            if(lens.end<=start || lens.begin>=end)continue;
            if(lens.begin<start && lens.follow && cursor.inside){lens.x=cursor.x;lens.y=cursor.y;}
            lens.begin=std::max<Tick>(0,lens.begin-start);
            lens.end=std::min(excerpt.duration,lens.end-start);
            if(lens.end-lens.begin>=minShot)e.shots.push_back(lens);
        }
        for(auto area:p.edits.covers) {
            if(area.end<=start || area.begin>=end)continue;
            area.begin=std::max<Tick>(0,area.begin-start);
            area.end=std::min(excerpt.duration,area.end-start);
            if(area.begin<area.end)e.covers.push_back(area);
        }
        if(!kept.cues.empty() || !e.shots.empty() || !e.covers.empty() || e.backdrop.style || e.cursor.separate) {
            saveProject(excerpt,kept);
            excerpt.hasProject=true;
        }
    } catch (...) {excerpt.warning=tr(L"剪辑已保存，但未能复制镜头轨道。")+describe();}
}
fs::path saveProject(const Clip& clip,const Project& p,bool replace) {
    auto path=focusPath(clip.file);
    if(p.cues.size()>maxCues || p.edits.shots.size()>maxShots || p.edits.covers.size()>maxCovers ||
        clip.duration<=0)fail(tr(problem));
    bool exists=fs::exists(path);
    if(exists) {
        if(!replace)fail(tr(L"同名镜头文件已存在，未覆盖。"));
        Project old;
        if(!loadProject(clip,old))fail(tr(problem));
    }
    auto bytes=fs::file_size(clip.file);
    FileHeader h{magic,bytes,fingerprint(clip.file,bytes),clip.duration,uint32_t(p.cues.size()),
        uint32_t(p.edits.shots.size()),uint32_t(p.edits.covers.size()),uint32_t(p.edits.easing),p.edits.halo,encodeCursor(p.edits.cursor)};
    const auto& style=p.edits.cursor;
    if((style.shape==5 && !style.art) || (!style.separate && (style.art || style.hidden)))fail(tr(problem));
    TipRecord tip;
    if(style.art){
        auto& im=*style.art;
        tip={unsigned(im.w),unsigned(im.h),style.hotX,style.hotY};
        if(!validTip(tip) || im.bgra.size()!=size_t(im.w)*im.h*4 || !validPixels(im))fail(tr(problem));
    }
    CanvasRecord layout;
    if(p.edits.backdrop.style) {
        layout=archiveCanvas(clip.file,p.edits.backdrop);
        h.code=framed;
    }
    if(p.edits.zoomMuted || style.hidden || style.art) {
        h.code=choicesMagic;
        h.halo|=(p.edits.zoomMuted?2u:0u)|(style.hidden?4u:0u)|(p.edits.backdrop.style?8u:0u)|(style.art?16u:0u);
    }
    auto temp=path;temp+=L"."+to_wstring(clockNow())+L".tmp";
    const auto error=tr(L"没有保存镜头设置。请检查原片文件夹的写入权限和可用空间。");
    HANDLE out=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(out==INVALID_HANDLE_VALUE)fail(error);
    Finally cleanup([&]{
        if(out!=INVALID_HANDLE_VALUE)CloseHandle(out);
        DeleteFileW(temp.c_str());
    });
    BYTE buffer[16384];DWORD used=0;
    auto flush=[&]{
        DWORD n=0;
        if(!WriteFile(out,buffer,used,&n,nullptr) || n!=used)fail(error);
        used=0;
    };
    auto write=[&](const auto& data){
        if(used+sizeof data>sizeof buffer)flush();
        memcpy(buffer+used,&data,sizeof data);used+=DWORD(sizeof data);
    };
    write(h);
    for(auto& c:p.cues)
        write(Sample{c.time,uint16_t(std::lround(c.x*65535)),uint16_t(std::lround(c.y*65535)),c.action});
    for(auto& s:p.edits.shots)write(Segment{s.begin,s.end,s.x,s.y,s.percent,s.follow});
    for(auto& c:p.edits.covers)write(c);
    if(p.edits.backdrop.style)write(layout);
    if(style.art){
        write(tip);flush();
        DWORD n=0;
        auto& data=style.art->bgra;
        if(!WriteFile(out,data.data(),DWORD(data.size()),&n,nullptr) || n!=data.size())fail(error);
    }
    flush();
    if(!FlushFileBuffers(out))fail(error);
    CloseHandle(out);out=INVALID_HANDLE_VALUE;
    if(!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH|(exists?MOVEFILE_REPLACE_EXISTING:0)))fail(error);
    return layout.format?canvasPath(clip.file,layout):fs::path{};
}
} // namespace qf
