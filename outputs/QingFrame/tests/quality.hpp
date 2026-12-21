// QingFrameTests only. Score the recorder's actual output before encoding.
// UTF-8 manifest rows: id width height count Y|RGB "file.bgra" "double-rate.raw"
void scoreClips(int multiple) {
    std::ifstream list(dir/L"quality.lst");
    std::ofstream out(dir/L"quality.csv",std::ios::trunc);
    expect(list.good() && out.good(),L"open quality files");
    out<<"case,i,mae,over35percent,turn,cut,duplicate\n"<<std::fixed<<std::setprecision(7);
    std::string id,format,src,ref;
    int count{},clips{};
    Dims size;
    wchar_t index[12]{};
    auto len=GetEnvironmentVariableW(L"QF_TEST_SAVE_INDEX",index,DWORD(std::size(index)));
    int save=len && len<std::size(index)?_wtoi(index):-1;
    while(list>>id){
        expect(bool(list>>size.w>>size.h>>count>>format>>std::quoted(src)>>std::quoted(ref)),L"manifest row");
        expect(id.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-")==std::string::npos
            && (format=="Y" || format=="RGB") && size.w>=32 && size.h>=32 && size.w<=8192 && size.h<=8192
            && count>multiple/2 && count<=10000000,L"input format");
        std::ifstream input(fs::path(winrt::to_hstring(src).c_str()),std::ios::binary);
        std::ifstream truth(fs::path(winrt::to_hstring(ref).c_str()),std::ios::binary);
        expect(input.good() && truth.good(),L"raw inputs");
        bool gray=format=="Y";
        size_t pixels=size_t(size.w)*size.h;
        auto read=[](std::ifstream& file,int frame,vector<BYTE>& buffer){
            file.seekg(std::streamoff(frame)*buffer.size());
            file.read(reinterpret_cast<char*>(buffer.data()),buffer.size());
            expect(file.good(),L"incomplete raw frame");
        };
        auto take=[&](int i,Image spare){
            spare.w=size.w;spare.h=size.h;spare.bgra.resize(pixels*4);
            read(input,i,spare.bgra);
            return spare;
        };
        vector<BYTE> target(pixels*(gray?1:3));
        CaptureGraph graph(size);
        Options options;
        Export job;
        Flow flow(graph,&options,&job);
        int stride=multiple/2;
        Image spare=flow.push(take(0,{})),future;
        flow.render(1.f);
        for(int i=stride;i<count;i+=stride){
            if(future){spare=flow.push(std::move(future),true);future={};}
            else spare=flow.push(take(i,std::move(spare)));
            if(flow.turning() && i+stride<count) {
                future=take(i+stride,std::move(spare));
                flow.anticipate(future,i==stride?0:sec/30,sec/30,sec/30);
            }
            int turns=job.turns;
            for(int t=1;t<multiple;++t){
                bool generated=flow.render(float(t)/multiple);
                auto frame=graph.pixels();
                int idx=i*2-multiple+t, label=multiple==2?i:idx;
                if(label==save)savePng(dir/(wstring(winrt::to_hstring(id))+L".png"),frame);
                read(truth,idx,target);
                int border=gray?size.h/20:0;
                int64_t diff=0,over=0;
                for(int j=border*size.w;j<(size.h-border)*size.w;++j) {
                    const auto* p=&frame.bgra[4*j];
                    int d;
                    if(gray){
                        int y=((47*p[2]+157*p[1]+16*p[0]+128)>>8)+16;
                        d=4*abs(y-target[j]);
                    }else{
                        auto* r=&target[3*j];
                        d=abs(p[2]-r[0])+2*abs(p[1]-r[1])+abs(p[0]-r[2]);
                    }
                    diff+=d;over+=d>140;
                }
                double n=size.w*(size.h-2*border);
                out<<id<<','<<label<<','<<diff/(4*n)<<','<<over*100/n<<','<<(job.turns>turns)<<','
                   <<flow.cut()<<','<<(!generated && !flow.cut())<<'\n';
            }
        }
        out.flush();expect(out.good(),L"write metrics");
        ++clips;
    }
    expect(list.eof() && clips>0,L"manifest end");
}
