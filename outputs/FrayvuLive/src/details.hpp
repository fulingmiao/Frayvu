#pragma once
#include "common.hpp"
namespace live::detail {
// A saturated, narrow foreground feature can disappear in a luma pyramid.
// Extract compact colour components on the existing thumbnail, then verify
// matches in both directions. Colours are signed opponent coordinates.
struct Mark {
    float x{},y{},theta{},length{},width{},u{},v{},strength{};
};
struct Pair {Mark a,b;float quality,ax{},ay{};bool tracked{};};
struct Dot { int x,y;float u,v,energy; };
inline Dot dot(uint32_t px,int x,int y) {
    float r=float((px>>16)&255),g=float((px>>8)&255),b=float(px&255);
    float u=r-.5f*(g+b),v=.8660254f*(g-b);
    return {x,y,u,v,u*u+v*v};
}
inline float side(float a,float b,float c,float d){return (a*c+b*d)/std::sqrt(std::max(1.f,(a*a+b*b)*(c*c+d*d)));}
struct Finder {
    vector<Dot> chart;
    vector<int> todo;
    vector<Mark> result;
    void extract(const vector<uint32_t>& colors,Size s) {
        const int w=s.w,h=s.h;
        result.clear();
        chart.resize(s.pixels());
        for(int y=0,i=0;y<h;y++)for(int x=0;x<w;x++,i++)
            chart[i]=dot(colors[i],x,y);
        const int limit=std::max(100,int(s.pixels()/115));
        for(int i=0;i<w*h;i++) {
            auto seed=chart[i];
            if(seed.energy<48*48)continue;
            chart[i].energy=0;
            todo.clear();todo.push_back(i);
            float x=0,y=0,xx=0,xy=0,yy=0,u=0,v=0;
            for(size_t n=0;n<todo.size();n++){
                auto p=chart[todo[n]];
                float a=p.x+.5f,b=p.y+.5f;
                x+=a;y+=b;xx+=a*a;xy+=a*b;yy+=b*b;
                u+=p.u;v+=p.v;
                for(int j=std::max(p.y-2,0);j<=std::min(h-1,p.y+2);j++)
                    for(int k=std::max(p.x-2,0);k<=std::min(w-1,p.x+2);k++){
                        auto& q=chart[j*w+k];
                        if(q.energy<33*33)continue;
                        float align=u*q.u+v*q.v;
                        if(align<=0 || align*align<.63f*(u*u+v*v)*q.energy)continue;
                        todo.push_back(j*w+k);q.energy=0;
                    }
            }
            int area=int(todo.size());
            if(area<5 || area>limit)continue;
            float f=1.f/area;
            x*=f;y*=f;u*=f;v*=f;
            xx=xx*f-x*x;xy=xy*f-x*y;yy=yy*f-y*y;
            float half=.5f*(xx+yy);
            float spread=.5f*std::hypot(xx-yy,2*xy);
            float a=std::sqrt(std::max(.08f,half+spread)),b=std::sqrt(std::max(.08f,half-spread));
            if(a<1.7f || a<2.1f*b || a>w*.125f)continue;
            float energy=std::hypot(u,v);
            if(energy<42)continue;
            float theta=.5f*std::atan2(2*xy,xx-yy);
            result.push_back({x,y,theta,a,b,u,v,energy});
        }
        if(result.size()>96){
            std::sort(result.begin(),result.end(),[](auto& a,auto& b){return a.strength*a.length>b.strength*b.length;});
            result.resize(96);
        }
    }
};
struct Tracker {
    struct Best {
        int index=-1;
        float cost=1.6f,other=2;
        void add(int j,float c){
            if(c<cost){other=cost;cost=c;index=j;}
            else other=std::min(other,c);
        }
    };
    std::array<Finder,2> sets;
    vector<Pair> valid,last;
    vector<Mark> previous;
    bool cached{};
    void clear(){cached=false;valid.clear();last.clear();previous.clear();}
    static float loss(const Mark& a,const Mark& b,float w) {
        float delta=std::hypot(a.x-b.x,a.y-b.y);
        if(delta>w*.17f)return 10;
        float hue=side(a.u,a.v,b.u,b.v);
        if(hue<.877f)return 10;
        float cosine=std::abs(std::cos(a.theta-b.theta));
        if(cosine<.70f)return 10;
        float length=std::abs(std::log(a.length/b.length));
        if(length>1.22f)return 10;
        float thick=std::abs(std::log((a.width+.55f)/(b.width+.55f)));
        float color=std::abs(std::log(a.strength/b.strength));
        return 4.2f*(1-hue)+1.4f*(1-cosine)+.33f*length+.15f*thick+.29f*color+delta*4.f/w;
    }
    // A moving line and a neighbouring feature on its axis can belong to
    // the same rigid object. If the line was previously occluded, borrow
    // only the normal acceleration of that feature. Its longitudinal
    // motion may just be a change in the visible part of the line.
    static void anchor(Pair& p,const vector<Pair>& matches,const vector<Mark>& priorMarks,float width){
        auto& a=p.a;auto& b=p.b;
        float nx=-std::sin(a.theta),ny=std::cos(a.theta);
        float dx=b.x-a.x,dy=b.y-a.y;
        float speed=nx*dx+ny*dy;
        if(std::abs(speed)<5.f || a.length<3.1f || a.length<3.f*a.width)return;
        float bx=-std::sin(b.theta),by=std::cos(b.theta);
        Best best;
        for(int i=0;i<int(matches.size());i++){
            const auto& q=matches[i];
            float ex=q.a.x-a.x,ey=q.a.y-a.y;
            float u=q.b.x-b.x,v=q.b.y-b.y;
            float distance=std::hypot(ex,ey);
            float extent=std::max(12.f,4.5f*std::max(a.length,b.length));
            if(distance<3.f || distance>extent || u*ex+v*ey<0)continue;
            float line0=std::abs(ex*nx+ey*ny),line1=std::abs(u*bx+v*by);
            float leash=std::max(3.f,(a.width+b.width+q.a.width+q.b.width)*1.25f);
            if(std::max(line0,line1)>leash)continue;
            float ddx=q.b.x-q.a.x,ddy=q.b.y-q.a.y;
            float ratio=(nx*ddx+ny*ddy)/speed;
            if(ratio<.5f || ratio>1.6f)continue;
            best.add(i,(line0+line1)/(2*leash)+.55f*std::abs(1-ratio)+.2f*(distance/extent));
        }
        if(best.index<0 || best.cost>.82f || best.other<1.2f*best.cost)return;
        auto& q=matches[best.index];
        Best prior;
        for(int j=0;j<int(priorMarks.size());j++)prior.add(j,loss(priorMarks[j],q.a,width));
        if(prior.index<0 || prior.cost>.66f || prior.cost>.80f*prior.other)return;
        auto& old=priorMarks[prior.index];
        float ddx=q.b.x-q.a.x,ddy=q.b.y-q.a.y;
        float older=(q.a.x-old.x)*nx+(q.a.y-old.y)*ny;
        float newer=ddx*nx+ddy*ny;
        if(older/newer<-.16f || older/newer>2.f)return;
        float delta=newer-older;
        p.ax=nx*delta;p.ay=ny*delta;
    }
    void match(const vector<uint32_t>& older,const vector<uint32_t>& newer,Size probe) {
        previous.clear();
        if(cached){previous.swap(sets[0].result);std::swap(sets[0],sets[1]);}
        else sets[0].extract(older,probe);
        sets[1].extract(newer,probe);
        last.swap(valid);
        cached=true;
        auto& a=sets[0].result;auto& b=sets[1].result;
        std::array<Best,96> forward{},reverse{};
        valid.clear();
        for(int i=0;i<int(a.size());++i)for(int j=0;j<int(b.size());++j){
            float c=loss(a[i],b[j],float(probe.w));
            forward[i].add(j,c);reverse[j].add(i,c);
        }
        for(int i=0;i<int(a.size());++i) {
            auto p=forward[i];
            if(p.index<0 || reverse[p.index].index!=i)continue;
            auto& l=a[i];auto r=b[p.index];
            float moved=std::hypot(l.x-r.x,l.y-r.y);
            float second=std::min(p.other,reverse[p.index].other);
            if(moved<std::max(3.f,1.6f*(l.width+r.width)) || p.cost>1.16f || p.cost>.86f*second)continue;
            if(r.theta-l.theta>1.5707963f)r.theta-=3.14159265f;
            if(r.theta-l.theta<-1.5707963f)r.theta+=3.14159265f;
            if(std::max(l.length,r.length)<2.8f ||
               std::min(l.strength,r.strength)<42.f)continue;
            Pair pair{l,r,1.f-p.cost*.34f};
            for(auto& old:last){
                if(old.b.x!=l.x || old.b.y!=l.y)continue;
                float dx=l.x-old.a.x,dy=l.y-old.a.y;
                float d=std::hypot(dx,dy);
                if((r.x-l.x)*dx+(r.y-l.y)*dy<.32f*moved*d || d>moved*2.2f)continue;
                pair.tracked=true;
                pair.ax=(r.x-l.x)-dx;pair.ay=(r.y-l.y)-dy;
                break;
            }
            valid.push_back(pair);
        }
        if(valid.size()>10){
            std::sort(valid.begin(),valid.end(),[](auto& a,auto& b){return a.quality*a.a.length>b.quality*b.a.length;});
            valid.resize(10);
        }
        if(!previous.empty())for(auto& pair:valid)
            if(!pair.tracked)anchor(pair,valid,previous,float(probe.w));
    }
};
} // namespace live::detail
