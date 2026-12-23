#include "media.hpp"
#include <mftransform.h>
#include <codecapi.h>
#include <evr.h>
namespace qf {
namespace {
com_ptr<IMFMediaType> videoFormat(Dims s,const Options& o,bool output,int codec=0) {
    auto t = typeOf(MFMediaType_Video,!output?MFVideoFormat_NV12:codec==frmedia::HEVC?MFVideoFormat_HEVC:MFVideoFormat_H264);
    check_hresult(MFSetAttributeSize(t.get(),MF_MT_FRAME_SIZE,s.w,s.h));
    check_hresult(MFSetAttributeRatio(t.get(),MF_MT_FRAME_RATE,o.fps,1));
    check_hresult(MFSetAttributeRatio(t.get(),MF_MT_PIXEL_ASPECT_RATIO,1,1));
    check_hresult(t->SetUINT32(MF_MT_INTERLACE_MODE,MFVideoInterlace_Progressive));
    t->SetUINT32(MF_MT_YUV_MATRIX,MFVideoTransferMatrix_BT709);
    t->SetUINT32(MF_MT_TRANSFER_FUNCTION,MFVideoTransFunc_709);
    t->SetUINT32(MF_MT_VIDEO_PRIMARIES,MFVideoPrimaries_BT709);
    t->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE,MFNominalRange_16_235);
    if (output) {
        const auto bits=videoBudget(s,o.fps,o.quality,codec,o.bitrateMbps);
        check_hresult(t->SetUINT32(MF_MT_AVG_BITRATE,UINT32(bits)));
        t->SetUINT32(MF_MT_MPEG2_PROFILE,codec==frmedia::HEVC?UINT32(eAVEncH265VProfile_Main_420_8):UINT32(eAVEncH264VProfile_High));
    } else {
        t->SetUINT32(MF_MT_FIXED_SIZE_SAMPLES,TRUE);
        t->SetUINT32(MF_MT_DEFAULT_STRIDE,s.w);
        t->SetUINT32(MF_MT_SAMPLE_SIZE,s.w*s.h*3/2);
        t->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT,TRUE);
    }
    return t;
}
com_ptr<IMFMediaType> soundFormat(bool output) {
    auto t = typeOf(MFMediaType_Audio,output?MFAudioFormat_AAC:MFAudioFormat_PCM);
    check_hresult(t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16));
    check_hresult(t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,audioRate));
    check_hresult(t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,2));
    check_hresult(t->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,output?20000:audioRate*4));
    if (output) {
        check_hresult(t->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE,0));
        check_hresult(t->SetUINT32(MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION,0x29));
    } else {
        check_hresult(t->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT,4));
        check_hresult(t->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT,TRUE));
    }
    return t;
}
wstring attribute(IMFAttributes* attr, REFGUID id) {
    wchar_t* value{};
    if (FAILED(attr->GetAllocatedString(id,&value,nullptr))) return {};
    wstring result(value); CoTaskMemFree(value);
    return result;
}
}
struct Movie::Impl {
    com_ptr<IMFDXGIDeviceManager> manager;
    com_ptr<IMFVideoSampleAllocatorEx> frames;
    com_ptr<IMFByteStream> file;
    com_ptr<IMFSinkWriter> sink;
    DWORD video{}, sound{};
    bool began{};
    const wchar_t* stage=L"setup";
    const frmedia::Api* api{};
    frmedia::Writer* writer{};
    ~Impl() {
        if(writer)api->release(writer);
        sink = nullptr;
        if (file) file->Close();
        if (frames) frames->UninitializeSampleAllocator();
    }
    com_ptr<IMFSample> makeFrame(CaptureGraph& g) {
        if (!frames) return g.cpuSample();
        com_ptr<IMFSample> sample;
        const auto timeout = clockNow()+3*sec;
        for (;;) {
            auto hr = frames->AllocateSample(sample.put());
            if (hr!=MF_E_SAMPLEALLOCATOR_EMPTY || clockNow()>timeout) {
                require(hr,tr(L"编码器没有及时释放画面。请降低帧率或关闭硬件加速。"));
                break;
            }
            Sleep(2);
        }
        g.gpuSample(sample.get());
        return sample;
    }
    void compressed(const fs::path& path,const Options& o,CaptureGraph& g,Clip& clip,
                    IMFMediaType* pass,bool exporting,int route){
        api=&codecApi();
        auto size=g.size();
        frmedia::Format fmt{};
        fmt.width=size.w;fmt.height=size.h;fmt.fps=o.fps;fmt.codec=clip.codec;
        fmt.quality=o.quality;fmt.recording=!exporting;fmt.path=route;
        fmt.bitrate=videoBudget(size,o.fps,o.quality,clip.codec,o.bitrateMbps);
        fmt.audio=(o.loopback || o.mic)?frmedia::PCM:frmedia::Silent;
        vector<BYTE> extra;
        if(pass){
            // A Media Foundation AAC type starts with the 12-byte HEAACWAVEINFO
            // tail followed by the MPEG-4 AudioSpecificConfig. MP4 needs the latter.
            fmt.audio=frmedia::AAC;
            fmt.rate=MFGetAttributeUINT32(pass,MF_MT_AUDIO_SAMPLES_PER_SECOND,0);
            fmt.channels=MFGetAttributeUINT32(pass,MF_MT_AUDIO_NUM_CHANNELS,0);
            UINT bytes{};
            if(FAILED(pass->GetBlobSize(MF_MT_USER_DATA,&bytes)) || bytes<14 || bytes>65548 ||
               MFGetAttributeUINT32(pass,MF_MT_AAC_PAYLOAD_TYPE,0)!=0)
                fail(tr(L"无法读取 AAC 音频配置，原片已保留。"));
            extra.resize(bytes);
            check_hresult(pass->GetBlob(MF_MT_USER_DATA,extra.data(),bytes,nullptr));
            fmt.extra=extra.data()+12;fmt.extraSize=int(bytes)-12;
        }
        codecCheck(api->output(path.c_str(),&fmt,&writer),wstring(codecName(clip.codec))+L" · "+tr(L"无法启动编码。"));
        video=0;sound=1;
        g.refreshFirstFrame();
        auto first=g.cpuSample();
        write(video,first.get(),0,sec/o.fps);
        began=true;clip.fps=o.fps;clip.hasAudio=fmt.audio!=frmedia::Silent;
        clip.hardware=route!=frmedia::Software;
        clip.encoder=wstring(codecName(clip.codec))+L"  "+(route==frmedia::NVENC?L"NVIDIA NVENC":
            route==frmedia::Windows?L"Windows MFT":clip.codec==frmedia::HEVC?L"Kvazaar":L"libaom");
    }
    void open(const fs::path& path, const Options& o, CaptureGraph& g, Clip& clip, bool gpu, IMFMediaType* pass) {
        auto a = attributes();
        auto raw = videoFormat(g.size(),o,false);
        auto encoded = videoFormat(g.size(),o,true,clip.codec);
        check_hresult(a->SetGUID(MF_TRANSCODE_CONTAINERTYPE,MFTranscodeContainerType_MPEG4));
        check_hresult(a->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS,gpu));
        check_hresult(a->SetUINT32(MF_LOW_LATENCY,TRUE));
        if (gpu) {
            stage=L"DXGI manager";
            UINT token{};
            check_hresult(MFCreateDXGIDeviceManager(&token,manager.put()));
            check_hresult(manager->ResetDevice(g.device(),token));
            check_hresult(a->SetUnknown(MF_SINK_WRITER_D3D_MANAGER,manager.get()));
            stage=L"allocator creation";
            check_hresult(MFCreateVideoSampleAllocatorEx(IID_PPV_ARGS(frames.put())));
            check_hresult(frames->SetDirectXManager(manager.get()));
            auto p = attributes();
            check_hresult(p->SetUINT32(MF_SA_D3D11_USAGE,D3D11_USAGE_DEFAULT));
            check_hresult(p->SetUINT32(MF_SA_D3D11_BINDFLAGS,D3D11_BIND_RENDER_TARGET));
            check_hresult(p->SetUINT32(MF_SA_BUFFERS_PER_SAMPLE,1));
            stage=L"allocator init";
            check_hresult(frames->InitializeSampleAllocatorEx(3,12,p.get(),raw.get()));
            // Test both plane views before committing to the hardware path.
            stage=L"NV12 planes";
            makeFrame(g);
        }
        stage=L"writer";
        require(MFCreateFile(MF_ACCESSMODE_WRITE,MF_OPENMODE_DELETE_IF_EXIST,MF_FILEFLAGS_NONE,path.c_str(),file.put()),
                tr(L"无法创建视频，请检查保存文件夹权限。"));
        check_hresult(MFCreateSinkWriterFromURL(nullptr,file.get(),a.get(),sink.put()));
        check_hresult(sink->AddStream(encoded.get(),&video));
        clip.hasAudio = pass || o.mic || o.loopback;
        clip.fps=o.fps;
        if (clip.hasAudio) {
            auto aac=soundFormat(true);
            check_hresult(sink->AddStream(pass?pass:aac.get(),&sound));
        }
        stage=L"video type";
        require(sink->SetInputMediaType(video,raw.get(),nullptr),tr(L"无法创建视频编码器，请尝试降低帧率或分辨率。"));
        if (clip.hasAudio) {
            auto pcm=soundFormat(false);
            require(sink->SetInputMediaType(sound,pass?pass:pcm.get(),nullptr),tr(L"无法创建 AAC 音频编码器。"));
        }
        clip.hardware = false;
        clip.encoder = gpu ? L"Direct3D 11" : L"Windows H.264  "+clip.encoder;
        if (auto ext = sink.try_as<IMFSinkWriterEx>()) {
            for (DWORD i=0;i<8;i++) {
                GUID cat{};
                com_ptr<IMFTransform> tr;
                if (FAILED(ext->GetTransformForStream(video,i,&cat,tr.put()))) break;
                if (cat != MFT_CATEGORY_VIDEO_ENCODER) continue;
                com_ptr<IMFAttributes> attrs;
                if (SUCCEEDED(tr->GetAttributes(attrs.put()))) {
                    auto name = attribute(attrs.get(),MFT_FRIENDLY_NAME_Attribute);
                    if (!name.empty()) clip.encoder = name;
                    clip.hardware = !attribute(attrs.get(),MFT_ENUM_HARDWARE_URL_Attribute).empty();
                }
                if (auto settings = tr.try_as<ICodecAPI>()) {
                    VARIANT v{}; v.vt=VT_UI4; v.ulVal=0;
                    settings->SetValue(&CODECAPI_AVEncMPVDefaultBPictureCount,&v);
                    v.ulVal=o.fps*2;
                    settings->SetValue(&CODECAPI_AVEncMPVGOPSize,&v);
                }
            }
        }
        stage=L"begin";
        check_hresult(sink->BeginWriting());
        began=true;
        // Write the first frame here. A codec that rejects D3D surfaces gets a clean retry.
        stage=L"first frame";
        g.refreshFirstFrame();
        auto first = makeFrame(g);
        write(video,first.get(),0,sec/o.fps);
    }
    void write(DWORD stream, IMFSample* sample, Tick t, Tick duration) {
        if(writer){
            com_ptr<IMFMediaBuffer> buffer;
            check_hresult(sample->ConvertToContiguousBuffer(buffer.put()));
            BYTE* bytes{};DWORD n{};
            check_hresult(buffer->Lock(&bytes,nullptr,&n));
            Finally unlock([&]{buffer->Unlock();});
            if(n>INT_MAX)fail(tr(L"单帧数据过大。"));
            auto fn=stream==video?api->video:api->sound;
            codecCheck(fn(writer,bytes,int(n),t,duration),stream==video?tr(L"视频编码失败。"):tr(L"音轨写入失败。"));
            return;
        }
        check_hresult(sample->SetSampleTime(t));
        check_hresult(sample->SetSampleDuration(duration));
        require(sink->WriteSample(stream,sample),tr(L"写入录制内容失败，请检查磁盘空间或切换编码模式。"));
    }
};

Movie::Movie(const fs::path& file, const Options& o, CaptureGraph& g, Clip& result, IMFMediaType* pass,bool exporting) {
    result.codec=exporting?o.exportCodec:o.recordCodec;
    if(result.codec==frmedia::HEVC && o.gpu && systemEncoder(result.codec)){
        // Let a Windows hardware transform consume D3D11 planes directly.
        // If this sink cannot mux HEVC, fall back before recording starts.
        try{
            data=std::make_unique<Impl>();
            data->open(file,o,g,result,true,pass);
            return;
        }catch(...){
            data.reset();
        }
    }
    if(result.codec==frmedia::HEVC || result.codec==frmedia::AV1) {
        // Retry only before handing control to the capture clock. Keep the
        // requested format on fallback. Never restart or truncate a live file.
        for(int route:{frmedia::NVENC,frmedia::Windows,frmedia::Software}){
            if(!o.gpu && route!=frmedia::Software)continue;
            if(route==frmedia::Windows && !systemEncoder(result.codec))continue;
            try{
                data=std::make_unique<Impl>();
                data->compressed(file,o,g,result,pass,exporting,route);
                return;
            }catch(...){
                data.reset();
                if(route==frmedia::Software)throw;
            }
        }
    }
    result.codec=frmedia::H264;
    if (o.gpu) {
        try {
            data = std::make_unique<Impl>();
            data->open(file,o,g,result,true,pass);
            return;
        } catch (...) {
#ifdef QF_TEST
            result.encoder = result.encoder+L" fallback " + (data ? wstring(data->stage) : L"") + L" "+describe();
#endif
            data.reset();
        }
    }
    data = std::make_unique<Impl>();
    data->open(file,o,g,result,false,pass);
}
Movie::~Movie() = default;
void Movie::video(CaptureGraph& g,Tick t,Tick len) {
    auto sample = data->makeFrame(g);
    data->write(data->video,sample.get(),t,len);
}
void Movie::audio(const AudioBlock& block,Tick t) {
    if(data->writer){
        codecCheck(data->api->sound(data->writer,reinterpret_cast<const BYTE*>(block.data()),
                   int(sizeof block),t,10*ms),tr(L"写入录制音轨失败。"));
        return;
    }
    auto sample=makeSample(DWORD(sizeof block),block.data());
    data->write(data->sound,sample.get(),t,10*ms);
}
void Movie::packet(IMFSample* sample,Tick t,Tick len) {
    data->write(data->sound,sample,t,len);
}
void Movie::close() {
    if (!data || !data->began) return;
    data->began=false;
    if(data->writer){
        codecCheck(data->api->finish(data->writer),tr(L"无法完成 MP4 封装，请检查剩余空间。"));
        data.reset();
        return;
    }
    require(data->sink->Finalize(),tr(L"无法封装 MP4。请检查磁盘空间，临时文件已保留。"));
    data.reset();
}
} // namespace qf
