#pragma once
#include "base.hpp"
#include <fstream>
namespace qf {
// The MP4 source reader can return the encoder's leading AAC access unit with
// timestamp zero, even if an edit list excludes it during playback. Consult only
// a single leading, whole-packet edit on the first sound track. Unknown, damaged
// and complex edits are left entirely to the Windows media pipeline.
class AudioLead {
    using U=uint64_t;
    struct Range { U start{},end{}; explicit operator bool() const {return end>start;} };
    std::ifstream input;
    int budget=1024;
    U number(U pos,int n) {
        BYTE b[8]{};
        input.seekg(std::streamoff(pos));
        input.read(reinterpret_cast<char*>(b),n);
        if(!input) return 0;
        U out=0;
        for(int i=0;i<n;i++)out=(out<<8)|b[i];
        return out;
    }
    Range find(Range r,DWORD tag) {
        while (r.end>=r.start && r.end-r.start>=8 && budget-->0 && input) {
            U pos=r.start, bytes=number(pos,4), header=8, type=number(pos+4,4);
            if (bytes==1) {
                if(r.end-pos<16)return {};
                bytes=number(pos+8,8);header=16;
            } else if (!bytes) bytes=r.end-pos;
            if (bytes<header || bytes>r.end-pos) return {};
            if (type==tag) return {pos+header,pos+bytes};
            r.start=pos+bytes;
        }
        return {};
    }
    static constexpr DWORD tag(const char* s) {
        return (DWORD(s[0])<<24)|(DWORD(s[1])<<16)|(DWORD(s[2])<<8)|DWORD(s[3]);
    }
public:
    Tick read(const fs::path& p,UINT hz) {
        input.open(p,std::ios::binary|std::ios::ate);
        if (!input || !hz) return 0;
        auto length=input.tellg();
        if (length<std::streampos(8)) return 0;
        Range movie=find({0,U(length)},tag("moov"));
        while (auto track=find(movie,tag("trak"))) {
            movie.start=track.end;
            auto media=find(track,tag("mdia"));
            auto handler=find(media,tag("hdlr"));
            if (handler.end-handler.start<12 || number(handler.start+8,4)!=tag("soun")) continue;
            auto clock=find(media,tag("mdhd"));
            auto edit=find(find(track,tag("edts")),tag("elst"));
            if (clock.end-clock.start<24 || edit.end-edit.start<20) return 0;
            const bool longTime=number(clock.start,1)==1, longEdit=number(edit.start,1)==1;
            if ((longEdit && edit.end-edit.start<28) || number(edit.start+4,4)!=1) return 0;
            const auto units=number(clock.start+(longTime?20:12),4);
            const auto offset=number(edit.start+(longEdit?16:12),longEdit?8:4);
            if(!units || !offset || offset>units/4 || !input) return 0;
            const auto samples=offset*hz/units;
            if (samples<1024 || samples>4096 || samples%1024) return 0;
            return Tick((samples*sec+hz/2)/hz);
        }
        return 0;
    }
};
} // namespace qf

