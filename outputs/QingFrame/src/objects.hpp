#pragma once
#include "base.hpp"
#include <cstring>
#include <emmintrin.h>
namespace qf::motion {
// Fast isolated details can travel farther than their own width between samples.
// A midpoint search sees only background there. Match the two changed silhouettes
// on the real frames first, and pass high-confidence translations to the compositor.
struct Move { float left,top,right,bottom,dx,dy,unused[2],color[4]{}; };
struct Hints {
    int count{},scrollX{},scrollY{},layered{};
    std::array<Move,10> item{};
};
static_assert(sizeof(Hints)==496);
struct RGB {
    int b,g,r;
    int distance(const RGB& x) const {return abs(b-x.b)+abs(g-x.g)+abs(r-x.r);}
    RGB operator+(const RGB& v) const {return {b+v.b,g+v.g,r+v.r};}
    RGB divided(int n) const {return {b/n,g/n,r/n};}
};
inline RGB read(const Image& im,int x,int y) {
    auto p=im.bgra.data()+(size_t(y)*im.w+x)*4;
    return {p[0],p[1],p[2]};
}
// The input is BGRA. Ignore alpha in every surface and scrolling test.
inline unsigned colorAt(const BYTE* ptr) {
    unsigned v;
    std::memcpy(&v,ptr,4);
    return v&0xffffffu;
}
inline int channelError(unsigned a,unsigned b) {
    return _mm_cvtsi128_si32(_mm_sad_epu8(_mm_cvtsi32_si128(a),_mm_cvtsi32_si128(b)));
}
struct Region {
    RECT box{};
    RGB prior{},after{};
    int count{},contrast{};
    bool paired{};
};
} // namespace qf::motion
#include "rigid.hpp"
namespace qf::motion {
class Tracker {
    RigidPatches surfaces;
    vector<BYTE> mask;
    vector<int> queue;
    vector<Region> regions;
    const Image *a{}, *b{};
    int w{},h{};
    int step{},nx{},ny{};
    // Find one dominant integer translation for scrolling panes. We compare
    // high-contrast changed locations in both directions. A stationary toolbar
    // and the blank areas between lines do not get to vote for the displacement.
    bool scroll(Hints& result,bool strict=false) const {
        struct Probe { int x,y; ptrdiff_t offset; unsigned oldColor,newColor; };
        std::array<Probe,768> samples{};
        int n=0,maxX=0,minX=w,maxY=0,minY=h;
        const int xStep=std::max(5,w/78), yStep=std::max(4,h/54);
        for (int row=0,y0=2;y0<h-5;y0+=yStep,row++) {
            for(int x0=2+(row*7)%xStep;x0<w-5;x0+=xStep) {
                int x=x0, y=y0+(x0*5%4);
                auto u=read(*a,x,y),v=read(*b,x,y);
                if (u.distance(v)<57) continue;
                int contrast=u.distance(read(*a,x+2,y))+v.distance(read(*b,x+2,y))+
                    u.distance(read(*a,x,y+2))+v.distance(read(*b,x,y+2));
                if (contrast<104) continue;
                maxX=std::max(maxX,x);minX=std::min(minX,x);
                maxY=std::max(maxY,y);minY=std::min(minY,y);
                ptrdiff_t offset=ptrdiff_t(y*w+x)*4;
                samples[n++]={x,y,offset,colorAt(a->bgra.data()+offset),colorAt(b->bgra.data()+offset)};
                if(n==int(samples.size())) break;
            }
            if(n==int(samples.size())) break;
        }
        if (n<18 || (maxY-minY<h/5 && maxX-minX<w/4)) return false;
        int best=2*n*47,bx=0,by=0;
        for(int axis=0;axis<2;axis++) {
            const int span=axis?h:w;
            const int radius=std::min(208,span/3);
            for(int shift=-radius;shift<=radius;shift++) {
                if (!shift) continue;
                const ptrdiff_t delta=ptrdiff_t(shift)*(axis?w:1)*4;
                int error=std::abs(shift)*n/10,well=0;
                int interior=0,matched=0;
                for(int i=0;i<n && error<best;i++) {
                    auto& s=samples[i];
                    int pos=axis?s.y:s.x;
                    int fwd=unsigned(pos+shift)<unsigned(span)?
                        channelError(s.oldColor,colorAt(b->bgra.data()+(s.offset+delta))):65;
                    int back=unsigned(pos-shift)<unsigned(span)?
                        channelError(s.newColor,colorAt(a->bgra.data()+(s.offset-delta))):65;
                    error+=std::min(138,fwd)+std::min(138,back);
                    if (fwd<46 && back<46) well++;
                    if(strict){
                        // Out-of-bounds pixels and a fixed header can hide a
                        // large part of a scroll at low capture frame rates.
                        int lo=axis?minY:minX,hi=axis?maxY:maxX;
                        if(pos+shift>=lo && pos+shift<=hi){++interior;matched+=fwd<32;}
                        if(pos-shift>=lo && pos-shift<=hi){++interior;matched+=back<32;}
                    }
                }
                if(error<best && (strict?(well>n*.38 && interior>=n && matched>interior*.83):well>n*.47)) {best=error;bx=axis?0:shift;by=axis?shift:0;}
            }
        }
        result.scrollX=bx;result.scrollY=by;
        return bx || by;
    }
    bool map() {
        int hits=0;
        mask.assign(size_t(nx+2)*(ny+2),0);
        for(int j=0;j<ny;j++) {
            int y=j*step+step/2;
            auto* line=&mask[(j+1)*(nx+2)+1];
            for(int i=0;i<nx;i++) {
                int x=i*step+step/2;
                if(read(*a,x,y).distance(read(*b,x,y))>102) {line[i]=1;hits++;}
            }
            if (hits>nx*ny/6) return false;
        }
        return hits>=6;
    }
    int edgeContrast(const Region& c) const {
        auto r=c.box;
        int score=0,n=0;
        auto compare=[&](int x,int y) {
            if(x<0 || x>=w || y<0 || y>=h) return;
            auto s=read(*a,x,y),t=read(*b,x,y);
            if (s.distance(t)>66) return;
            score+=c.prior.distance(s)-c.after.distance(t); n++;
        };
        for(int j=0;j<9;j++) {
            int x=r.left+width(r)*j/9, y=r.top+height(r)*j/9;
            compare(x,r.top-4);compare(x,r.bottom+3);compare(r.left-4,y);compare(r.right+3,y);
        }
        return n?score/n:0;
    }
    bool segment() {
        regions.clear();
        const int pitch=nx+2;
        const int neighbors[]={-1,1,-pitch,pitch,-pitch-1,-pitch+1,pitch-1,pitch+1};
        for(int seed=pitch+1;seed<int(mask.size())-pitch-1;seed++) {
            if (!mask[seed]) continue;
            mask[seed]=0;
            queue.clear(); queue.push_back(seed);
            Region r{};
            r.box={w,h,0,0};
            for(size_t k=0;k<queue.size();k++) {
                int p=queue[k];
                for (int offset:neighbors) if (mask[p+offset]) {
                    mask[p+offset]=0;queue.push_back(p+offset);
                }
                int x=(p%pitch-1)*step, y=(p/pitch-1)*step;
                r.box.left=std::min(r.box.left,LONG(x)); r.box.right=std::max(r.box.right,LONG(x+step));
                r.box.top=std::min(r.box.top,LONG(y)); r.box.bottom=std::max(r.box.bottom,LONG(y+step));
                r.prior=r.prior+read(*a,x+step/2,y+step/2);
                r.after=r.after+read(*b,x+step/2,y+step/2);
            }
            r.count=int(queue.size());
            if(r.count<4 || r.count>12000 || width(r.box)>w/2 || height(r.box)>h/2) continue;
            r.prior=r.prior.divided(r.count);r.after=r.after.divided(r.count);
            r.contrast=edgeContrast(r);
            if (abs(r.contrast)>40) regions.push_back(r);
            if(regions.size()>42) return false;
        }
        return regions.size()>1;
    }
    int matchCost(RECT box,int dx,int dy,int budget) const {
        int cost=0;
        auto sample=[&](int x,int y) {
            if (x>=0 && y>=0 && x<w && y<h && x+dx>=0 && x+dx<w && y+dy>=0 && y+dy<h)
                cost+=std::min(245,read(*a,x,y).distance(read(*b,x+dx,y+dy)));
            else cost+=45;
        };
        for(int i=0;i<12;i++) {
            int x=box.left+(2*i+1)*width(box)/24;
            int y=box.top+(2*i+1)*height(box)/24;
            for(int j=-3;j<=3;j++) {
                sample(box.left+j,y);sample(box.right+j,y);
                sample(x,box.top+j);sample(x,box.bottom+j);
            }
            if(cost>budget) return cost;
            for(int j=0;j<12;j++) sample(x,box.top+(2*j+1)*height(box)/24);
        }
        return cost;
    }
    bool align(const Region& c,const Region& next,Move& out) const {
        RECT r=c.box,s=next.box;
        const int tx=s.left-r.left,ty=s.top-r.top;
        if (abs(tx)+abs(ty)<10 || (c.count<35 && abs(tx)+abs(ty)>180)) return false;
        int dx=0,dy=0;
        int cost=480*23;
        auto search=[&](int u,int v) {
            for(int y=v-step;y<=v+step;y++) for(int x=u-step;x<=u+step;x++) {
                if(abs(x)+abs(y)<4)continue;
                int score=matchCost(r,x,y,cost);
                if(score<cost) {cost=score;dx=x;dy=y;}
            }
        };
        search(tx,ty);
        // Partial overlap yields two narrow change bands. Test their thickness as
        // another motion magnitude, and score on both sides of the boundary.
        if (abs(ty)<=step && abs(tx)>width(r)+step) search(tx>0?width(r):-width(r),0);
        if (abs(tx)<=step && abs(ty)>height(r)+step) search(0,ty>0?height(r):-height(r));
        if (!dx && !dy) return false;
        OffsetRect(&s,-dx,-dy);
        RECT box{};
        UnionRect(&box,&r,&s);
        if(width(box)>std::max(4*width(r),144) || height(box)>std::max(4*height(r),144)) return false;
        if (matchCost(box,dx,dy,480*21)>=480*21) return false;
        InflateRect(&box,step+1,step+1);
        out={float(box.left),float(box.top),float(box.right),float(box.bottom),float(dx),float(dy),{}};
        return true;
    }
public:
    void reset() {surfaces.reset();}
    // Account for small scrolling panes surrounded by a stationary desktop.
    // Motion must agree in both directions on most high-contrast samples.
    POINT scrollOffset(const Image& from,const Image& to) {
        a=&from;b=&to;w=from.w;h=from.h;
        Hints m{};
        scroll(m,true);
        return {m.scrollX,m.scrollY};
    }
    Hints find(const Image& from,const Image& to,bool layered=false) {
        Hints hints{};
        a=&from;b=&to;
        w=from.w;h=from.h;
        step=w*h>3000000?5:3;nx=w/step;ny=h/step;
        bool scrolling=scroll(hints);
        if(layered && !scrolling) {
            // Repeated colours on a moving 3D background are poor evidence
            // for a separate UI object. Retain real scrolling offsets.
            surfaces.reset();
            return hints;
        }
        if (scrolling || !map()) {
            // A moving backdrop can still contain coherent, independently moving
            // objects. Keep those transforms separate from the background prior.
            surfaces.add(from,to,hints,true);
            return hints;
        }
        if(!segment()) {surfaces.add(from,to,hints);return hints;}
        std::sort(regions.begin(),regions.end(),[](auto& x,auto& y){return x.count>y.count;});
        for(auto& c:regions) {
            if(c.contrast<=0) continue;
            Region* candidate=nullptr;
            int best=140;
            for(auto& p:regions) {
                if(p.contrast>=0 || p.paired || abs(p.count-c.count)>std::max(4,c.count/3)) continue;
                if (abs(width(c.box)-width(p.box))>2*step || abs(height(c.box)-height(p.box))>2*step) continue;
                int penalty=c.prior.distance(p.after)+c.after.distance(p.prior)+abs(p.count-c.count)*75/c.count;
                if (penalty<best) {best=penalty;candidate=&p;}
            }
            if(candidate && align(c,*candidate,hints.item[hints.count])) {
                candidate->paired=true;
                if(++hints.count==int(hints.item.size())) break;
            }
        }
        surfaces.add(from,to,hints);
        return hints;
    }
};
} // namespace qf::motion
