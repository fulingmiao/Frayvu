#include "gpu.hpp"
#include "cadence.hpp"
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
        smoke(d);
        for(Size s:std::array<Size,3>{{{1280,720},{1920,1080},{2560,1600}}})
            for(Quality q:{Quality::Adaptive,Quality::Fast,Quality::Fine})speed(d,s,q,2);
        speed(d,{2560,1600},Quality::Adaptive,4);
        printf("PASS\n");return 0;
    }catch(...){printf("ERROR: %s\n",winrt::to_string(currentError()).c_str());return 1;}
}
