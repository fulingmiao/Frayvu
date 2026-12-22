// Rebuild the Windows icon from the same vector mark as the title bar.
// This optional test tool writes only inside the test output directory.
void writeIcon(bool live) {
    const auto folder=dir/(live?L"live-icon":L"icon");
    fs::create_directories(folder);
    constexpr int sizes[]{16,20,24,32,40,48,64,96,128,256};
    Canvas canvas;
    canvas.dark=true; // light edge also separates the icon from a dark taskbar
    std::ofstream out(folder/L"app.ico",std::ios::binary|std::ios::trunc);
    auto emit=[&](uint32_t number,int bytes){out.write(reinterpret_cast<const char*>(&number),bytes);};
    emit(0,2);emit(1,2);emit(uint32_t(std::size(sizes)),2);
    uint32_t offset=6+16*uint32_t(std::size(sizes));
    vector<fs::path> images;
    for(int edge:sizes) {
        const int size=edge*4;
        auto dc=CreateCompatibleDC(nullptr);
        expect(dc!=nullptr,L"icon DC");
        Finally release([&]{DeleteDC(dc);});
        BITMAPINFO info{};
        info.bmiHeader={sizeof(BITMAPINFOHEADER),size,-size,1,32,BI_RGB};
        void* ptr{};
        auto bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&ptr,nullptr,0);
        expect(bitmap && ptr,L"icon surface");
        auto old=SelectObject(dc,bitmap);
        Finally restore([&]{SelectObject(dc,old);DeleteObject(bitmap);});
        auto render=[&](Color base){
            canvas.begin(dc,size,size,96);
            canvas.box({0,0,float(size),float(size)},0,base);
            canvas.appIcon(float(size),live,edge>=24);
            canvas.end();GdiFlush();
            auto bytes=static_cast<const BYTE*>(ptr);
            return vector<BYTE>(bytes,bytes+size_t(size)*size*4);
        };
        // The UI's DC is opaque. Render against two solid backgrounds to
        // obtain the true coverage at the round corners, including small sizes.
        auto black=render(0),white=render(0xffffff);
        Image im{edge,edge,vector<BYTE>(size_t(edge)*edge*4)};
        for(int y=0;y<edge;++y)for(int x=0;x<edge;++x){
            int rgb[3]{},alpha=0;
            for(int j=0;j<4;++j)for(int i=0;i<4;++i){
                int k=4*((4*y+j)*size+4*x+i);
                for(int c=0;c<3;++c)rgb[c]+=black[k+c];
                alpha+=std::clamp(255+black[k]-white[k],0,255);
            }
            auto pixel=im.bgra.data()+4*(y*edge+x);
            if(alpha)for(int c=0;c<3;++c)pixel[c]=BYTE(std::min(255,(rgb[c]*255+alpha/2)/alpha));
            pixel[3]=BYTE((alpha+8)/16);
        }
        images.push_back(folder/(to_wstring(edge)+L".png"));
        savePng(images.back(),im);
        auto length=uint32_t(fs::file_size(images.back()));
        emit(edge,1);emit(edge,1);emit(0,2);emit(1,2);emit(32,2);emit(length,4);emit(offset,4);
        offset+=length;
    }
    for(auto& image:images) {
        std::ifstream file(image,std::ios::binary);
        out<<file.rdbuf();
    }
    out.close();
    expect(out.good() && fs::file_size(folder/L"app.ico")==offset,L"icon directory and data");
    for(int edge:sizes) {
        auto icon=HICON(LoadImageW(nullptr,(folder/L"app.ico").c_str(),IMAGE_ICON,edge,edge,LR_LOADFROMFILE));
        expect(icon!=nullptr,L"Windows ICO decoder");
        DestroyIcon(icon);
    }
}
void buildAppIcon() {
    writeIcon(false);
    writeIcon(true);
    logLine(L"Both products: 10 icon sizes each rendered and loaded with Win32");
}
