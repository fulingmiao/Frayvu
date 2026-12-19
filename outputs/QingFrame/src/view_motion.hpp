#pragma once
#include "base.hpp"
#include <emmintrin.h>

// Coherent motion for perspective cameras. Coordinates are centered on the
// principal point, with both axes measured in frame widths. This lets a single
// 3D rotation explain very different velocities at the edges and the center.
namespace qf::motion::camera {
struct P { float x{},y{}; };
inline float sq(float v) {return v*v;}
inline float norm2(P a) {return sq(a.x)+sq(a.y);}
struct V {
    float x{},y{},z{};
    V operator+(V v) const {return {x+v.x,y+v.y,z+v.z};}
    V operator-(V v) const {return {x-v.x,y-v.y,z-v.z};}
    V operator*(float n) const {return {x*n,y*n,z*n};}
    float dot(V v) const {return x*v.x+y*v.y+z*v.z;}
    V cross(V v) const {return {y*v.z-z*v.y,z*v.x-x*v.z,x*v.y-y*v.x};}
    V unit() const {return (*this)*(1/std::sqrt(std::max(1.e-18f,dot(*this))));}
    float length() const {return std::sqrt(dot(*this));}
};
struct Matrix {
    V x{1,0,0},y{0,1,0},z{0,0,1};
    V operator*(V p) const {return {x.dot(p),y.dot(p),z.dot(p)};}
    Matrix transpose()const{return {{x.x,y.x,z.x},{x.y,y.y,z.y},{x.z,y.z,z.z}};}
    Matrix operator*(const Matrix& m) const {
        auto columns=m.transpose();
        return Matrix{*this*columns.x,*this*columns.y,*this*columns.z}.transpose();
    }
    // Rotation vector in radians. The short arc follows the game camera
    // through intermediate poses instead of averaging its projected pixels.
    V log()const{
        V v{z.y-y.z,x.z-z.x,y.x-x.y};
        float n=v.length();
        return v*(n<.00001f?.5f:std::atan2(n,x.x+y.y+z.z-1.f)/n);
    }
    static Matrix turn(V v) {
        float a=v.length();
        float scale=a<.00001f?1.f:std::sin(a)/a;
        float d=a<.001f?.5f:(1-std::cos(a))/(a*a);
        return {{1-d*(sq(v.y)+sq(v.z)),v.x*v.y*d-v.z*scale,v.x*v.z*d+v.y*scale},
                {v.y*v.x*d+v.z*scale,1-d*(sq(v.x)+sq(v.z)),v.y*v.z*d-v.x*scale},
                {v.z*v.x*d-v.y*scale,v.z*v.y*d+v.x*scale,1-d*(sq(v.x)+sq(v.y))}};
    }
};
struct Model {
    Matrix r{};
    float focal{.5f},zoom{1.f};
    bool variable{};
    P project(P p) const {
        V q=r*V{p.x,p.y,focal};
        float scale=focal*zoom/std::max(.001f,q.z);
        return {scale*q.x,scale*q.y};
    }
};
struct Match {P a,b;float rank;};
struct Feature {
    P point;
    int strength{};
    alignas(16) BYTE pattern[48]{};
    __m128i halves(const Feature& other) const {
        auto* a=reinterpret_cast<const __m128i*>(pattern);
        auto* b=reinterpret_cast<const __m128i*>(other.pattern);
        auto sum=_mm_sad_epu8(a[0],b[0]);
        sum=_mm_add_epi16(sum,_mm_sad_epu8(a[1],b[1]));
        return _mm_add_epi16(sum,_mm_sad_epu8(a[2],b[2]));
    }
    __m128i four(const Feature* group) const {
        auto x=halves(group[0]),y=halves(group[1]);
        auto u=halves(group[2]),v=halves(group[3]);
        auto front=_mm_unpacklo_epi16(x,y);
        auto back=_mm_unpackhi_epi16(x,y);
        return _mm_add_epi16(_mm_unpacklo_epi32(front,_mm_unpacklo_epi16(u,v)),
                             _mm_unpacklo_epi32(back,_mm_unpackhi_epi16(u,v)));
    }
    int distance(const Feature& other) const {
        auto sum=halves(other);
        return _mm_cvtsi128_si32(sum)+_mm_cvtsi128_si32(_mm_srli_si128(sum,8));
    }
};
struct Grid {
    int w{},h{},step{};
    float scale{},aspect{};
    vector<BYTE> y;
    vector<Feature> points;
    void make(const Image& im) {
        step=std::max(1,(std::max(im.w,im.h)+265)/530);
        w=im.w/step;h=im.h/step;scale=float(im.w)/step;aspect=float(im.h)/im.w;
        y.resize(w*h);points.clear();
        int lo=step/4,hi=step-1-lo;
        auto value=[](const BYTE* p){return int(p[0])+int(p[1])*2+p[2];};
        for (int j=0;j<h;j++) {
            const BYTE* top=im.bgra.data()+size_t(j*step+lo)*im.w*4;
            const BYTE* low=top+(hi-lo)*im.w*4;
            for(int i=0;i<w;i++) {
                int a=(i*step+lo)*4,b=(i*step+hi)*4;
                y[j*w+i]=BYTE((value(top+a)+value(top+b)+value(low+a)+value(low+b)+8)>>4);
            }
        }
    }
    float intensity(float x,float v) const {
        int i=int(x),j=int(v);
        auto p=y.data()+w*j+i;
        float t=x-i;
        float a=p[0]+t*(int(p[1])-p[0]),b=p[w]+t*(int(p[w+1])-p[w]);
        return a+(v-j)*(b-a);
    }
    void extract() {
        points.clear();
        // A grid quota keeps repeated fine textures from taking all the votes.
        int size=std::max(9,int(std::sqrt(double(w)*h/1020)));
        for(int top=9;top<h-9;top+=size) for(int left=9;left<w-9;left+=size) {
            int best=980,x=0,z=0;
            int maxX=std::min(w-9,left+size),maxY=std::min(h-9,top+size);
            for(int j=top;j<maxY;j++) for(int i=left;i<maxX;i++) {
                auto p=y.data()+j*w+i;
                int u=int(p[1])-p[-1],v=int(p[w])-p[-w];
                if(abs(u)+abs(v)<19)continue;
                int xx=u*u,xy=u*v,yy=v*v;
                for (int offset:{1,-1,w,-w}) {
                    auto a=p+offset;
                    int dx=int(a[1])-a[-1],dy=int(a[w])-a[-w];
                    xx+=dx*dx;yy+=dy*dy;xy+=dx*dy;
                }
                int64_t det=int64_t(xx)*yy-int64_t(xy)*xy;
                int trace=xx+yy+1;
                if(det>=int64_t(best+1)*trace){best=int(det/trace);x=i;z=j;}
            }
            if (!x)continue;
            Feature key;
            key.point={(x+.5f)/scale-.5f,(z+.5f)/scale-.5f*aspect};
            key.strength=best;
            for(int j=0;j<4;j++) for(int i=0;i<4;i++) {
                int dx=i*2-3,dy=j*2-3,idx=j*4+i;
                auto p=y.data()+(z+dy)*w+x+dx;
                key.pattern[idx]=*p;
                p=y.data()+(z+2*dy)*w+x+2*dx;
                key.pattern[16+idx]=BYTE((int(p[w])+p[-w]+p[1]+p[-1]+2)>>2);
                key.pattern[32+idx]=BYTE(intensity(float(x)+dx*.5f,float(z)+dy*.5f));
            }
            points.push_back(key);
        }
        if (points.size()>790) {
            std::nth_element(points.begin(),points.begin()+790,points.end(),[](const auto& a,const auto& b){return a.strength>b.strength;});
            points.resize(790);
        }
    }
};
inline vector<Match> pairs(const Grid& first,const Grid& second) {
    const auto& a=first.points; const auto& b=second.points;
    struct Result {
        int best=1720,other=1800,index=-1;
        void accept(int cost,int id) {
            if(cost<best){other=best;best=cost;index=id;}
            else other=std::min(cost,other);
        }
    };
    vector<Result> forward(a.size()),backward(b.size());
    // 48 bytes give a maximum cost of 12240. Eight comparisons and
    // both reverse minima therefore fit in 16-bit SSE2 lanes.
    struct alignas(16) Batch {
        __m128i best=_mm_set1_epi16(1720),other=_mm_set1_epi16(1800),index=_mm_set1_epi16(-1);
    };
    vector<Batch> groups(b.size()/8);
    int tail=int(groups.size())*8;
    for(int i=0;i<int(a.size());++i) {
        auto& row=forward[i];
        auto index=_mm_set1_epi16(short(i));
        for(int j=0;j<tail;j+=8) {
            auto* ptr=b.data()+j;
            auto scores=_mm_unpacklo_epi64(a[i].four(ptr),a[i].four(ptr+4));
            auto& group=groups[j/8];
            auto better=_mm_cmpgt_epi16(group.best,scores);
            group.index=_mm_or_si128(_mm_and_si128(better,index),_mm_andnot_si128(better,group.index));
            group.other=_mm_min_epi16(group.other,_mm_max_epi16(scores,group.best));
            group.best=_mm_min_epi16(group.best,scores);
            auto low=_mm_cmpgt_epi16(_mm_set1_epi16(short(row.other)),scores);
            if(_mm_movemask_epi8(low)){
                alignas(16) short cost[8];
                _mm_store_si128(reinterpret_cast<__m128i*>(cost),scores);
                for(int k=0;k<8;++k)row.accept(cost[k],j+k);
            }
        }
        for(int j=tail;j<int(b.size());++j) {
            int score=a[i].distance(b[j]);
            row.accept(score,j);backward[j].accept(score,i);
        }
    }
    for(int j=0;j<tail;j+=8) {
        auto& g=groups[j/8];
        alignas(16) short reverse[8],secondBest[8];
        _mm_store_si128(reinterpret_cast<__m128i*>(reverse),g.index);
        _mm_store_si128(reinterpret_cast<__m128i*>(secondBest),g.other);
        for(int k=0;k<8;++k) {
            backward[j+k].index=reverse[k];
            backward[j+k].other=secondBest[k];
        }
    }
    vector<Match> matches;
    for(int i=0;i<int(a.size());i++) {
        auto c=forward[i];
        if (c.index<0 || c.best*100>c.other*96) continue;
        if(backward[c.index].index!=i || c.best>1300)continue;
        P p=a[i].point,q=b[c.index].point;
        float delta=sq(p.x-q.x)+sq(p.y-q.y);
        if (delta<.000024f || delta>.56f)continue;
        float d=float(c.best)/(c.other+backward[c.index].other+2);
        matches.push_back({p,q,d+c.best*.000059f});
    }
    std::sort(matches.begin(),matches.end(),[](const auto& x,const auto& y){return x.rank<y.rank;});
    if(matches.size()>235)matches.resize(235);
    return matches;
}
inline Matrix basis(P x,P y,float f) {
    V a=V{x.x,x.y,f}.unit(),b=V{y.x,y.y,f}.unit();
    V z=(a+b).unit(),u=(b-a).unit();
    return {u,z.cross(u),z};
}
inline float residual(const Model& m,const Match& p) {
    auto q=m.project(p.a);
    return sq(q.x-p.b.x)+sq(q.y-p.b.y);
}
struct System {
    double eq[5][6]{};
    void add(const float g[5],float residual,float weight) {
        // One row has five Jacobian terms and the residual. Keep the
        // normal equations in double precision and accumulate in pairs.
        const auto gradient=_mm_loadu_ps(g);
        const auto g01=_mm_cvtps_pd(gradient);
        const auto g23=_mm_cvtps_pd(_mm_movehl_ps(gradient,gradient));
        const auto g4r=_mm_set_pd(residual,g[4]);
        for(int i=0;i<5;i++) {
            const auto value=_mm_set1_pd(double(g[i]*weight));
            auto* row=eq[i];
            _mm_storeu_pd(row,_mm_add_pd(_mm_loadu_pd(row),_mm_mul_pd(value,g01)));
            _mm_storeu_pd(row+2,_mm_add_pd(_mm_loadu_pd(row+2),_mm_mul_pd(value,g23)));
            _mm_storeu_pd(row+4,_mm_add_pd(_mm_loadu_pd(row+4),_mm_mul_pd(value,g4r)));
        }
    }
    bool solve(Model& m,float maxShift) {
        for(int i=0;i<5;i++)eq[i][i]+=eq[i][i]*.00015+.00000001;
        for(int i=0;i<5;i++) {
            int k=i;
            for(int j=i+1;j<5;j++)if(std::abs(eq[j][i])>std::abs(eq[k][i])) k=j;
            if (std::abs(eq[k][i])<1.e-12) return false;
            std::swap(eq[i],eq[k]);
            double s=1./eq[i][i];
            for(int j=i;j<=5;j++)eq[i][j]*=s;
            for(int j=0;j<5;j++) if(i!=j) {
                double f=eq[j][i];
                for(int p=i;p<=5;p++)eq[j][p]-=f*eq[i][p];
            }
        }
        for(auto& row:eq)if(!std::isfinite(row[5]))return false;
        V angle{-float(eq[1][5]),float(eq[0][5]),float(eq[2][5])};
        if(angle.length()>maxShift)angle=angle*(maxShift/angle.length());
        m.r=Matrix::turn(angle)*m.r;
        m.focal=std::clamp(m.focal*std::exp(std::clamp(float(eq[3][5]),-.15f,.15f)),.22f,3.f);
        if(m.variable)m.zoom=std::clamp(m.zoom*std::exp(std::clamp(float(eq[4][5]),-.075f,.075f)),.64f,1.58f);
        return true;
    }
};
inline void jacobian(const Model& m,P p,P& q,float gx[5],float gy[5]) {
    const float f=m.focal, endF=f*m.zoom;
    V a=m.r*V{p.x,p.y,f};
    float k=endF/std::max(.0001f,a.z);
    q={k*a.x,k*a.y};
    gx[0]=endF+q.x*q.x/endF;gx[1]=q.x*q.y/endF;gx[2]=-q.y;
    gy[0]=gx[1];gy[1]=endF+q.y*q.y/endF;gy[2]=q.x;
    gx[3]=q.x+k*(f*m.r.x.z-(q.x/m.zoom)*m.r.z.z);
    gy[3]=q.y+k*(f*m.r.y.z-(q.y/m.zoom)*m.r.z.z);
    gx[4]=m.variable?q.x:0.f;gy[4]=m.variable?q.y:0.f;
}

struct Estimate {
    Model model{};
    float score{},improvement{},coverage{};
    int votes{},found{};
    bool valid{},layered{};
};
inline float agreement(const Model& m,const vector<Match>& data,float width,int* hits=nullptr) {
    float s=0,limit=width*width;
    int support=0;
    for (auto& p:data) {
        float err=residual(m,p);
        if(err>=limit)continue;
        s+=(1-err/limit)*(1-.6f*p.rank);
        support++;
    }
    if(hits)*hits=support;
    return s;
}
inline void pointFit(Model& m,const vector<Match>& data,float radius) {
    System sys;
    for(auto& p:data) {
        float d=residual(m,p)/(radius*radius);
        if(d>1)continue;
        P q;float gx[5],gy[5];
        jacobian(m,p.a,q,gx,gy);
        float weight=(1-d)*(1-d)*(1-.72f*p.rank);
        sys.add(gx,p.b.x-q.x,weight);
        sys.add(gy,p.b.y-q.y,weight);
    }
    sys.solve(m,.06f);
}
// Refine the rotation on textured pixels. A bounded influence function reduces
// the weight of moving characters, newly uncovered pixels and stationary UI.
inline void imageFit(Model& m,const Grid& a,const Grid& b,int pitch,float sigma) {
    System sys;
    const float h=a.aspect*.5f;
    int n=0;
    for(int j=3;j<a.h-4;j+=pitch)for(int i=3+(j%pitch);i<a.w-4;i+=pitch) {
        auto s=&a.y[j*a.w+i];
        int dx=int(s[1])-s[-1],dy=int(s[a.w])-s[-a.w];
        if (abs(dx)+abs(dy)<11) continue;
        P p{(i+.5f)/a.scale-.5f,(j+.5f)/a.scale-h};
        P q;float gx[5],gy[5];
        jacobian(m,p,q,gx,gy);
        float x=(q.x+.5f)*b.scale-.5f,y=(q.y+h)*b.scale-.5f;
        if (!(x>=1 && y>=1 && x<b.w-2 && y<b.h-2))continue;
        float error=*s-b.intensity(x,y);
        if(std::abs(error)>sigma*2.6f)continue;
        float u=(b.intensity(x+1,y)-b.intensity(x-1,y))*.5f;
        float v=(b.intensity(x,y+1)-b.intensity(x,y-1))*.5f;
        float e=1/(1+sq(error/sigma));
        float scale=e*e/(380+u*u+v*v);
        float g[5];
        for(int k=0;k<5;k++)g[k]=(u*gx[k]+v*gy[k])*b.scale;
        sys.add(g,error,scale);
        n++;
    }
    if(n>50)sys.solve(m,.014f);
}
inline Estimate solvePair(const Grid& a,const Grid& b,const vector<Match>& data,const Model* previous,bool variable) {
    Estimate out{};
    const int n=int(data.size());
    out.found=n;
    if(n<7)return out;
    float tolerance=std::max(.008f,4.6f/a.scale);
    auto consider=[&](const Model& model) {
        if (model.r.z.z<.62f) return;
        float score=agreement(model,data,tolerance);
        if(score>out.score){out.model=model;out.score=score;}
    };
    if(previous && previous->variable==variable)consider(*previous);
    unsigned seed=7247;
    auto draw=[&](int end) {seed=seed*1664525u+1013904223u;return int((seed>>8)%end);};
    int count=variable?108:n<50?440:n<108?260:152;
    for(int k=0;k<count;k++) {
        int bound=std::min(n,12+k/2);
        int i=draw(bound),j=draw((k%3)?bound:n);
        if (i==j) continue;
        auto& p=data[i];auto& q=data[j];
        float d=sq(q.a.x-p.a.x)+sq(q.a.y-p.a.y);
        float r=sq(q.b.x-p.b.x)+sq(q.b.y-p.b.y);
        if (d<.003f || r<.30f*d || r>3*d)continue;
        for(float f:{.276f,.351f,.419f,.49f,.598f,.755f,1.07f,2.5f}) {
            float endF=f;
            if(variable) {
                // Rays keep the angle between them as a lens changes focal
                // length. Match that angle before solving for orientation.
                auto chord=[](P u,P v,float focal) {
                    V x=V{u.x,u.y,focal}.unit(),y=V{v.x,v.y,focal}.unit();
                    return (x-y).length();
                };
                float desired=chord(p.a,q.a,f);
                if(desired<.045f || f>1.4f)continue;
                for(int iter=0;iter<3;iter++)endF*=chord(p.b,q.b,endF)/desired;
                if(endF<.68f*f || endF>1.47f*f)continue;
            }
            auto from=basis(p.a,q.a,f),to=basis(p.b,q.b,endF);
            Model candidate{to.transpose()*from,f,endF/f,variable};
            if(residual(candidate,p)<sq(tolerance)*2)consider(candidate);
        }
    }
    Model& model=out.model;
    if (out.score<3.5f)return out;
    for(int i=0;i<6;i++) pointFit(model,data,tolerance*(i<2?1.7f:i<4?1.1f:.85f));
    out.score=agreement(model,data,tolerance,&out.votes);
    if(out.votes<6 || out.votes*10<n) return out;
    for(int i=0;i<4;i++) imageFit(model,a,b,i<2?4:3,i<2?29.f:14.f);
    int votes=0;
    float error=0,raw=0,quality=0,accepted=0;
    for(int y=4;y<a.h-4;y+=6)for(int x=3+(y%5);x<a.w-4;x+=6) {
        P p{(x+.5f)/a.scale-.5f,(y+.5f)/a.scale-.5f*a.aspect};
        auto q=model.project(p);
        float u=(q.x+.5f)*a.scale-.5f,v=(q.y+.5f*a.aspect)*a.scale-.5f;
        if (!(u>=0 && u<a.w-1 && v>=0 && v<a.h-1))continue;
        float i=a.y[y*a.w+x],j=b.y[y*b.w+x];
        float before=std::abs(i-j);
        if (before<9)continue;
        auto after=std::abs(i-b.intensity(u,v));
        raw+=std::min(before,72.f);error+=std::min(after,72.f);
        accepted+=1;
        if(after<18)quality+=1;
        votes++;
    }
    out.improvement=1-error/std::max(1.f,raw);
    out.coverage=quality/std::max(1.f,accepted);
    float amp=model.r.log().length()*model.focal+.34f*std::abs(model.zoom-1.f);
    out.valid=amp>.004f && votes>std::max(50,a.w*a.h/570) &&
              out.improvement>.31f && out.coverage>.49f && out.votes>=7;
    return out;
}
inline Estimate fit(Grid& a,Grid& b,const Model* previous) {
    if(a.points.empty())a.extract();
    b.extract();
    auto matches=pairs(a,b);
    auto rigid=solvePair(a,b,matches,previous,false);
    if(matches.size()>=16 && (!rigid.valid || rigid.improvement<.72f)) {
        auto lens=solvePair(a,b,matches,previous,true);
        if(lens.valid && lens.improvement>std::max(.61f,rigid.improvement+.052f) &&
            lens.coverage>.69f && std::abs(lens.model.zoom-1.f)>.009f && lens.votes>=10)
            rigid=lens;
    }
    // Detect mixed displacements across the screen. Uniform translation
    // remains on the desktop path so that the offsets of scrolling text are
    // preserved exactly. A tight cluster on one moving object also abstains.
    if(matches.size()>=40) {
        std::array<float,235> horizontal{},vertical{};
        unsigned cells=0;
        int n=0;
        for(auto& p:matches) {
            int x=std::clamp(int((p.a.x+.5f)*4),0,3);
            int y=std::clamp(int((p.a.y/a.aspect+.5f)*4),0,3);
            cells|=1u<<(y*4+x);
            horizontal[n]=p.b.x-p.a.x;
            vertical[n++]=p.b.y-p.a.y;
        }
        int occupied=0;
        while(cells){cells&=cells-1;++occupied;}
        auto median=[&](auto& values){
            std::nth_element(values.begin(),values.begin()+n/2,values.begin()+n);
            return values[n/2];
        };
        float dx=median(horizontal),dy=median(vertical);
        int aligned=0;
        for(auto& p:matches)
            if(sq(p.b.x-p.a.x-dx)+sq(p.b.y-p.a.y-dy)<sq(2.5f/a.scale))++aligned;
        rigid.layered=occupied>=8 && aligned*5<n*3;
    }
    return rigid;
}
class Tracker {
    Grid a,b;
    Model previous;
    bool have{},seed{};
public:
    void reset() {have=seed=false;a.points.clear();b.points.clear();}
    Estimate find(const Image& from,const Image& to) {
        if(!have)a.make(from);
        b.make(to);
        have=true;
        auto result=fit(a,b,seed?&previous:nullptr);
        if(result.valid)previous=result.model;
        seed=result.valid;
        std::swap(a,b);
        return result;
    }
};
} // namespace qf::motion::camera

