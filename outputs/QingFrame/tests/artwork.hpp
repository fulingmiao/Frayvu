// Reproducible example assets. The package never contains user wallpaper
// thumbnails, installed app files or the contents of an actual screen.
void exampleArt() {
    auto root=dir/L"art";
    fs::create_directories(root);
    Image icon{110,128,vector<BYTE>(110*128*4)};
    constexpr float points[][2]={{6,6},{13,100},{35,79},{57,121},{77,109},{56,69},{98,66}};
    for(int y=0;y<icon.h;y++)for(int x=0;x<icon.w;x++){
        bool inside=false;float closest=1000.f;
        for(int i=0;i<7;i++){
            auto& a=points[i];auto& b=points[(i+1)%7];
            float dx=b[0]-a[0],dy=b[1]-a[1];
            float amount=std::clamp(((x-a[0])*dx+(y-a[1])*dy)/(dx*dx+dy*dy),0.f,1.f);
            closest=std::min(closest,std::hypot(x-a[0]-amount*dx,y-a[1]-amount*dy));
            if((a[1]>y)!=(b[1]>y) && x<a[0]+(y-a[1])*dx/dy)inside=!inside;
        }
        auto* p=&icon.bgra[4*(y*icon.w+x)];
        if(!inside && closest>5.f)continue;
        p[0]=29;p[1]=45;p[2]=28;p[3]=255;
        if(inside || closest<3.f)p[0]=p[1]=p[2]=255;
        if(inside && closest>1.f){p[0]=51;p[1]=BYTE(186-72.f*y/128);p[2]=247;}
    }
    savePng(root/L"pointer.png",icon);
    constexpr const char* labels[]={"潮汐","暮色","春山","晴空","霞光","远岫"};
    for(int k=0;k<6;k++) {
        int w=k?640:1920,h=k?360:1080;
        Image backdrop{w,h,vector<BYTE>(size_t(w)*h*4)};
        constexpr UINT palettes[][3]={{0x102c4e,0x338f97,0xb6efc7},{0x2f2351,0x987de9,0xffdebf},
            {0x11343b,0x51a484,0xffebbd},{0x243760,0x649cca,0xe5f4ff},
            {0x642e58,0xe68981,0xffde8b},{0x1d2b49,0x5d89aa,0xe2f2e9}};
        for(int y=0;y<h;y++)for(int x=0;x<w;x++) {
            double a=double(x)/w,b=double(y)/h;
            double u=a*.48+(1.-b)*.5+.19*std::cos(4.9*a+2.9*b+.85*k);
            for(int ring=0;ring<6;ring++) {
                double t=b-.39*a+.20*sin(a*4.2+.4*ring+k*.7)+.028*ring;
                u+=.028*std::cos(7*t+.27*ring);
                double d=std::abs(t-ring*.16+.28);
                u+=.08*exp(-15*d)+.028*exp(-160*d);
            }
            u=std::clamp(.17+.66*u,0.,1.);
            auto* p=&backdrop.bgra[4*(size_t(y)*w+x)];
            for(int j=0;j<3;++j){
                auto part=[&](int c){return double((palettes[k][c]>>(8*j))&255);};
                double c=std::lerp(std::lerp(part(0),part(1),u),std::lerp(part(1),part(2),u),u);
                p[j]=BYTE(std::lround(c));
            }
            p[3]=255;
        }
        auto project=root/L"library"/to_wstring(k+1);fs::create_directories(project);
        if(!k)savePng(root/L"sample.png",backdrop);
        savePng(project/L"cover.png",backdrop);
        if(k<2)fs::copy_file(dir/L"tone-device.mp4",project/L"sample.mp4",fs::copy_options::overwrite_existing);
        std::ofstream json(project/L"project.json");
        json<<"{\"title\":\""<<labels[k]<<"\",\"type\":\""<<(k<2?"video":k==4?"web":"scene")<<"\","
            <<"\"file\":\""<<(k<2?"sample.mp4":"scene.pkg")<<"\",\"preview\":\"cover.png\"}";
    }
}
