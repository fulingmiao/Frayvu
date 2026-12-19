// Verify a complete sweep with a known moving source. The timestamp checks
// include target rates that do not divide evenly into ten million ticks.
void testRates() {
    auto dirRates=dir/L"rates";
    fs::create_directories(dirRates);
    auto low=dirRates/L"low-input.mp4";
    {
        Options o;o.gpu=true;o.loopback=o.mic=false;o.fps=15;o.quality=2;
        CaptureGraph graph({384,216});
        auto image=[](int n) {
            Image im{384,216,vector<BYTE>(384*216*4)};
            auto pixels=reinterpret_cast<UINT*>(im.bgra.data());
            std::fill_n(pixels,384*216,0xff0d282cu);
            for(int y=52;y<119;y++)std::fill_n(pixels+y*384+30+8*n,58,0xffffa747u);
            return im;
        };
        Clip result;graph.upload(image(0));Movie movie(low,o,graph,result);
        for(int n=1;n<30;++n){
            graph.upload(image(n));
            movie.video(graph,n*sec/15,(n+1)*sec/15-n*sec/15);
        }
        movie.close();
    }
    auto run=[&](const fs::path& input,int target,int count,const wchar_t* name,bool project=false,bool gpu=true){
        Clip src;auto image=readVideo(input,0,300,&src);
        expect(bool(image),L"read rate test input");
        Options o;o.folder=dirRates/name;o.smoothFps=target;o.gpu=gpu;
        Export job;
        if(project) {
            job.project=std::make_unique<Project>();
            auto& e=job.project->edits;
            e.backdrop.style=1;e.backdrop.video=85;
            e.covers.push_back({200*ms,1800*ms,.46f,.48f,.56f,.58f});
        }
        smoothVideo(src,o,job);
        if(!job.error.empty())fail(to_wstring(target)+L" fps "+job.error);
        auto& out=job.result;
        note(out);
        expect(out.frames==count && abs(out.fps-target)<.1 && abs(out.duration-src.duration)<40*ms,
            L"selected frame rate, count or duration");
        expect(out.hasAudio==src.hasAudio && out.original==input && out.edited==project,L"audio, source link and edits");
        expect(out.file.stem().wstring().find(L"_"+to_wstring(target)+L"帧")!=wstring::npos,L"rate in filename");
        expect(job.progress==100 && job.inserted>0,L"motion interpolation, not copies");
        logLine(L"  Target "+to_wstring(target)+L", motion frames "+to_wstring(job.inserted.load()));
        return out.file;
    };
    Clip raw;
    readVideo(low,0,200,&raw);
    expect(abs(raw.fps-15)<.1,L"15 fps source");
    for(int fps:framePresets) {
        auto file=run(low,fps,2*fps,L"presets");
        if(fps<120)continue;
        // Seek out of order including near the end of a long GOP. Check
        // content against the analytic trajectory, not just stream metadata.
        for(Tick target:{1825*ms,225*ms,1525*ms,925*ms,1925*ms}){
            auto t=Tick(std::llround(target*double(fps)/sec))*sec/fps;
            auto pic=readVideo(file,t,384);
            expect(pic && pic.w==384 && pic.h==216,L"reopen high fps file");
            int sum=0,points=0;
            for(int y=59;y<109;y++)for(int x=0;x<pic.w;x++)
                if(pic.bgra[4*(y*pic.w+x)+2]>180){sum+=x;++points;}
            auto desired=58.5+120.*t/sec;
            double center=points?double(sum)/points:-1;
            if(abs(center-desired)>2.5)
                fail(L"Seek mismatch at "+preciseTime(t)+L", "+fpsLabel(fps)+L", center "+to_wstring(center)+L" vs "+to_wstring(desired));
        }
    }
    logLine(L"Random-access content verified across 120, 144, 165, 180, 200 and 240 fps");
    auto sound=dir/L"tone-device.mp4";
    auto sixty=run(sound,60,180,L"sound");
    run(sound,90,270,L"sound");
    run(sound,120,360,L"sound");
    run(sound,144,432,L"sound");
    run(sound,165,495,L"sound");
    run(sound,240,720,L"sound");
    run(sound,113,339,L"custom",true);
    run(sixty,120,360,L"from60");
    run(low,120,240,L"software",false,false);
    Clip src;readVideo(sixty,0,300,&src);
    for(int fps:{-1,0,23,30,59,60,241,999}){
        Options o;o.smoothFps=fps;o.folder=dirRates/L"invalid";
        Export bad;smoothVideo(src,o,bad);
        expect(!bad.error.empty() && bad.result.file.empty(),L"reject invalid, equal and lower frame rates");
    }
    expect(!higherRate(59.94,60) && higherRate(59.94,120) && suggestRate(59.94,60)==120 &&
        suggestRate(120,60)==240 && !suggestRate(240,60),L"high fps input suggestions");
    logLine(L"16 presets, custom output, audio, project, 60 to 120, software encode and invalid targets passed");
}
