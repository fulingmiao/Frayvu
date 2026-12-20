#include "gpu.hpp"
#include "cadence.hpp"
#include "details.hpp"
#include <cstdio>
#include <fstream>
#include <filesystem>

using namespace live;
using Pixels=vector<uint32_t>;
static void expect(bool b,const char* reason){if(!b){printf("FAIL %s\n",reason);throw std::runtime_error(reason);}}
struct SurfaceTest {
    Device& d;
    Interpolator mixer;
    Size dims;
    Texture src,out,read,one;
    Target view;
    RECT region;
    SurfaceTest(Device& device,Size s,const Options& o):d(device),mixer(d,o),dims(s){
        src=d.image(s);out=d.image(s,bgra,D3D11_BIND_RENDER_TARGET);
        read=d.image(s,bgra,0,1,true);one=d.image({1,1},bgra,0,1,true);
        view=d.target(out.get());region={0,0,s.w,s.h};
        mixer.reset(s);
    }
    Change set(const Pixels& pixels,bool reset=false){
        d.dc->UpdateSubresource(src.get(),0,nullptr,pixels.data(),dims.w*4,0);
        return mixer.accept(src.get(),region,reset);
    }
    void wait(){
        D3D11_BOX box{0,0,0,1,1,1};
        d.dc->CopySubresourceRegion(one.get(),0,0,0,0,out.get(),0,&box);
        D3D11_MAPPED_SUBRESOURCE m{};
        check_hresult(d.dc->Map(one.get(),0,D3D11_MAP_READ,0,&m));
        d.dc->Unmap(one.get(),0);
    }
    Pixels finish(){
        d.dc->CopyResource(read.get(),out.get());
        Pixels p(dims.pixels());
        D3D11_MAPPED_SUBRESOURCE r{};
        check_hresult(d.dc->Map(read.get(),0,D3D11_MAP_READ,0,&r));
        for(int j=0;j<dims.h;j++)
            memcpy(p.data()+size_t(j)*dims.w,static_cast<const BYTE*>(r.pData)+size_t(j)*r.RowPitch,dims.w*4);
        d.dc->Unmap(read.get(),0);return p;
    }
};
uint32_t paper(int x,int y){
    unsigned a=unsigned(x)*13007u+unsigned(y)*311u;
    a^=a*179u+(a>>3);
    return 0xff000000u|(a*1779033703u&0x00fefefe);
}
Pixels pattern(Size s,int off){
    Pixels result(s.pixels());
    for(int y=0;y<s.h;y++)for(int x=0;x<s.w;x++){
        int q=x+5000-off;
        uint32_t v=paper(q/7,y/7);
        if((q/120+y/68)%3==0)v=paper(q/22,y/11);
        result[y*s.w+x]=v;
    }
    return result;
}
double diff(const Pixels& a,const Pixels& b,Size s){
    long long total=0;
    for(int y=12;y<s.h-12;y++)for(int x=60;x<s.w-60;x++){
        int idx=y*s.w+x;
        for(int offset:{0,8,16})total+=abs(int((a[idx]>>offset)&255)-int((b[idx]>>offset)&255));
    }
    return double(total)/((s.h-24)*(s.w-120)*3.);
}
void smoke(Device& d){
    Size s{800,448};
    Options o;
    SurfaceTest t(d,s,o);
    auto a=pattern(s,0),b=pattern(s,24);
    expect(t.set(a)==Change::Initial,"initial");
    t.mixer.draw(t.view.get(),1);
    expect(t.finish()==a,"unmodified pixels");
    expect(t.set(a)==Change::Still,"duplicate");
    expect(t.set(b)==Change::Normal,"pan");
    t.mixer.analyze();
    for(int offset:{6,8,12,16,18}) {
        auto ref=pattern(s,offset);
        t.mixer.draw(t.view.get(),offset/24.f);
        auto out=t.finish();
        double e=diff(out,ref,s);
        printf("translation %d/24 mean %.3f vs hold %.3f\n",offset,e,diff(a,ref,s));
        expect(e<diff(a,ref,s)*.66,"interpolation");
    }
    t.mixer.draw(t.view.get(),1);
    expect(t.finish()==b,"endpoint");
    t.mixer.hud(t.view.get(),30,60,144);
    auto result=t.finish();
    expect(result!=b && result.back()==b.back(),"diagnostic counter");
    Pixels white(s.pixels(),0xffffffff),black(s.pixels(),0xff000000);
    t.set(black,true);expect(t.set(white)==Change::Transition,"cut");
    t.mixer.draw(t.view.get(),1);
    expect(t.finish()==white,"cut passthrough");
    t.mixer.lightweight(true);expect(t.mixer.light(),"flow profile");
    Pixels dull(s.pixels()),light(s.pixels()),middle(s.pixels());
    for(int y=0;y<s.h;y++)for(int x=0;x<s.w;x++){
        int k=y*s.w+x;
        unsigned char value=BYTE(16+((x/27*11+y/38*27)%75));
        dull[k]=0xff000000u+value*0x10101u;
        light[k]=dull[k]+0x545454u;
        middle[k]=dull[k]+0x2a2a2au;
    }
    t.set(dull,true);
    expect(t.set(light)==Change::Normal,"exposure mistaken for cut");
    t.mixer.analyze();t.mixer.draw(t.view.get(),.5f);
    expect(diff(t.finish(),middle,s)<1.2,"lighting interpolation");
    for(int level:{50,75,100}){
        Options manual;manual.analysis=level;manual.camera=false;
        SurfaceTest u(d,s,manual);
        u.set(a);u.set(b);expect(!u.mixer.analyze(),"camera disabled");
        u.mixer.draw(u.view.get(),.5f);
        auto half=u.finish();
        expect(u.mixer.scale()==level && half!=a && half!=b,"manual motion scale");
        expect(u.set(b)==Change::Still,"duplicate interrupted pair");
        u.mixer.draw(u.view.get(),.5f);
        expect(u.finish()==half,"duplicate changed pair");
        u.mixer.draw(u.view.get(),1);
        expect(u.finish()==b,"manual endpoint");
        u.mixer.lightweight(true);
        expect(u.mixer.scale()==level,"manual scale changed under load");
    }
    printf("PASS pan, endpoints, duplicates, scene cut, exposure, HUD, manual scales\n");fflush(stdout);
}
// Rotate a pinhole camera across a textured wall. Reference pixels come
// from the intermediate ray, independently of the motion estimator.
void turningWithOverlay(Device& d){
    const Size s{976,544};
    auto wall=[&](float angle){
        Pixels p(s.pixels());
        for(int y=0;y<s.h;y++)for(int x=0;x<s.w;x++){
            float u=(x+.5f-s.w*.5f)/s.w;
            float v=(y+.5f-s.h*.5f)/s.w;
            float depth=.54f*std::cos(angle)-u*std::sin(angle);
            int i=int(2200+745*(std::cos(angle)*u+.54f*std::sin(angle))/depth);
            int j=int(1900+745*v/depth);
            auto pixel=paper(i/39,j/35);
            if(i%39<3 || j%35<3)pixel=0xff303244;
            if(x>=22 && x<196 && y>=438 && y<488)
                pixel=(x%11<5 && y>447 && y<478)?0xffe6f8ff:0xff152639;
            p[y*s.w+x]=pixel;
        }
        return p;
    };
    SurfaceTest rig(d,s,Options{});
    auto a=wall(-.23f);
    rig.set(a,true);
    int turns=0;
    double error=0,held=0;
    long long overlayError=0;
    for(int j=0;j<4;j++){
        auto b=wall(-.23f+(j+1)*.115f),ref=wall(-.23f+(j+.5f)*.115f);
        expect(rig.set(b)==Change::Normal,"rotating pair mistaken for cut");
        turns+=rig.mixer.analyze();
        rig.mixer.draw(rig.view.get(),.5f);
        auto out=rig.finish();
        error+=diff(out,ref,s);held+=diff(a,ref,s);
        for(int y=443;y<483;y++)for(int x=28;x<190;x++)
            for(int shift:{0,8,16}){
                int at=y*s.w+x;
                overlayError+=std::abs(int((out[at]>>shift)&255)-int((ref[at]>>shift)&255));
            }
        a.swap(b);
    }
    double fixedError=double(overlayError)/(4*40*162*3);
    printf("camera %d/4 rotated MAE %.2f vs hold %.2f, fixed text %.2f\n",turns,error/4,held/4,fixedError);
    expect(turns>=3 && error<held*.48,"perspective motion recovery");
    expect(fixedError<4.,"stationary corner text dragged with camera");
    auto other=pattern(s,0);
    expect(rig.set(other,true)==Change::Initial,"rotation history reset");
    rig.mixer.draw(rig.view.get(),.5f);
    expect(rig.finish()==other,"old motion leaked after discontinuity");
}
// A dim independently moving object in front of a rotating textured wall.
// The translucent bar is fixed to the screen. Its background still moves.
void parallaxDuringTurn(Device& d){
    const Size s{976,544};
    auto scene=[&](int tick){
        float angle=(tick-4)*.05f,cs=std::cos(angle),sn=std::sin(angle);
        Pixels p(s.pixels());
        for(int y=0;y<s.h;y++)for(int x=0;x<s.w;x++){
            float u=(x+.5f-s.w*.5f)/s.w,v=(y+.5f-s.h*.5f)/s.w;
            float depth=.54f*cs-u*sn;
            int i=int(2200+745*(cs*u+.54f*sn)/depth);
            int j=int(1900+745*v/depth);
            int l=23+int(paper(i/37,j/41)&127);
            if(i%37<2 || j%41<2)l=21;
            int dx=x-(681+tick*2),dy=y-(350-tick);
            if(dx*dx+4*dy*dy<120*120)
                l=23+int(paper((dx+150)/21,(dy+80)/14)&15);
            if(x>=121 && x<852 && y>=430 && y<476){
                l=12+l/5;
                if(y>=442 && y<461 && (x%73)<22)l=(x%7)<3?201:72;
            }
            p[y*s.w+x]=0xff000000u|uint32_t(l)*0x10101u;
        }
        return p;
    };
    SurfaceTest rig(d,s,Options{});
    rig.set(scene(0),true);
    double foreground=0,bar=0,background=0;
    int turns=0;
    for(int step=1;step<=4;step++){
        int tick=2*step-1;
        expect(rig.set(scene(tick+1))==Change::Normal,"parallax mistaken for cut");
        turns+=rig.mixer.analyze();
        rig.mixer.draw(rig.view.get(),.5f);
        auto out=rig.finish(),ref=scene(tick);
        auto mae=[&](int x0,int y0,int w,int h){
            long long error=0;
            for(int y=y0;y<y0+h;y++)for(int x=x0;x<x0+w;x++){
                int i=y*s.w+x;
                error+=std::abs(int(out[i]&255)-int(ref[i]&255));
            }
            return double(error)/(w*h);
        };
        foreground+=mae(570+2*tick,313-tick,222,74);
        bar+=mae(127,434,719,38);
        background+=mae(110,36,720,218);
    }
    printf("mixed motion %d/4 foreground %.3f panel %.3f wall %.3f\n",
           turns,foreground/4,bar/4,background/4);
    expect(turns>=3 && background/4<9.,"perspective background lost");
    expect(foreground/4<5.,"foreground was shifted with the wall");
    expect(bar/4<7.5,"translucent panel ghosted during rotation");
}
void thinForeground(Device& d){
    // Exercise the public renderer on flat backgrounds. The old midpoint
    // search could match identical background on both sides of a moving line.
    const Size s{400,240};
    auto bars=[&](int x,int width,int height,uint32_t ink){
        Pixels p(s.pixels(),0xff686868);
        for(int y=68;y<68+height;++y)for(int u=x;u<x+width;++u)p[y*s.w+u]=ink;
        return p;
    };
    const uint32_t red=0xfff83020,cyan=0xff08dfef;
    auto a=bars(72,4,60,red),b=bars(112,4,60,red),c=bars(160,4,60,red);
    detail::Tracker track;
    track.match(a,b,s);
    expect(track.valid.size()==1 && track.valid[0].ax==0,"moving elongated detail");
    track.match(b,c,s);
    expect(track.valid.size()==1 && std::abs(track.valid[0].ax-8)<.01f,"detail acceleration");
    track.clear();
    track.match(b,c,s);
    expect(track.valid.size()==1 && track.valid[0].ax==0,"detail history after reset");
    track.match(c,c,s);
    expect(track.valid.empty(),"stationary label");
    track.match(c,bars(190,4,60,cyan),s);
    expect(track.valid.empty(),"unrelated colours");
    track.clear();
    track.match(bars(72,49,60,red),bars(112,49,60,red),s);
    expect(track.valid.empty(),"large filled region");
    track.clear();
    auto ambiguous=bars(92,4,60,red);
    auto twin=bars(52,4,60,red);
    for(size_t i=0;i<twin.size();i++)if(twin[i]==red)ambiguous[i]=red;
    track.match(a,ambiguous,s);
    expect(track.valid.empty(),"ambiguous parallel strokes");
    auto blade=[&](int x,int handle,bool visible){
        Pixels pixels=bars(x,4,60,visible?red:0xff686868);
        for(int y=135;y<139;y++)for(int u=handle-8;u<handle+12;u++)pixels[y*s.w+u]=cyan;
        return pixels;
    };
    auto follow=[&](int off,bool stable){
        track.clear();
        auto before=blade(72,72+off,stable);
        auto left=blade(100,76+off,true);
        auto right=blade(128,104+off,true);
        track.match(before,left,s);
        track.match(left,right,s);
        for(auto& pair:track.valid)if(pair.a.length>12)return pair.ax;
        return -1000.f;
    };
    expect(std::abs(follow(24,false)-24)<.01f,"occluded stroke lost its co-moving anchor");
    expect(follow(80,false)==0,"unrelated motion used as anchor");
    const float steady=follow(24,true);
    printf("uniform speed, normal acceleration %.7f\n",steady);
    expect(std::abs(steady)<.001f,"constant motion overridden by anchor");
    track.clear();
    Options o;
    SurfaceTest surface(d,s,o);
    for(auto ink:{red,cyan}){
        auto l=bars(72,4,60,ink),r=bars(112,4,60,ink);
        expect(surface.set(l,true)==Change::Initial && surface.set(r)==Change::Normal,"stroke pair");
        surface.mixer.analyze();
        for(int phase:{1,2,3}){
            surface.mixer.draw(surface.view.get(),phase*.25f);
            auto interpolated=surface.finish();
            int keep=0,foreign=0;
            for(int y=78;y<118;y++)for(int x=0;x<s.w;x++){
                auto color=interpolated[y*s.w+x];
                int chroma=int((color>>16)&255)-int(color&255);
                if((ink==red?chroma:-chroma)>120){
                    if(x>=72+phase*10 && x<76+phase*10)keep++;
                    if(std::abs(x-(73+phase*10))>5)foreign++;
                }
            }
            expect(keep>130,"projected line disappeared");
            expect(foreign<32,"projected line left a second copy");
        }
        surface.mixer.draw(surface.view.get(),1);
        expect(surface.finish()==r,"detail altered endpoint");
    }
    // Grey edging can travel with a coloured core. Without a third
    // observation it is hard to distinguish the edge from the background.
    auto trimmed=[&](int x){
        auto image=bars(x,8,60,red);
        for(int y=68;y<128;y++)for(int xx=x+8;xx<x+12;xx++)
            image[y*s.w+xx]=0xfff5f5f5;
        return image;
    };
    auto ghostCheck=[&](int start){
        auto initial=trimmed(34),second=trimmed(64),third=trimmed(94);
        if(start==0){
            surface.set(initial,true);
            surface.set(second);surface.mixer.analyze();
        }else surface.set(second,true);
        surface.set(third);surface.mixer.analyze();
        surface.mixer.draw(surface.view.get(),.5f);
        return surface.finish();
    };
    auto stable=ghostCheck(0),cold=ghostCheck(1);
    int white=0,spread=0;
    for(int y=80;y<116;++y){
        white+=(stable[y*s.w+87]&255)>190;
        spread+=stable[y*s.w+95]!=cold[y*s.w+95];
    }
    printf("adjacent trim detected %d/36 rows, distant changes %d\n",white,spread);
    expect(white>=28 && spread==0,"persistent trim or halo");
    puts("PASS thin foreground, colour, acceleration, ambiguity, phase and history reset");
}
void speed(Device& d,Size s,Quality q,int multiplier){
    Options o;o.quality=q;
    SurfaceTest t(d,s,o);
    auto a=pattern(s,0),b=pattern(s,22);
    t.set(a);
    vector<double> samples;
    int n=32;
    for(int i=0;i<n+6;i++) {
        double start=now();
        expect(t.set(i%2?a:b)==Change::Normal,"input");
        t.mixer.analyze();
        for(int k=0;k<multiplier;k++)t.mixer.draw(t.view.get(),float(k+1)/multiplier);
        t.wait();
        if(i>=6)samples.push_back((now()-start)*1000);
    }
    std::sort(samples.begin(),samples.end());
    printf("%dx%d @ %d profile %d scale %d: %.2f p50, %.2f p95 ms per input\n",s.w,s.h,multiplier,int(q),t.mixer.scale(),samples[n/2],samples[19*n/20]);fflush(stdout);
}
void files(Device& d,const wchar_t* list,int quality,const wchar_t* output) {
    auto folder=std::filesystem::path(output);
    std::filesystem::create_directories(folder);
    Options o;o.quality=Quality(std::clamp(quality,0,2));
    std::ifstream todo{std::filesystem::path(list)};
    expect(todo.good(),"list load");
    int width,height,n;
    std::string base;
    while(todo>>base>>width>>height>>n){
        Size size{width,height};expect(size.valid() && n>=2,"size");
        Pixels p(size.pixels());SurfaceTest t(d,size,o);
        std::ifstream src(base+".bgra",std::ios::binary);expect(src.good(),"open input");
        std::ofstream dst(folder/std::filesystem::path(base+".out").filename(),std::ios::binary);expect(dst.good(),"open output");
        int turn=0,cuts=0,still=0;
        for(int j=0;j<n;j++){
            src.read(reinterpret_cast<char*>(p.data()),p.size()*4);expect(src.good(),"read");
            auto state=t.set(p);
            if(!j)continue;
            if(state==Change::Normal)turn+=t.mixer.analyze();
            cuts+=state==Change::Transition;
            still+=state==Change::Still;
            t.mixer.draw(t.view.get(),state==Change::Normal?.5f:1.f);
            auto out=t.finish();
            dst.write(reinterpret_cast<char*>(out.data()),out.size()*4);expect(dst.good(),"save");
        }
        printf("%s turns %d cuts %d still %d\n",base.c_str(),turn,cuts,still);fflush(stdout);
    }
}
int wmain(int argc,wchar_t** argv){
    try{
        winrt::init_apartment();
        AtExit end{[]{winrt::uninit_apartment();}};
        Device d;d.init();
        printf("GPU %s\n",winrt::to_string(d.name).c_str());
        if(argc>1){files(d,argv[1],argc>2?_wtoi(argv[2]):0,argc>3?argv[3]:L".");return 0;}
        smoke(d);thinForeground(d);turningWithOverlay(d);parallaxDuringTurn(d);
        if(GetEnvironmentVariableW(L"LIVE_SMOKE",nullptr,0))return 0;
        for(Size s:std::array<Size,3>{{{1280,720},{1920,1080},{2560,1600}}})
            for(Quality q:{Quality::Adaptive,Quality::Fast,Quality::Fine})speed(d,s,q,2);
        speed(d,{2560,1600},Quality::Adaptive,4);
        printf("PASS\n");return 0;
    }catch(...){printf("ERROR: %s\n",winrt::to_string(currentError()).c_str());return 1;}
}
