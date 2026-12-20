// Retained strokes plus a small, transient tile cache. No full-frame copy per
// mouse move. The screen and the board have separate undo/redo histories.
#pragma once
#include "sketch.hpp"

namespace qf::paint {
struct Point {float x{},y{};};
struct Stroke {
    Nib nib{};
    uint32_t color{};
    float width{}; // as a fraction of the shorter side
    vector<Point> path; // coordinates in the recording, [0..1] per axis
    bool straight{};
    bool shape() const {
        return straight || nib==Nib::Box || nib==Nib::Arrow || nib==Nib::Oval;
    }
};
struct Sheet {
    vector<Stroke> strokes;
    size_t head{};
    size_t points{};
    // Only needed for very long sessions. Bound the retained point history
    // without dropping earlier marks from the video.
    Dims frozen{};
    vector<uint32_t> base;
    bool hasInk() const {return head?strokes[head-1].nib!=Nib::Clear:!base.empty();}
};
// Transparent pixels in a layered Win32 window pass mouse input through.
// A single alpha unit makes empty canvas clickable. Strip it on GPU upload.
inline constexpr uint32_t hitPixel=0x01000000u;
class Raster {
    static constexpr int side=64;
    struct Tile {
        uint32_t before[side*side];
        BYTE mask[side*side]{};
    };
    vector<std::unique_ptr<Tile>> cache;
    vector<int> active;
    uint32_t* pixels{};
    int cols{},w{},h{};
    uint32_t blank{};
    const uint32_t* paper{}; // borrowed from the current board surface

    RECT changed{};
    Point denorm(Point p) const {return {p.x*w,p.y*h};}
    void invalidate(RECT r) {
        RECT bound{0,0,w,h},clip{};
        if(IntersectRect(&clip,&r,&bound)) UnionRect(&changed,&changed,&clip);
    }
    void copyTile(Tile& t,int index,bool restore) {
        const int left=(index%cols)*side, top=(index/cols)*side;
        const int right=std::min(w,left+side),bottom=std::min(h,top+side);
        for(int y=top;y<bottom;++y) {
            auto* dst=pixels+y*w+left;
            auto* src=t.before+(y-top)*side;
            if(restore)std::copy_n(src,right-left,dst);
            else std::copy_n(dst,right-left,src);
        }
        if(restore)invalidate({left,top,right,bottom});
    }
    // Build the union of the capsules of one gesture. Crossing the same spot
    // with a highlighter does not compound its opacity until the next gesture.
    void pixel(int x,int y,uint32_t rgb,int alpha) {
        if(!alpha)return;
        const int index=x/side+(y/side)*cols;
        auto& tile=cache[index];
        if(!tile) {
            tile=std::make_unique<Tile>();
            active.push_back(index);
            copyTile(*tile,index,false);
        }
        int i=(y%side)*side+x%side;
        if(tile->mask[i]>=alpha)return;
        tile->mask[i]=BYTE(alpha);
        auto& dest=pixels[y*w+x];
        if(alpha==255){dest=rgb;return;}
        const auto bg=tile->before[i];
        auto mix=[&](unsigned shift) {
            return ((((rgb>>shift)&255)*alpha+((bg>>shift)&255)*(255-alpha)+127)/255)<<shift;
        };
        dest=mix(0)|mix(8)|mix(16)|mix(24);
    }
    void line(Point a,Point b,float radius,const Stroke& stroke) {
        const float dx=b.x-a.x,dy=b.y-a.y,l2=dx*dx+dy*dy;
        const float inverse=l2>.0001f?1.f/l2:0;
        const float edge=radius+.5f;
        const int x0=std::max(0,int(std::floor(std::min(a.x,b.x)-edge)));
        const int x1=std::min(w,int(std::ceil(std::max(a.x,b.x)+edge)));
        const int y0=std::max(0,int(std::floor(std::min(a.y,b.y)-edge)));
        const int y1=std::min(h,int(std::ceil(std::max(a.y,b.y)+edge)));
        const bool steep=std::abs(dy)>edge;
        const float slope=steep?dx/dy:0;
        const float span=edge*(1+std::abs(slope));
        const int alpha=stroke.nib==Nib::Marker?104:255;
        const uint32_t color=stroke.nib==Nib::Eraser?blank:stroke.color|0xff000000u;
        invalidate({x0,y0,x1,y1});
        for(int y=y0;y<y1;++y) {
            const float py=y+.5f-a.y,mid=a.x+py*slope;
            const int start=steep?std::max(x0,int(std::floor(mid-span))):x0;
            const int end=steep?std::min(x1,int(std::ceil(mid+span))):x1;
            for(int x=start;x<end;++x) {
                float px=x+.5f-a.x,t=std::clamp((dx*px+dy*py)*inverse,0.f,1.f);
                float rx=px-t*dx,ry=py-t*dy,d2=rx*rx+ry*ry;
                if(d2<edge*edge) {
                    auto rgb=stroke.nib==Nib::Eraser && paper?paper[y*w+x]:color;
                    pixel(x,y,rgb,int(.5f+alpha*std::min(1.f,edge-std::sqrt(d2))));
                }
            }
        }
    }
    float radiusOf(const Stroke& s) const {return std::max(.75f,.5f*s.width*std::min(w,h));}
    void draw(const Stroke& s) {
        if(s.nib==Nib::Clear){eraseAll();return;}
        if(s.path.empty())return;
        const auto a=denorm(s.path.front()),b=denorm(s.path.back());
        float r=radiusOf(s);
        auto segment=[&](Point p,Point q){line(p,q,r,s);};
        if(s.nib==Nib::Box) {
            Point c{b.x,a.y},d{a.x,b.y};
            segment(a,c);segment(c,b);segment(b,d);segment(d,a);return;
        }
        if(s.nib==Nib::Oval) {
            float rx=(b.x-a.x)*.5f,ry=(b.y-a.y)*.5f;
            Point p{b.x,a.y+ry};
            const int n=std::max(20,int(6*std::sqrt(std::max(std::abs(rx),std::abs(ry)))));
            for(int i=1;i<=n;++i) {
                const float t=float(i)*(2*std::numbers::pi_v<float>/n);
                Point q{a.x+rx+rx*std::cos(t),a.y+ry+ry*std::sin(t)};
                segment(p,q);p=q;
            }
            return;
        }
        if(s.nib==Nib::Arrow) {
            segment(a,b);
            float dx=b.x-a.x,dy=b.y-a.y,d=std::sqrt(dx*dx+dy*dy);
            if(d>2) {
                float f=std::min(.46f,(9+4.8f*r)/d);
                for(float k:{-.54f,.54f})segment(b,{b.x-f*(dx+k*dy),b.y-f*(dy-k*dx)});
            }
            return;
        }
        if(s.straight || s.path.size()==1)segment(a,b);
        else for(size_t i=1;i<s.path.size();++i)segment(denorm(s.path[i-1]),denorm(s.path[i]));
    }
    void eraseAll() {
        if(paper)std::copy_n(paper,size_t(w)*h,pixels);
        else std::fill_n(pixels,size_t(w)*h,blank);
        invalidate({0,0,w,h});
    }
    void replay(const Sheet& page,size_t through) {
        release(false);
        size_t start=through;
        while(start && page.strokes[start-1].nib!=Nib::Clear)--start;
        if(start || page.base.empty())eraseAll();
        else {
            const auto [bw,bh]=page.frozen;
            for(int y=0;y<h;++y)for(int x=0;x<w;++x)
                pixels[y*w+x]=page.base[(y*bh/h)*bw+(x*bw/w)];
            invalidate({0,0,w,h});
        }
        for(size_t i=start;i<through;++i) {draw(page.strokes[i]);release(false);}
    }
public:
    void attach(uint32_t* ptr,Dims size,bool white,const uint32_t* page=nullptr) {
        paper=white?page:nullptr;
        pixels=ptr;w=size.w;h=size.h;
        blank=white?0xffffffffu:hitPixel;
        cols=(w+side-1)/side;
        cache.clear();cache.resize(cols*((h+side-1)/side));active.clear();changed={};
    }
    RECT takeChanges() {return std::exchange(changed,RECT{});}
    void release(bool restore) {
        for(int i:active) {
            if(restore)copyTile(*cache[i],i,true);
            cache[i].reset();
        }
        active.clear();
    }
    void repaint(const Sheet& sheet) {replay(sheet,sheet.head);}
    void add(Stroke& s,int x,int y,bool shift) {
        Point end{std::clamp(x+.5f,0.f,float(w)),std::clamp(y+.5f,0.f,float(h))};
        auto normalized=[&]{return Point{end.x/w,end.y/h};};
        if(s.path.empty()){
            s.path.push_back(normalized());
            line(end,end,radiusOf(s),s);return;
        }
        if(s.shape()) {
            release(true);
            if(shift) {
                Point a=denorm(s.path.front());
                float dx=end.x-a.x,dy=end.y-a.y;
                if(s.nib==Nib::Box || s.nib==Nib::Oval) {
                    float edge=std::min({std::max(std::abs(dx),std::abs(dy)),dx<0?a.x:w-a.x,dy<0?a.y:h-a.y});
                    end={a.x+std::copysign(edge,dx),a.y+std::copysign(edge,dy)};
                } else {
                    float ax=std::abs(dx),ay=std::abs(dy);
                    if(ay<=ax*.4142f)end.y=a.y;
                    else if(ax<=ay*.4142f)end.x=a.x;
                    else {float v=std::min(ax,ay);end={a.x+std::copysign(v,dx),a.y+std::copysign(v,dy)};}
                }
            }
            s.path.resize(2);s.path.back()=normalized();draw(s);
        } else {
            Point from=denorm(s.path.back());
            if(std::abs(end.x-from.x)+std::abs(end.y-from.y)<.45f)return;
            line(from,end,radiusOf(s),s);
            s.path.push_back(normalized());
        }
    }
    void commit(Sheet& sheet,Stroke s) {
        release(false);
        if(s.nib==Nib::Clear)eraseAll();
        while(sheet.strokes.size()>sheet.head) {
            sheet.points-=sheet.strokes.back().path.size();
            sheet.strokes.pop_back();
        }
        sheet.points+=s.path.size();
        sheet.strokes.push_back(std::move(s));++sheet.head;
        if(sheet.head<=768 && sheet.points<=180000)return;
        size_t cut=0;
        while(sheet.head-cut>384 || sheet.points>90000)sheet.points-=sheet.strokes[cut++].path.size();
        replay(sheet,cut);
        sheet.frozen={w,h};
        sheet.base.assign(pixels,pixels+size_t(w)*h);
        sheet.strokes.erase(sheet.strokes.begin(),sheet.strokes.begin()+cut);
        sheet.head-=cut;
        repaint(sheet);
    }
};
} // namespace qf::paint
