#include "media.hpp"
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
        auto a=attributes();
        if (stream==videoStream) check_hresult(a->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE));
        check_hresult(MFCreateSourceReaderFromURL(path.c_str(),a.get(),reader.put()));
        check_hresult(reader->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS),FALSE));
        check_hresult(reader->SetStreamSelection(index,TRUE));
    }
    bool next() {
        current=nullptr;
        while (!ended) {
            DWORD flags{};
            check_hresult(reader->ReadSample(index,0,nullptr,&flags,&pts,current.put()));
            if (flags&MF_SOURCE_READERF_ERROR) fail(L"解码失败，视频可能不完整。");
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
    explicit Video(const fs::path& path) :Reader(path,videoStream) {
        auto type=typeOf(MFMediaType_Video,MFVideoFormat_RGB32);
        require(reader->SetCurrentMediaType(index,nullptr,type.get()),L"无法解码这个视频，请选择普通 H.264 MP4 文件。");
        com_ptr<IMFMediaType> format;
        check_hresult(reader->GetCurrentMediaType(index,format.put()));
        UINT w{},h{},n{},d{};
        check_hresult(MFGetAttributeSize(format.get(),MF_MT_FRAME_SIZE,&w,&h));
        if (w<32 || h<32 || w>4096 || h>4096 || (w&1) || (h&1) || uint64_t(w)*h>4096ull*2160)
            fail(L"暂不支持此画面尺寸。请使用宽和高为偶数、最大 4K 的视频。");
        layout=displayLayout(format.get());
        size=layout.visible();
        if (SUCCEEDED(MFGetAttributeRatio(format.get(),MF_MT_FRAME_RATE,&n,&d)) && d) rate=double(n)/d;
        UINT32 rot=MFGetAttributeUINT32(format.get(),MF_MT_VIDEO_ROTATION,0);
        if (rot) fail(L"请先将视频旋转到正确方向再补帧。");
        PROPVARIANT duration{};
        check_hresult(reader->GetPresentationAttribute(DWORD(MF_SOURCE_READER_MEDIASOURCE),MF_PD_DURATION,&duration));
        total=duration.hVal.QuadPart;
        PropVariantClear(&duration);
        if (total<sec/60 || total>72*3600*sec) fail(L"视频时长无效。");
    }
    Image image() {
        if (changed) {
            com_ptr<IMFMediaType> format;
            check_hresult(reader->GetCurrentMediaType(index,format.put()));
            layout=displayLayout(format.get(),size);
            if (layout.visible().w!=size.w || layout.visible().h!=size.h)
                fail(L"视频的有效画面尺寸改变了，无法继续补帧。");
            changed=false;
        }
        return layout.image(current.get());
    }
};
struct Sound : Reader {
    com_ptr<IMFMediaType> pass;
    UINT bytesPerSecond{},frequency{};
    Tick lead{};
    explicit Sound(const fs::path& path):Reader(path,audioStream) {
        com_ptr<IMFMediaType> format;
        check_hresult(reader->GetNativeMediaType(index,0,format.put()));
        GUID codec{};
        check_hresult(format->GetGUID(MF_MT_SUBTYPE,&codec));
        if (codec==MFAudioFormat_AAC) {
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
            require(reader->SetCurrentMediaType(index,nullptr,pcm.get()),L"音轨格式不支持转换，请使用带 AAC 音轨的 MP4。");
        }
        next();
        if (pass && current && pts==0) lead=AudioLead{}.read(path,frequency);
    }
    void through(Tick time,Movie& film) {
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
Tick timeline(int frame) { return Tick(frame)*sec/60; }
void process(const Clip& original, Options o, Export& job) {
    Video src(original.file);
    std::unique_ptr<Sound> audio;
    com_ptr<IMFMediaType> soundType;
    if (SUCCEEDED(src.reader->GetNativeMediaType(audioStream,0,soundType.put())))
        audio=std::make_unique<Sound>(original.file);
    if (original.hasAudio && !audio) fail(L"原片的音轨无法读取，已取消补帧。");
    if (!src.next()) fail(L"此视频里没有可用画面。");
    o.fps=60; o.maxSide=0; o.quality=std::max(1,o.quality);
    o.mic=false; o.loopback=bool(audio);
    fs::create_directories(o.folder);
    ensureSpace(o.folder,128ull*1024*1024);
    Clip result;
    result.original=original.file;
    result.size=src.size; result.fps=60.;
    auto name=newName(o.folder,false);
    fs::path part;
    for (int i=0;;i++) {
        wstring base=name.stem().wstring()+L"_60帧"+(i?L"_"+to_wstring(i):L"");
        result.file=o.folder/(base+L".mp4");
        part=o.folder/(L"."+base+L".partial.mp4");
        if (!fs::exists(result.file) && !fs::exists(part)) break;
    }
    HANDLE reserve=CreateFileW(part.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (reserve==INVALID_HANDLE_VALUE) fail(L"保存文件夹不可写，请更改保存位置。");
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
    CaptureGraph graph(src.size);
    Flow motion(graph);
    motion.push(src.image());
    motion.render(1);
    Movie film(part,o,graph,result,audio?audio->pass.get():nullptr);
    int count=1;
    // Some H.264 decoders expose a composition offset (e.g. two B-frames)
    // as the timestamp of the first visible sample. Place that sample at zero.
    const Tick epoch=src.pts;
    Tick previous=0, lastDuration=src.len;
    auto send=[&](float ratio) {
        const Tick ts=timeline(count);
        if (motion.render(ratio)) job.inserted++;
        film.video(graph,ts,timeline(count+1)-ts);
        if (audio) audio->through(timeline(count+1),film);
        if (count%120==0) ensureSpace(o.folder,64ull*1024*1024);
        job.rendered=ts;
        job.progress=std::min(99,int(ts*100/src.total));
        count++;
    };
    while (running() && src.next()) {
        const Tick now=src.pts-epoch;
        if (now<=previous) continue;
        if (now>src.total+sec) fail(L"视频时间戳无效，已停止导出。");
        motion.push(src.image());
        if (motion.cut()) job.cuts++;
        const Tick gap=now-previous;
        while (running() && timeline(count)<now-500 && timeline(count)<src.total-500) {
            Tick delta=timeline(count)-previous;
            float phase=gap>250*ms || delta<=ms/2?0.f:std::clamp(float(delta)/gap,0.f,1.f);
            send(phase);
        }
        previous=now; lastDuration=src.len;
    }
    // Hold the very last real image, never stretch or accelerate the recording.
    if (lastDuration<=0) lastDuration=src.rate>0?Tick(sec/src.rate):sec/30;
    Tick end=std::min(src.total,previous+lastDuration);
    if (abs(src.total-end)>80*ms) end=src.total;
    while (running() && timeline(count)<end-sec/120) send(1.f);
    if (!running()) return;
    if (audio) audio->through(src.total,film);
    film.close();
    if (job.cancel) return;
    result.frames=count; result.duration=timeline(count);
    Clip verified{};
    auto thumb=readVideo(part,0,256,&verified);
    if (!thumb || abs(verified.fps-60.)>.1 || verified.hasAudio!=bool(audio) ||
        abs(verified.duration-src.total)>std::max<Tick>(150*ms,src.total/1000))
        fail(L"成片校验未通过，已保留原视频。");
    if (job.cancel) return;
    require(MoveFileExW(part.c_str(),result.file.c_str(),MOVEFILE_WRITE_THROUGH)?S_OK:HRESULT_FROM_WIN32(GetLastError()),
            L"保存失败，请检查磁盘空间。");
    result.duration=verified.duration;
    job.result=result;
    job.progress=100;
}
} // namespace
void smoothVideo(const Clip& in,const Options& o,Export& job) {
    try {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        Finally clean([]{winrt::uninit_apartment();});
        process(in,o,job);
    } catch (...) { if(!job.cancel) job.error=describe(); }
}
} // namespace qf

