#include "media.hpp"
#include "wallpaper.hpp"
#include "gif.hpp"
#include "audio_lead.hpp"
namespace qf {
namespace {
constexpr DWORD videoStream=DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
constexpr DWORD audioStream=DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
struct Reader {
    com_ptr<IMFSourceReader> reader;
    DWORD index{};
    bool ended{};
    bool changed{};
    com_ptr<IMFSample> current;
    Tick pts{}, len{};
    Reader(const fs::path& path,DWORD stream) : index(stream) {
        if(!fs::is_regular_file(path))fail(tr(L"找不到视频文件，请确认文件位置。"));
        auto a=attributes();
        if (stream==videoStream) check_hresult(a->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE));
        auto hr=MFCreateSourceReaderFromURL(path.c_str(),a.get(),reader.put());
        if(SUCCEEDED(hr))hr=reader->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS),FALSE);
        if(SUCCEEDED(hr))hr=reader->SetStreamSelection(index,TRUE);
        if(FAILED(hr)){
            if(stream==audioStream)fail(tr(L"无法打开原片的音轨，已取消导出。"),hr);
            reader=nullptr;
        }
    }
    bool next() {
        current=nullptr;
        while (!ended) {
            DWORD flags{};
            check_hresult(reader->ReadSample(index,0,nullptr,&flags,&pts,current.put()));
            if (flags&MF_SOURCE_READERF_ERROR) fail(tr(L"解码失败，视频可能不完整。"));
            if (flags&MF_SOURCE_READERF_ENDOFSTREAM) ended=true;
            if (flags&MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) changed=true;
            if (current) {
                len=0; current->GetSampleDuration(&len);
                return true;
            }
        }
        return false;
    }
};
struct Video : Reader {
    Dims size{};
    Tick total{};
    FrameFormat layout{};
    double rate{};
    int codec{frmedia::Unknown};
    bool hasAudio{},preview{};
    const frmedia::Api* media{};
    std::unique_ptr<frmedia::Reader,void(*)(frmedia::Reader*)> software{nullptr,nullptr};
    explicit Video(const fs::path& path,bool thumb=false) :Reader(path,videoStream),preview(thumb) {
        com_ptr<IMFMediaType> native,audio;
        GUID subtype{};
        if(reader && SUCCEEDED(reader->GetNativeMediaType(index,0,native.put()))) {
            native->GetGUID(MF_MT_SUBTYPE,&subtype);
            if(subtype==MFVideoFormat_H264)codec=frmedia::H264;
            if(subtype==MFVideoFormat_HEVC || subtype==MFVideoFormat_HEVC_ES)codec=frmedia::HEVC;
            if(subtype==MFVideoFormat_AV1)codec=frmedia::AV1;
            if(!thumb && MFGetAttributeUINT32(native.get(),MF_MT_VIDEO_ROTATION,0))
                fail(tr(L"请先将视频旋转到正确方向再导出。"));
        }
        auto type=typeOf(MFMediaType_Video,MFVideoFormat_RGB32);
        if(!reader || codec==frmedia::HEVC || codec==frmedia::AV1 ||
           FAILED(reader->SetCurrentMediaType(index,nullptr,type.get()))){
            // MP4 video support is independent of Windows Store extensions.
            media=&codecApi();
            frmedia::Info desc{};
            frmedia::Reader* ptr{};
            codecCheck(media->input(path.c_str(),&desc,&ptr),tr(L"无法解码此文件，请使用 H.264、HEVC 或 AV1 的 MP4。"));
            software=decltype(software)(ptr,media->close);
            size={desc.width,desc.height};
            layout={size,{0,0,size.w,size.h},size.w*4};
            hasAudio=desc.audio!=0;rate=desc.fps;total=desc.duration;codec=desc.codec;
            reader=nullptr;
            return;
        }
        hasAudio=SUCCEEDED(reader->GetNativeMediaType(audioStream,0,audio.put()));
        com_ptr<IMFMediaType> format;
        check_hresult(reader->GetCurrentMediaType(index,format.put()));
        UINT w{},h{},n{},d{};
        check_hresult(MFGetAttributeSize(format.get(),MF_MT_FRAME_SIZE,&w,&h));
        if (!thumb && (w<32 || h<32 || w>4096 || h>4096 || (w&1) || (h&1) || uint64_t(w)*h>4096ull*2160))
            fail(tr(L"暂不支持此画面尺寸。请使用宽和高为偶数、最大 4K 的视频。"));
        layout=displayLayout(format.get());
        size=layout.visible();
        if (SUCCEEDED(MFGetAttributeRatio(format.get(),MF_MT_FRAME_RATE,&n,&d)) && d) rate=double(n)/d;
        UINT32 rot=MFGetAttributeUINT32(format.get(),MF_MT_VIDEO_ROTATION,0);
        if (rot && !thumb) fail(tr(L"请先将视频旋转到正确方向再补帧。"));
        PROPVARIANT duration{};
        auto hr=reader->GetPresentationAttribute(DWORD(MF_SOURCE_READER_MEDIASOURCE),MF_PD_DURATION,&duration);
        if(!thumb)check_hresult(hr);
        total=duration.hVal.QuadPart;
        PropVariantClear(&duration);
        if (!thumb && (total<sec/60 || total>72*3600*sec)) fail(tr(L"视频时长无效。"));
    }
    bool seek(Tick t){
        if(software)codecCheck(media->seek(software.get(),t),tr(L"无法定位视频时间。"));
        else {
            PROPVARIANT pos{};pos.vt=VT_I8;pos.hVal.QuadPart=t;
            if(FAILED(reader->SetCurrentPosition(GUID_NULL,pos)))return false;
        }
        ended=false;current=nullptr;return true;
    }
    bool next() {
        if(software) {
            current=nullptr;
            if(ended)return false;
            const int bytes=size.w*size.h*4;
            auto frame=makeSample(bytes);
            com_ptr<IMFMediaBuffer> buffer;
            check_hresult(frame->GetBufferByIndex(0,buffer.put()));
            BYTE* data{};
            check_hresult(buffer->Lock(&data,nullptr,nullptr));
            Finally unlock([&]{buffer->Unlock();});
            int state=media->read(software.get(),data,bytes,&pts,&len);
            codecCheck(state,tr(L"视频帧解码失败。"));
            if(!state){ended=true;return false;}
            current=std::move(frame);
            return true;
        }
        if(!Reader::next())return false;
        if (changed) {
            com_ptr<IMFMediaType> format;
            check_hresult(reader->GetCurrentMediaType(index,format.put()));
            layout=displayLayout(format.get(),size);
            if (!preview && (layout.visible().w!=size.w || layout.visible().h!=size.h))
                fail(tr(L"视频的有效画面尺寸改变了，无法继续补帧。"));
            changed=false;
        }
        return true;
    }
    Image image(Image reuse={}) {
        return sampleBgra(current.get(),layout.buffer,layout.stride,0,layout.crop,std::move(reuse));
    }
};
struct Sound : Reader {
    com_ptr<IMFMediaType> pass;
    UINT bytesPerSecond{},frequency{};
    Tick lead{},begin{},end{};
    explicit Sound(const fs::path& path,Tick start=0,Tick stop=0):Reader(path,audioStream),begin(start),end(stop) {
        com_ptr<IMFMediaType> format;
        check_hresult(reader->GetNativeMediaType(index,0,format.put()));
        GUID codec{};
        check_hresult(format->GetGUID(MF_MT_SUBTYPE,&codec));
        if (!end && codec==MFAudioFormat_AAC) {
            check_hresult(reader->SetCurrentMediaType(index,nullptr,format.get()));
            frequency=MFGetAttributeUINT32(format.get(),MF_MT_AUDIO_SAMPLES_PER_SECOND,audioRate);
            pass=std::move(format);
        } else {
            auto pcm=typeOf(MFMediaType_Audio,MFAudioFormat_PCM);
            bytesPerSecond=audioRate*4;
            check_hresult(pcm->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,audioRate));
            check_hresult(pcm->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,2));
            check_hresult(pcm->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16));
            check_hresult(pcm->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT,4));
            check_hresult(pcm->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,bytesPerSecond));
            require(reader->SetCurrentMediaType(index,nullptr,pcm.get()),tr(L"音轨格式不支持转换，请使用带 AAC 音轨的 MP4。"));
        }
        if(begin>sec) {
            PROPVARIANT position{};position.vt=VT_I8;position.hVal.QuadPart=begin-250*ms;
            reader->SetCurrentPosition(GUID_NULL,position);
        }
        next();
        if (pass && current && pts==0) lead=AudioLead{}.read(path,frequency);
    }
    void partial(Movie& film){
        // AAC access units straddle arbitrary cuts. Slice decoded stereo PCM
        // in samples and restart the audio clock at the selected in point.
        com_ptr<IMFMediaBuffer> buffer;
        check_hresult(current->ConvertToContiguousBuffer(buffer.put()));
        DWORD bytes{};BYTE* data{};
        check_hresult(buffer->Lock(&data,nullptr,&bytes));
        Finally unlock([&]{buffer->Unlock();});
        const Tick n=bytes/4;
        auto frameIndex=[&](Tick t){
            return std::clamp<Tick>(Tick(std::llround((t-pts)*(double(audioRate)/sec))),0,n);
        };
        Tick first=frameIndex(begin),last=frameIndex(end);
        if(first>=last)return;
        auto block=makeSample(DWORD(4*(last-first)),data+first*4);
        film.packet(block.get(),std::max<Tick>(0,pts+first*sec/audioRate-begin),(last-first)*sec/audioRate);
    }
    void through(Tick time,Movie& film) {
        if(end){
            while(current && pts<std::min(end,begin+time)){
                partial(film);next();
            }
            return;
        }
        while (current && pts-lead<time) {
            if (len<=0) {
                DWORD bytes{};
                check_hresult(current->GetTotalLength(&bytes));
                len=pass?1024*sec/std::max(1u,frequency):bytes*sec/bytesPerSecond;
            }
            if (pts>=lead-5) film.packet(current.get(),std::max<Tick>(0,pts-lead),len);
            next();
        }
    }
};
void animated(const Clip& original,const Options& o,Export& job) {
    Video source(original.file);
    auto& settings=*job.gif;
    const Tick begin=std::max<Tick>(0,job.begin),end=std::min(source.total,job.end);
    if(end-begin<150*ms || !source.next())fail(tr(L"请选择一段至少为 0.2 秒的视频。"));
    fs::create_directories(o.folder);
    ensureSpace(o.folder,64ull*1024*1024);
    Clip result;
    result.gif=true;
    result.fps=settings.fps;
    result.duration=end-begin;
    auto canvas=job.project?job.project->edits.backdrop.output(source.size):source.size;
    result.size=fit(canvas,settings.maxSide,false);
    result.file=derivedName(o,original.file,L"_动图",L".gif");
    auto temp=pendingName(result.file);
    HANDLE reservation=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(reservation==INVALID_HANDLE_VALUE)fail(tr(L"GIF 无法写入，请选择其他文件夹。"));
    CloseHandle(reservation);
    Finally clean([&]{DeleteFileW(temp.c_str());});
    GifWriter writer(temp,result.size,settings.loop);
    auto epoch=source.pts;
    if(begin>sec) {
        if(source.seek(begin)) {
            if(!source.next())fail(tr(L"无法定位所选片段。"));
        }
    }
    std::unique_ptr<CaptureGraph> graph;
    Image image;
    com_ptr<IMFSample> candidate;
    FrameFormat format=source.layout;
    const int n=int(std::max<Tick>(1,(result.duration*settings.fps+sec/2)/sec));
    const Tick ticks=(result.duration+5*ms)/(10*ms);
    auto centiseconds=[&](int i){return (ticks*i+n/2)/n;};
    auto active=[&]{
        while(job.paused && !job.cancel)Sleep(50);
        return !job.cancel;
    };
    for(int i=0;i<n && active();++i) {
        Tick t=begin+(result.duration/n)*i+(result.duration%n)*i/n;
        // Hold only the most recent sample at or before this output time.
        // Do not decode beyond a trim boundary into the animation.
        while(source.current && source.pts-epoch<end && (source.pts-epoch<=t+ms/10 || !image) && active()) {
            candidate=source.current;
            format=source.layout;
            if(!source.next() || source.pts-epoch>t+ms/10)break;
        }
        if(!active())return;
        if(candidate) {image=format.image(candidate.get());candidate=nullptr;}
        if(!image)fail(tr(L"没有可用来导出 GIF 的画面。"));
        auto view=job.project?viewAt(*job.project,t):FocusFrame{};
        int delay=int(centiseconds(i+1)-centiseconds(i));
        if(view.active()){
            if(!graph)graph=std::make_unique<CaptureGraph>(source.size,canvas);
            graph->upload(image);graph->apply(view);
            auto edited=graph->pixels();
            writer.add(edited,delay);
        } else writer.add(image,delay);
        if(i%80==0)ensureSpace(o.folder,32ull*1024*1024);
        job.rendered=t-begin;job.progress=std::min(99,int((i+1)*100ll/n));
    }
    if(job.cancel)return;
    writer.finish();result.frames=n;
    Dims size;
    if(!readPng(temp,240,&size) || size.w!=result.size.w || size.h!=result.size.h)
        fail(tr(L"GIF 文件校验失败。"));
    if(job.cancel)return;
    if(!MoveFileExW(temp.c_str(),result.file.c_str(),MOVEFILE_WRITE_THROUGH))fail(tr(L"GIF 保存失败。"));
    job.result=result;job.progress=100;
}
void process(const Clip& original, Options o, Export& job) {
    Video src(original.file);
    const Tick from=job.trim?std::clamp<Tick>(job.begin,0,src.total):0;
    const Tick until=job.trim?std::clamp<Tick>(job.end,0,src.total):src.total;
    if(job.trim && (job.interpolate || until-from<150*ms))fail(tr(L"请至少保留 0.2 秒的内容。"));
    const bool mute=job.trim && job.mute;
    std::unique_ptr<Sound> audio;
    if (src.hasAudio && !mute)audio=std::make_unique<Sound>(original.file,from,job.trim?until:0);
    if (original.hasAudio && !mute && !audio) fail(tr(L"原片的音轨无法读取，已取消导出。"));
    if (!src.next()) fail(tr(L"此视频里没有可用画面。"));
    // The first timestamp can include a composition offset. Seek to a
    // keyframe before the cut, retaining the picture visible at that instant.
    const Tick epoch=src.pts+from;
    bool pending=false;
    Image trimmed;
    if(job.trim){
        if(from>sec && src.seek(from-250*ms) && !src.next())fail(tr(L"未找到剪辑起点。"));
        do {
            if(job.cancel)return;
            if(src.pts>epoch+ms/10 && trimmed){pending=true;break;}
            trimmed=src.image(std::move(trimmed));
        }while(src.next());
        src.total=until-from;
    }
    if(job.interpolate && !higherRate(src.rate,o.smoothFps))
        fail(tr(L"目标帧率需要高于原视频，且在 24 到 240 帧/秒之间。"));
    o.fps=job.interpolate?o.smoothFps:std::clamp(src.rate>0?int(std::lround(src.rate)):30,1,240);
    // Derive every timestamp from its absolute output index. Accumulating
    // rounded frame durations causes drift at rates such as 144 and 165.
    const auto timeline=[fps=o.fps](int frame){return Tick(frame)*sec/fps;};
    const auto frameCount=[fps=o.fps](Tick duration){return std::max<Tick>(1,(duration*fps+sec/2)/sec);};
    const Tick snap=std::min<Tick>(ms/2,sec/o.fps/32);
    const Tick totalFrames=frameCount(src.total);
    o.maxSide=0; o.quality=std::max(1,o.quality);
    o.mic=false; o.loopback=bool(audio);
    fs::create_directories(o.folder);
    ensureSpace(o.folder,128ull*1024*1024);
    Clip result;
    result.original=original.file;
    result.edited=bool(job.project);result.fps=o.fps;
    result.size=job.project?job.project->edits.backdrop.output(src.size):src.size;
    wstring suffix=job.trim?L"_剪辑":result.edited?L"_镜头":L"";
    if(job.interpolate)suffix+=L"_"+to_wstring(o.fps)+L"帧";
    result.file=derivedName(o,original.file,suffix);
    auto part=pendingName(result.file);
    HANDLE reserve=CreateFileW(part.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (reserve==INVALID_HANDLE_VALUE) fail(tr(L"保存文件夹不可写，请更改保存位置。"));
    CloseHandle(reserve);
    Finally cleanup([&]{DeleteFileW(part.c_str());});
    if (job.cancel) return;
    // Keep the machine awake while busy, allow the display to turn off, and
    // release the request when the user pauses the export.
    SetThreadExecutionState(ES_CONTINUOUS|ES_SYSTEM_REQUIRED);
    Finally letSleep([]{SetThreadExecutionState(ES_CONTINUOUS);});
    auto running=[&] {
        if (job.paused && !job.cancel) {
            SetThreadExecutionState(ES_CONTINUOUS);
            while (job.paused && !job.cancel) Sleep(65);
            SetThreadExecutionState(ES_CONTINUOUS|ES_SYSTEM_REQUIRED);
        }
        return !job.cancel;
    };
    if (!running()) return;
    CaptureGraph graph(src.size,result.size);
    std::unique_ptr<Flow> motion;
    Image spare;
    if(job.interpolate) {
        motion=std::make_unique<Flow>(graph,&o,&job);
        result.interpolation=job.activeEngine;
        if (result.interpolation==3) result.warning=tr(L"已改用内置补帧。")+job.fallback;
        motion->push(src.image());
        motion->render(1);
    } else {spare=job.trim?std::move(trimmed):src.image();graph.upload(spare);}
    auto composite=[&](Tick time) {
        if(job.project)graph.apply(viewAt(*job.project,time));
    };
    composite(0);
    Movie film(part,o,graph,result,audio?audio->pass.get():nullptr,true);
    int count=1;
    Tick previous=0, lastDuration=src.len;
    auto send=[&](float ratio) {
        const Tick ts=timeline(count);
        if (motion->render(ratio)) job.inserted++;
        composite(ts);
        film.video(graph,ts,timeline(count+1)-ts);
        if (audio) audio->through(timeline(count+1),film);
        if (count%120==0) ensureSpace(o.folder,64ull*1024*1024);
        job.rendered=ts;
        job.progress=std::min(99,int(ts*100/src.total));
        count++;
    };
    Image future;
    Tick prevGap=0;
    while (running() && (pending || future || src.next())) {
        pending=false;
        const Tick now=src.pts-epoch;
        if (now<=previous) {future={};continue;}
        if (job.trim && now>=src.total)break;
        if (now>src.total+sec) fail(tr(L"视频时间戳无效，已停止导出。"));
        if(!job.interpolate) {
            // Editing alone keeps variable presentation times and never needs
            // a motion engine. Reuse the decoder and audio passthrough.
            if(now>=src.total)break;
            spare=src.image(std::move(spare));graph.upload(spare);composite(now);
            Tick length=std::max<Tick>(1,std::min(src.len>0?src.len:sec/o.fps,src.total-now));
            film.video(graph,now,length);
            if(audio)audio->through(now+length,film);
            if(++count%120==0)ensureSpace(o.folder,64ull*1024*1024);
            job.rendered=now;job.progress=std::min(99,int(now*100/src.total));
            previous=now;lastDuration=length;
            continue;
        }
        // Ping-pong two decoded pixel buffers. A look-ahead can use the old
        // buffer as soon as push has finished tracking the current pair.
        if(future){spare=motion->push(std::move(future),true);future={};}
        else spare=motion->push(src.image(std::move(spare)));
        if (motion->cut()) job.cuts++;
        const Tick gap=now-previous;
        const Tick duration=src.len;
        if(motion->turning() && running() && src.next()) {
            future=src.image(std::move(spare));
            motion->anticipate(future,prevGap,gap,(src.pts-epoch)-now);
        }
        while (running() && timeline(count)<now-500 && count<totalFrames) {
            Tick delta=timeline(count)-previous;
            float phase=gap>250*ms || delta<=snap?0.f:std::clamp(float(delta)/gap,0.f,1.f);
            send(phase);
        }
        previous=now;lastDuration=duration;prevGap=gap;
    }
    // Hold the very last real image, never stretch or accelerate the recording.
    if (lastDuration<=0) lastDuration=src.rate>0?Tick(sec/src.rate):sec/30;
    Tick end=std::min(src.total,previous+lastDuration);
    if (abs(src.total-end)>80*ms) end=src.total;
    while (job.interpolate && running() && count<frameCount(end)) send(1.f);
    if (!running()) return;
    if (audio) audio->through(src.total,film);
    film.close();
    if (job.cancel) return;
    result.frames=count; result.duration=job.interpolate?timeline(count):end;
    result.turnPairs=job.turns;result.localFrames=job.localFrames;
    Clip verified{};
    auto thumb=readVideo(part,0,256,&verified);
    if (!thumb || verified.codec!=result.codec || (job.interpolate && abs(verified.fps-o.fps)>.1) || verified.hasAudio!=bool(audio) ||
        abs(verified.duration-src.total)>std::max<Tick>(150*ms,src.total/1000))
        fail(tr(L"成片校验未通过，已保留原视频。"));
    if (job.cancel) return;
    require(MoveFileExW(part.c_str(),result.file.c_str(),MOVEFILE_WRITE_THROUGH)?S_OK:HRESULT_FROM_WIN32(GetLastError()),
            tr(L"保存失败，请检查磁盘空间。"));
    result.duration=verified.duration;result.fps=verified.fps;
    if(job.trim)trimProject(original,from,result);
    job.result=result;
    job.progress=100;
}
} // namespace
Image readVideo(const fs::path& path,Tick when,int cap,Clip* info) {
    Video src(path,true);
    if(!src.next())fail(tr(L"视频中没有可读取的画面。"));
    Tick offset=src.pts;
    if(when>0 && src.total>0)when=std::min(when,std::max<Tick>(0,src.total-1));
    if(when>0 && src.seek(std::max<Tick>(0,when-125*ms))) {
        if(!src.next())fail(tr(L"无法定位所选画面。"));
    }
    // Keep the picture at or immediately before the requested timestamp.
    auto last=src.current;
    auto layout=src.layout;
    int limit=std::clamp(int(std::min(720.,std::ceil(2.5*src.rate))),360,720);
    for(int i=0;i<limit;i++) {
        if(i && src.pts-offset>when+ms/10)break;
        last=src.current;layout=src.layout;
        if(src.pts-offset+ms/10>=when || !src.next())break;
    }
    if(info){
        info->file=path;info->size=layout.visible();info->duration=src.total;
        info->fps=src.rate;info->png=false;info->hasAudio=src.hasAudio;
        info->codec=src.codec;
    }
    return layout.image(last.get(),cap);
}
// The wallpaper has its own clock, tied to recorded (pause-free) media time.
// Media Foundation selects only the video stream. Never open an audio sink.
// Keep one decoded image and one pending sample, including on long recordings.
struct BackdropSource::State {
    fs::path path;
    int style{},cap{};
    Image image;
    std::unique_ptr<Video> movie;
    Tick epoch{},last{-1};
    State(const Backdrop& b,int limit):path(b.file),style(b.style),cap(limit) {
        if(!mediaAvailable(b))fail(tr(L"背景素材已移动或缺失，请重新选择图片或视频。"));
        if(style==3) {
            image=readPng(path,cap);
            // WIC returns premultiplied bytes. Flatten transparent areas onto
            // the exact same charcoal matte as the export shader.
            for(size_t i=0;i<image.bgra.size();i+=4) {
                int a=255-image.bgra[i+3];
                if(!a)continue;
                image.bgra[i]+=BYTE((17*a+127)/255);image.bgra[i+1]+=BYTE((12*a+127)/255);
                image.bgra[i+2]+=BYTE((9*a+127)/255);image.bgra[i+3]=255;
            }
        } else {
            movie=std::make_unique<Video>(path);
            if(!movie->next())fail(tr(L"背景视频没有画面。"));
            epoch=movie->pts;
        }
    }
    bool advance(Tick time) {
        if(!movie)return false;
        auto& v=*movie;
        auto t=std::max<Tick>(0,time)%v.total;
        if(last==t)return false;
        if(t<last || t-last>sec) {
            if(!v.seek(t))fail(tr(L"无法定位背景视频。"));
            if(!v.next())fail(tr(L"无法定位背景视频的帧。"));
            last=-1;
        }
        FrameFormat format=v.layout;
        com_ptr<IMFSample> chosen;
        unsigned guard=0;
        while(v.current && (v.pts-epoch<=t+ms/10 || (last<0 && !chosen))) {
            if(++guard>4096)fail(tr(L"背景视频的时间戳异常。"));
            chosen=v.current;
            format=v.layout;
            if(!v.next())break;
        }
        last=t;
        if(!chosen)return false;
        image=sampleBgra(chosen.get(),format.buffer,format.stride,cap,format.crop,std::move(image));
        if(!image)fail(tr(L"背景视频尺寸无效。"));
        return true;
    }
};
BackdropSource::BackdropSource()=default;
BackdropSource::~BackdropSource()=default;
void BackdropSource::reset(){data.reset();}
const Image* BackdropSource::frame(const Backdrop& b,Tick t,int cap) {
    if(!b.external()){reset();return nullptr;}
    try {
        bool fresh=!data || data->path!=b.file || data->style!=b.style || data->cap!=cap;
        if(fresh)data=std::make_unique<State>(b,cap);
        bool update=data->advance(t+b.offset);
        return (update || fresh)?&data->image:nullptr;
    } catch (...) {
        reset();
        fail(tr(L"读取背景失败。")+describe());
    }
}
void playPreview(const fs::path& file,Tick start,std::atomic<bool>& stop,std::function<void(Image&&,Tick)> display) {
    Video src(file);
    if(stop || !src.next())return;
    const Tick epoch=src.pts;
    if(start>sec) {
        if(src.seek(start)) {
            if(!src.next())return;
        }
    }
    Tick begun=0,last=-sec;
    do {
        if(stop)return;
        Tick t=std::max<Tick>(0,src.pts-epoch);
        if(t+10*ms<start || t-last<31*ms || t>src.total)continue;
        if(!begun)begun=clockNow()-t;
        Tick delay=begun+t-clockNow();
        if(delay< -105*ms) continue;
        auto frame=src.layout.image(src.current.get(),1120);
        while(!stop && (delay=begun+t-clockNow())>ms)Sleep(DWORD(std::min<Tick>(delay/ms,10)));
        if(!stop)display(std::move(frame),t);
        last=t;
    } while(!stop && src.next());
}
void renderStill(const Clip& clip,const Project& project,Tick at,const fs::path& out) {
    auto image=readVideo(clip.file,at,4096);
    Dims input{image.w,image.h};
    CaptureGraph graph(input,project.edits.backdrop.output(input));
    graph.upload(image);
    auto style=viewAt(project,at);
    graph.apply(style);
    savePng(out,graph.pixels());
}
void smoothVideo(const Clip& in,const Options& o,Export& job) {
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        Finally clean([]{winrt::uninit_apartment();});
        if(job.gif)animated(in,o,job);else process(in,o,job);
    } catch (...) { if(!job.cancel) job.error=describe(); }
}
} // namespace qf
