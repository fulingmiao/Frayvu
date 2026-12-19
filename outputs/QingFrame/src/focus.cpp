#include "focus.hpp"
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
        if(style.shape && pos.inside) {
            out.tip=pos;
            out.shape=style.shape;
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
    auto& timeline=p.edits.shots;timeline.clear();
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
int shotAt(const Project& p,Tick at) {
    auto& shots=p.edits.shots;
    auto it=std::upper_bound(shots.begin(),shots.end(),at,[](Tick t,const Shot& s){return t<s.begin;});
    if(it==shots.begin() || at>=(it-1)->end)return -1;
    return int(it-shots.begin())-1;
}
FocusFrame viewAt(const Project& p,Tick t) {
    FocusFrame out;
    int i=shotAt(p,t);
    if(i>=0) {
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
    if(c.scale<75 || c.scale>250 || c.scale%25 || c.scale==225 || c.shape<0 || c.shape>4 || c.color<0 || c.color>3 ||
        c.smooth<0 || c.smooth>2)fail(problem);
    return 0x51000000u|unsigned(c.shape)|(unsigned(c.smooth)<<3)|(unsigned(c.pulse)<<5)|
        (unsigned(c.color)<<6)|(unsigned(c.scale)<<8);
}
CursorStyle decodeCursor(uint32_t flags) {
    CursorStyle c;
    if(!flags)return c;
    c.separate=true;c.shape=int(flags&7);c.smooth=int((flags>>3)&3);
    c.pulse=(flags&32)!=0;c.color=int((flags>>6)&3);c.scale=int((flags>>8)&255);
    if(encodeCursor(c)!=flags)fail(problem);
    return c;
}
uint64_t fingerprint(const fs::path& path,uint64_t bytes) {
    std::ifstream f(path,std::ios::binary);
    uint64_t k=14695981039346656037ull;
    for(auto offset:std::array<uint64_t,3>{0,bytes/2,bytes>2048?bytes-2048:0}) {
        unsigned char buffer[2048];
        auto n=std::min<uint64_t>(sizeof buffer,bytes-offset);
        f.seekg(std::streamoff(offset));
        if(!f.read((char*)buffer,n)) fail(L"读取原片失败，请检查视频文件。");
        for (size_t i=0;i<n;++i)k=(k^buffer[i])*1099511628211ull;
    }
    return k;
}
bool unit(float t) {return t>=0.f && t<=1.f;}
bool validRange(Tick a,Tick b,Tick duration) {return a>=0 && b<=duration && a<b;}
}
fs::path focusPath(const fs::path& movie) {
    fs::path path=movie;path+=L".qfz";
    return path;
}
bool loadProject(const Clip& clip,Project& dst) {
    auto path=focusPath(clip.file);
    if(!fs::exists(path))return false;
    if(!fs::is_regular_file(path) || GetFileAttributesW(path.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)fail(problem);
    std::ifstream f(path,std::ios::binary);
    auto read=[&](auto& x){if(!f.read((char*)&x,sizeof x))fail(problem);};
    FileHeader h;read(h);
    if(h.code!=magic || h.cues>maxCues || h.shots>maxShots || h.areas>maxCovers ||
       h.duration<=0 || h.duration>72*3600*sec || abs(h.duration-clip.duration)>2*sec ||
       h.halo>1 || h.easing>1200 ||
       fs::file_size(path)!=sizeof h+h.cues*sizeof(Sample)+h.shots*sizeof(Segment)+h.areas*sizeof(Cover) ||
       fs::file_size(clip.file)!=h.bytes || h.stamp!=fingerprint(clip.file,h.bytes))fail(problem);
    Project next;
    next.edits.cursor=decodeCursor(h.reserved);
    next.edits.easing=int(h.easing);next.edits.halo=h.halo!=0;
    next.cues.reserve(h.cues);
    Tick last=0;
    for(uint32_t i=0;i<h.cues;i++) {
        Sample c;read(c);
        if(c.action>3 || c.t<last || c.t>h.duration+2*sec)fail(problem);
        last=c.t;
        next.cues.push_back({c.t,c.x/65535.f,c.y/65535.f,c.action});
    }
    last=0;
    for(uint32_t i=0;i<h.shots;i++) {
        Segment s;read(s);
        if(!validRange(s.begin,s.end,h.duration) || s.begin<last || s.follow>1 || !unit(s.x) || !unit(s.y) ||
            s.percent<110 || s.percent>450)fail(problem);
        last=s.end;
        Tick end=s.end==h.duration?clip.duration:std::min(s.end,clip.duration);
        if(end-s.begin>=minShot)next.edits.shots.push_back({s.begin,end,s.x,s.y,s.percent,s.follow!=0});
    }
    for(uint32_t i=0;i<h.areas;i++) {
        Cover c;read(c);
        if(!validRange(c.begin,c.end,h.duration) || !unit(c.left) || !unit(c.top) || !unit(c.right) ||
            !unit(c.bottom) || c.right<=c.left || c.bottom<=c.top)fail(problem);
        if(c.end==h.duration)c.end=clip.duration;
        c.end=std::min(clip.duration,c.end);
        if(c.begin<c.end)next.edits.covers.push_back(c);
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
        e.halo=p.edits.halo;e.easing=p.edits.easing;e.cursor=p.edits.cursor;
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
        if(!kept.cues.empty() || !e.shots.empty() || !e.covers.empty()) {
            saveProject(excerpt,kept);
            excerpt.hasProject=true;
        }
    } catch (...) {excerpt.warning=L"剪辑已保存，但未能复制镜头轨道。"+describe();}
}
void saveProject(const Clip& clip,const Project& p,bool replace) {
    auto path=focusPath(clip.file);
    if(p.cues.size()>maxCues || p.edits.shots.size()>maxShots || p.edits.covers.size()>maxCovers ||
        clip.duration<=0)fail(problem);
    bool exists=fs::exists(path);
    if(exists) {
        if(!replace)fail(L"同名镜头文件已存在，未覆盖。");
        Project old;
        if(!loadProject(clip,old))fail(problem);
    }
    auto bytes=fs::file_size(clip.file);
    FileHeader h{magic,bytes,fingerprint(clip.file,bytes),clip.duration,uint32_t(p.cues.size()),
        uint32_t(p.edits.shots.size()),uint32_t(p.edits.covers.size()),uint32_t(p.edits.easing),p.edits.halo,encodeCursor(p.edits.cursor)};
    auto temp=path;temp+=L"."+to_wstring(clockNow())+L".tmp";
    constexpr auto error=L"没有保存镜头设置。请检查原片文件夹的写入权限和可用空间。";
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
    flush();
    if(!FlushFileBuffers(out))fail(error);
    CloseHandle(out);out=INVALID_HANDLE_VALUE;
    if(!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_WRITE_THROUGH|(exists?MOVEFILE_REPLACE_EXISTING:0)))fail(error);
}
} // namespace qf
