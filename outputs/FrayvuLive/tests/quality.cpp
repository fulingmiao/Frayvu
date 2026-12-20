// Offline accuracy test. Feed pairs in capture order so camera history works.
// Each manifest line: label width height count Y|RGB "source.bgra" "reference.raw"
// References are originals at twice the source rate. In 4x mode the test
// supplies every other input and scores all three new phases.
#include "gpu.hpp"
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <iostream>
using namespace live;
namespace {
struct Score {
    int64_t error{},large{},n{};
    void add(int d){
        error+=d;
        large+=d>140;
        ++n;
    }
};
struct Reader {
    std::ifstream f;
    vector<BYTE> data;
    Reader(const std::string& path,size_t bytes):
        f(std::filesystem::path(winrt::to_hstring(path).c_str()),std::ios::binary),data(bytes) {
        need(f.good(),L"无法打开输入文件");
    }
    const BYTE* read(int index){
        auto len=std::streamoff(data.size());
        f.seekg(index*len);
        f.read(reinterpret_cast<char*>(data.data()),len);
        need(f.good(),L"输入数据长度不足");
        return data.data();
    }
};
void compare(Device& d,const Options& o,std::string name,Size s,int count,bool luma,
             const std::string& pixels,const std::string& groundTruth) {
    need(s.valid() && count>=2 && count<=10000000,L"输入尺寸或帧数错误");
    Reader input(pixels,s.pixels()*4),ref(groundTruth,s.pixels()*(luma?1:3));
    auto a=d.image(s),b=d.image(s,bgra,D3D11_BIND_RENDER_TARGET);
    auto target=d.target(b.get());
    auto read=d.image(s,bgra,0,1,true);
    Interpolator mixer(d,o);
    mixer.reset(s);
    const int stride=o.multiplier/2;
    for(int i=0;i<count;i+=stride){
        d.dc->UpdateSubresource(a.get(),0,nullptr,input.read(i),s.w*4,0);
        auto state=mixer.accept(a.get(),{0,0,s.w,s.h},false);
        if(i==0)continue;
        bool turn=state==Change::Normal && mixer.analyze();
        for(int phase=1;phase<o.multiplier;phase++){
            mixer.draw(target.get(),state==Change::Normal?float(phase)/o.multiplier:1.f);
            d.dc->CopyResource(read.get(),b.get());
            auto reference=ref.read(i*2-o.multiplier+phase);
            D3D11_MAPPED_SUBRESOURCE m{};
            check_hresult(d.dc->Map(read.get(),0,D3D11_MAP_READ,0,&m));
            AtExit end{[&]{d.dc->Unmap(read.get(),0);}};
            Score metric;
            int margin=luma?s.h/20:0;
            for(int j=margin;j<s.h-margin;j++){
                const auto p=static_cast<const BYTE*>(m.pData)+size_t(j)*m.RowPitch;
                if(luma){
                    const auto r=reference+j*s.w;
                    for(int x=0;x<s.w;x++){
                        int y=((47*p[4*x+2]+157*p[4*x+1]+16*p[4*x]+128)>>8)+16;
                        metric.add(4*abs(y-r[x]));
                    }
                }else{
                    const auto r=reference+3*j*s.w;
                    for(int x=0;x<s.w;x++)metric.add(abs(p[4*x+2]-r[3*x])+
                        2*abs(p[4*x+1]-r[3*x+1])+abs(p[4*x]-r[3*x+2]));
                }
            }
            printf("%s,%d,%.7f,%.7f,%d,%d,%d\n",name.c_str(),o.multiplier==2?i:i*2-o.multiplier+phase,metric.error/(4.*metric.n),
                metric.large*100./metric.n,turn,state==Change::Transition,state==Change::Still);
        }
    }
    fflush(stdout);
}
}
int wmain(int argc,wchar_t** argv){
    try{
        need(argc>=2,L"Quality.exe <清单> [0 自动 / 1 性能 / 2 精细] [2 / 4 倍]");
        winrt::init_apartment();
        AtExit done{[]{winrt::uninit_apartment();}};
        Device d;d.init();
        Options o;
        if(argc>2)o.quality=Quality(std::clamp(_wtoi(argv[2]),0,2));
        if(argc>3)o.multiplier=_wtoi(argv[3]);
        need(o.multiplier==2 || o.multiplier==4,L"请选择 2 或 4 倍");
        std::ifstream list{std::filesystem::path(argv[1])};
        need(list.good(),L"找不到测试清单");
        std::string name,kind,src,ref;
        Size s;
        int count{},clips{};
        puts("case,i,mae,over35percent,turn,cut,duplicate");
        while(list>>name) {
            need(bool(list>>s.w>>s.h>>count>>kind>>std::quoted(src)>>std::quoted(ref)),L"测试清单格式无效");
            need(kind=="Y" || kind=="RGB",L"参考格式应为 Y 或 RGB");
            compare(d,o,name,s,count,kind=="Y",src,ref);
            clips++;
        }
        need(clips>0 && list.eof(),L"测试清单为空或读取出错");return 0;
    }catch(...){fprintf(stderr,"FAIL %s\n",winrt::to_string(currentError()).c_str());return 1;}
}
