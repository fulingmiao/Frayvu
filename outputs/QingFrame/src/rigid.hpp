#pragma once
// Small, locally uniform moving surfaces (buttons, cards, pointers) can carry
// high-contrast details that are ambiguous at the midpoint. Find rigid patches
// by their color, silhouette and the correspondence of their internal details.
namespace qf::motion {
class RigidPatches {
    struct Patch { RECT r{}; RGB color{}; int area{},changes{}; bool matched{}; };
    vector<BYTE> seen;
    vector<int> work;
    vector<Patch> oldPatches,newPatches;
    Hints history{};
    int sx{},sy{},cols{},rows{},cell{};
    void extract(const Image& a,const Image& b,vector<Patch>& out,bool busy) {
        seen.assign(cols*rows,0);
        out.clear();
        auto at=[&](int k){return read(a,k%cols*cell+cell/2,k/cols*cell+cell/2);};
        for(int start=0;start<cols*rows;start++) {
            if(seen[start]) continue;
            const auto seed=at(start);
            work.clear();work.push_back(start);seen[start]=1;
            RECT r{sx,sy,0,0};
            int changed=0;
            RGB sum{};
            for(size_t j=0;j<work.size();j++) {
                const int n=work[j],u=n%cols,v=n/cols;
                auto visit=[&](int k) {
                    if (!seen[k] && at(k).distance(seed)<45) {seen[k]=1;work.push_back(k);}
                };
                if(u)visit(n-1);
                if(v)visit(n-cols);
                if(u<cols-1)visit(n+1);
                if(v<rows-1)visit(n+cols);
                int x=u*cell,y=v*cell;
                r.left=std::min(r.left,LONG(x));r.top=std::min(r.top,LONG(y));
                r.right=std::max(r.right,LONG(x+cell));r.bottom=std::max(r.bottom,LONG(y+cell));
                auto value=at(n);
                sum=sum+value;
                if(value.distance(read(b,x+cell/2,y+cell/2))>76)changed++;
            }
            const int area=int(work.size());
            if (busy && (area<42 || area*cell*cell<width(r)*height(r)*.53)) continue;
            if (area<26 || changed<area/9 || width(r)>sx*.55 || height(r)>sy*.60 || std::min(width(r),height(r))<14) continue;
            if (area*cell*cell<width(r)*height(r)*.38) continue;
            out.push_back({r,sum.divided(area),area,changed,false});
            if (out.size()>60) break;
        }
        std::sort(out.begin(),out.end(),[](const Patch& a,const Patch& b){return a.area>b.area;});
    }
    bool estimate(const Image& a,const Image& b,const Patch& x,const Patch& y,Move& motion) const {
        auto r=x.r,s=y.r;
        std::array<int,3> us{s.left-r.left,s.right-r.right,(s.left+s.right-r.left-r.right)/2};
        std::array<int,3> vs{s.top-r.top,s.bottom-r.bottom,(s.top+s.bottom-r.top-r.bottom)/2};
        int dx=0,dy=0,best=INT_MAX;
        struct Point { int x,y; RGB color; };
        std::array<Point,420> samples{};
        int n=0;
        auto sample=[&](int u,int v){
            if(u>=0&&v>=0&&u<sx&&v<sy) samples[n++]={u,v,read(a,u,v)};
        };
        for(int i=0;i<18;i++) {
            int u=r.left+(i*2+1)*width(r)/36,v=r.top+(i*2+1)*height(r)/36;
            sample(u,r.top);sample(u,r.bottom-1);sample(r.left,v);sample(r.right-1,v);
            for(int j=0;j<18;j++) sample(u,r.top+(j*2+1)*height(r)/36);
        }
        auto attempt=[&](int shiftX,int shiftY) {
            if (abs(shiftX)>sx/2 || abs(shiftY)>sy/2) return;
            int cost=0;
            for (int i=0;i<n && cost<best;i++) {
                auto& p=samples[i];int u=p.x+shiftX,v=p.y+shiftY;
                int error=(u<0||v<0||u>=sx||v>=sy)?150:p.color.distance(read(b,u,v));
                cost+=std::min(140,error);
            }
            if (cost<best) {best=cost;dx=shiftX;dy=shiftY;}
        };
        for(int tx:us) for(int ty:vs) attempt(tx,ty);
        for(int radius=cell;radius>0;radius/=2) {
            int u=dx,v=dy;
            for(int i=-1;i<=1;i++) for(int j=-1;j<=1;j++) if (i||j)attempt(u+i*radius,v+j*radius);
        }
        if (best>n*40 || abs(dx)+abs(dy)<4) return false;
        OffsetRect(&s,-dx,-dy);
        RECT extent{};
        UnionRect(&extent,&r,&s);
        InflateRect(&extent,cell+3,cell+3);
        auto m=(x.color+y.color).divided(2);
        motion={float(extent.left),float(extent.top),float(extent.right),float(extent.bottom),float(dx),float(dy),{},
            {m.r/255.f,m.g/255.f,m.b/255.f,1.f}};
        return true;
    }
public:
    void reset() {history={};}
    // A patch may be partially covered in the newer frame. Reuse its recent
    // velocity for a single interval only when both frames still show the color.
    void predict(const Image& a,const Image& b,Hints& hints) {
        for (int k=0;k<history.count && hints.count<int(hints.item.size());k++) {
            const auto& last=history.item[k];
            if(last.color[3]<.5f || last.unused[0]>.5f || (last.right-last.left)*(last.bottom-last.top)<2200)continue;
            RGB tint{int(last.color[2]*255+.5f),int(last.color[1]*255+.5f),int(last.color[0]*255+.5f)};
            int tx=int(last.dx),ty=int(last.dy);
            int left=int(last.left)+tx,top=int(last.top)+ty;
            int right=int(last.right)+tx,bottom=int(last.bottom)+ty;
            bool known=false;
            for(int j=0;j<hints.count;j++) {
                const auto& p=hints.item[j];
                if (p.color[3]<.5f || std::abs(p.left-left)>35 || std::abs(p.top-top)>35) continue;
                if (std::abs(p.color[0]-last.color[0])+std::abs(p.color[1]-last.color[1])+
                    std::abs(p.color[2]-last.color[2])<.17f)known=true;
            }
            if (known) continue;
            auto hit=[&](const Image& im,int x,int y){
                return x>=0 && y>=0 && x<sx && y<sy && read(im,x,y).distance(tint)<47;
            };
            auto evidence=[&](int u,int v) {
                int both=0,mismatch=0;
                for (int y=top;y<bottom;y+=5) for (int x=left;x<right;x+=5) {
                    bool one=hit(a,x,y),two=hit(b,x+u,y+v);
                    if(one&&two) both++;
                    else if (one||two) mismatch++;
                }
                return both*2-mismatch/4;
            };
            int best=evidence(tx,ty);
            for(int radius:{8,4,2,1}) {
                int u=tx,v=ty;
                for(int i=-1;i<=1;i++) for(int j=-1;j<=1;j++) {
                    int dx=u+i*radius,dy=v+j*radius;
                    int score=evidence(dx,dy)-abs(dx-int(last.dx))-abs(dy-int(last.dy));
                    if(score>best) {best=score;tx=dx;ty=dy;}
                }
            }
            if (best<40 || best<=(right-left)*(bottom-top)/115 || best<=evidence(0,0))continue;
            Move m=last;
            m.left=float(left);m.right=float(right);m.top=float(top);m.bottom=float(bottom);
            m.dx=float(tx);m.dy=float(ty);m.unused[0]=1;
            hints.item[hints.count++]=m;
        }
    }
    void add(const Image& a,const Image& b,Hints& hints,bool busy=false) {
        sx=a.w;sy=a.h;
        cell=std::clamp(std::max(sx,sy)/290,4,10);
        cols=sx/cell;rows=sy/cell;
        extract(a,b,oldPatches,busy);extract(b,a,newPatches,busy);
        if (oldPatches.empty() || newPatches.empty() || oldPatches.size()>60 || newPatches.size()>60) {reset();return;}
        for(const auto& x:oldPatches) {
            if(hints.count>=int(hints.item.size()))break;
            Patch* match=nullptr;int best=107;
            for(auto& y:newPatches) {
                int hue=x.color.distance(y.color);
                if (y.matched || hue>38 || std::min(x.area,y.area)<.44*std::max(x.area,y.area)) continue;
                int cost=hue*2+abs(x.area-y.area)*60/std::max(x.area,y.area)+
                         abs(width(x.r)-width(y.r))*28/std::max(width(x.r),width(y.r))+
                         abs(height(x.r)-height(y.r))*28/std::max(height(x.r),height(y.r))+
                         (abs(x.r.left-y.r.left)+abs(x.r.top-y.r.top))/18;
                if(cost<best) {best=cost;match=&y;}
            }
            if (!match || !estimate(a,b,x,*match,hints.item[hints.count])) continue;
            const auto& found=hints.item[hints.count];
            if (busy && abs(found.dx-hints.scrollX)+abs(found.dy-hints.scrollY)<=2.f) continue;
            match->matched=true;
            hints.count++;
        }
        predict(a,b,hints);history=hints;
    }
};
} // namespace qf::motion

