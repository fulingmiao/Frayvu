// SPDX-License-Identifier: LGPL-2.1-or-later
// Built and distributed separately from WinkNya. Only the public C interface
// in api.hpp is visible to the recorder. No child process or system codec pack.
#include "api.hpp"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <new>
#include <utility>
#include <cstdio>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

namespace frmedia {
constexpr AVRational clockBase{1,10000000};
static void check(int r) { if(r<0)throw r; }
static void need(bool ok,int error=AVERROR(EINVAL)) { if(!ok)throw error; }
template<typename T> static T* allocated(T* p) {need(p!=nullptr,AVERROR(ENOMEM));return p;}
template<typename F> static int call(F fn) noexcept {
    try{return fn();}
    catch(int e){return e;}
    catch(const std::bad_alloc&){return AVERROR(ENOMEM);}
    catch(...){return AVERROR_EXTERNAL;}
}
static bool supportedSize(int w,int h) {
    return w>=32 && h>=32 && (w|h)%2==0 && w<=4096 && h<=4096 && int64_t(w)*h<=4096LL*2160;
}

// Bind one local Windows file to each format context. Keep user-supplied
// paths as UTF-16 and never attempt to resolve external media references.
struct File {
    HANDLE h{INVALID_HANDLE_VALUE};
    AVIOContext* io{};
    static int read(void* object,uint8_t* dst,int n) {
        DWORD done{};
        if(!ReadFile(static_cast<File*>(object)->h,dst,n,&done,nullptr))return AVERROR(EIO);
        return done?int(done):AVERROR_EOF;
    }
    static int write(void* object,const uint8_t* src,int n) {
        DWORD done{};
        if(!WriteFile(static_cast<File*>(object)->h,src,n,&done,nullptr) || int(done)!=n)
            return GetLastError()==ERROR_DISK_FULL?AVERROR(ENOSPC):AVERROR(EIO);
        return n;
    }
    static int64_t seek(void* object,int64_t pos,int mode) {
        auto f=static_cast<File*>(object);
        LARGE_INTEGER v{},at{};
        v.QuadPart=pos;
        if(mode&AVSEEK_SIZE)return GetFileSizeEx(f->h,&at)?at.QuadPart:AVERROR(EIO);
        int whence=mode&~AVSEEK_FORCE;
        if(whence<SEEK_SET || whence>SEEK_END)return AVERROR(EINVAL);
        return SetFilePointerEx(f->h,v,&at,whence)?at.QuadPart:AVERROR(EIO);
    }
    void open(const wchar_t* path,bool output){
        h=CreateFileW(path,output?GENERIC_WRITE:GENERIC_READ,FILE_SHARE_READ,nullptr,
                      output?CREATE_ALWAYS:OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        need(h!=INVALID_HANDLE_VALUE,AVERROR(EACCES));
        const int n=128*1024;
        auto buffer=static_cast<uint8_t*>(allocated(av_malloc(n)));
        io=avio_alloc_context(buffer,n,output,this,output?nullptr:read,output?write:nullptr,seek);
        if(!io)av_free(buffer);
        allocated(io);
    }
    ~File(){
        if(io){av_freep(&io->buffer);avio_context_free(&io);}
        if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);
    }
};
struct Packet {
    AVPacket* p{allocated(av_packet_alloc())};
    ~Packet(){av_packet_free(&p);}
};
struct Process {
    AVFrame* frame{allocated(av_frame_alloc())};
    AVCodecContext* ctx{};
    AVStream* stream{};
    ~Process(){av_frame_free(&frame); avcodec_free_context(&ctx);}
};

struct Reader {
    File file;
    Packet packet;
    Process video;
    AVFormatContext* fmt{};
    SwsContext* colors{};
    bool draining{};
    int64_t start{},expected{},nominal{};
    ~Reader(){sws_freeContext(colors);avformat_close_input(&fmt);}
    void open(const wchar_t* path,Info& info){
        file.open(path,false);
        fmt=allocated(avformat_alloc_context());
        fmt->pb=file.io;
        fmt->flags|=AVFMT_FLAG_CUSTOM_IO;
        fmt->max_streams=64;
        fmt->max_index_size=16<<20;
        fmt->io_open=[](AVFormatContext*,AVIOContext**,const char*,int,AVDictionary**){return AVERROR(EACCES);};
        auto mov=av_find_input_format("mov");
        need(mov!=nullptr);
        check(avformat_open_input(&fmt,nullptr,mov,nullptr));
        // The MP4 track headers carry decoder configuration, duration and
        // frame rate. Don't run a second decode just to display a thumbnail.
        int vi=av_find_best_stream(fmt,AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);
        check(vi);
        auto s=video.stream=fmt->streams[vi];
        auto p=s->codecpar;
        need(p->codec_id==AV_CODEC_ID_HEVC || p->codec_id==AV_CODEC_ID_AV1,AVERROR_DECODER_NOT_FOUND);
        need(supportedSize(p->width,p->height));
        const AVCodec* decoder=avcodec_find_decoder(p->codec_id);
        need(decoder!=nullptr,AVERROR_DECODER_NOT_FOUND);
        auto ctx=video.ctx=allocated(avcodec_alloc_context3(decoder));
        check(avcodec_parameters_to_context(ctx,p));
        ctx->thread_count=std::clamp(int(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS))/2,1,8);
        ctx->max_pixels=4096LL*2304;
        ctx->pkt_timebase=s->time_base;
        check(avcodec_open2(ctx,decoder,nullptr));
        info={};
        info.codec=p->codec_id==AV_CODEC_ID_HEVC?HEVC:AV1;
        info.width=p->width;info.height=p->height;
        for(unsigned i=0;i<fmt->nb_streams;i++)if(fmt->streams[i]->codecpar->codec_type==AVMEDIA_TYPE_AUDIO)info.audio=1;
        AVRational rate=s->avg_frame_rate;
        if(rate.num<=0 || rate.den<=0)rate=s->r_frame_rate;
        info.fps=rate.num>0 && rate.den>0?av_q2d(rate):0;
        nominal=int64_t(std::round(1.e7/std::clamp(info.fps,1.,1000.)));
        start=s->start_time==AV_NOPTS_VALUE?0:s->start_time;
        info.duration=s->duration>0?av_rescale_q(s->duration,s->time_base,clockBase):
            av_rescale_q(fmt->duration,AVRational{1,AV_TIME_BASE},clockBase);
        need(info.duration>0 && info.duration<=72LL*3600*clockBase.den,AVERROR_INVALIDDATA);
    }
    int seek(int64_t t){
        need(t>=0 && t<=72LL*3600*clockBase.den);
        auto s=video.stream;
        auto delta=av_rescale_q(t,clockBase,s->time_base);
        need(delta>=0 && start<=INT64_MAX-delta);
        check(av_seek_frame(fmt,s->index,start+delta,AVSEEK_FLAG_BACKWARD));
        avcodec_flush_buffers(video.ctx);av_packet_unref(packet.p);
        draining=false;expected=t;
        return 0;
    }
    int next(uint8_t* dst,int bytes,int64_t& pts,int64_t& duration) {
        auto s=video.stream;
        auto f=video.frame;
        while(true){
            int r=avcodec_receive_frame(video.ctx,f);
            if(r==0)break;
            if(r==AVERROR_EOF)return 0;
            if(r!=AVERROR(EAGAIN) || draining)check(r);
            auto p=packet.p;
            do {
                av_packet_unref(p);
                r=av_read_frame(fmt,p);
            }while(r>=0 && p->stream_index!=s->index);
            if(r==AVERROR_EOF){
                if(file.io->error<0)check(file.io->error);
                draining=true;
                check(avcodec_send_packet(video.ctx,nullptr));
            }else{
                check(r);
                check(avcodec_send_packet(video.ctx,p));av_packet_unref(p);
            }
        }
        const int w=s->codecpar->width,h=s->codecpar->height;
        need(f->width==w && f->height==h && bytes>=w*h*4,AVERROR_INVALIDDATA);
        auto time=f->best_effort_timestamp;
        if(time==AV_NOPTS_VALUE)time=f->pts;
        pts=expected;
        if(time!=AV_NOPTS_VALUE){
            need((start>=0 || time<=INT64_MAX+start) && (start<=0 || time>=INT64_MIN+start),AVERROR_INVALIDDATA);
            pts=av_rescale_q(time-start,s->time_base,clockBase);
        }
        duration=f->duration>0?av_rescale_q(f->duration,s->time_base,clockBase):nominal;
        need(pts>=-clockBase.den*60LL && pts<=72LL*3600*clockBase.den && duration>0 &&
             duration<=72LL*3600*clockBase.den,AVERROR_INVALIDDATA);
        expected=pts+duration;
        colors=sws_getCachedContext(colors,w,h,AVPixelFormat(f->format),w,h,AV_PIX_FMT_BGRA,
                                              SWS_BILINEAR,nullptr,nullptr,nullptr);
        allocated(colors);
        const int* matrix=sws_getCoefficients(f->colorspace==AVCOL_SPC_BT470BG || f->colorspace==AVCOL_SPC_SMPTE170M
                                              ?SWS_CS_ITU601:SWS_CS_ITU709);
        check(sws_setColorspaceDetails(colors,matrix,f->color_range==AVCOL_RANGE_JPEG,matrix,1,0,1<<16,1<<16));
        uint8_t* rgb[4]{dst};int lines[4]{w*4};
        need(sws_scale(colors,f->data,f->linesize,0,h,rgb,lines)==h,AVERROR_INVALIDDATA);
        av_frame_unref(f);
        return 1;
    }
};

struct Writer {
    File file;
    Process video,sound;
    Packet packet;
    AVFormatContext* fmt{};
    bool pcm{},done{};
    int fill{};
    int64_t audioIndex{},lastVideo{-1},lastAudio{-1};
    int64_t nominal{};
    ~Writer(){avformat_free_context(fmt);}
    static void param(AVCodecContext* ctx,const char* name,const char* value){
        check(av_opt_set(ctx->priv_data,name,value,0));
    }
    void picture(const Format& o) {
        const bool hevc=o.codec==HEVC;
        const char* name=o.path==Windows?(hevc?"hevc_mf":"av1_mf"):
                         o.path==NVENC?(hevc?"hevc_nvenc":"av1_nvenc"):(hevc?"libkvazaar":"libaom-av1");
        auto encoder=avcodec_find_encoder_by_name(name);
        need(encoder!=nullptr,AVERROR_ENCODER_NOT_FOUND);
        auto ctx=video.ctx=allocated(avcodec_alloc_context3(encoder));
        auto s=video.stream=allocated(avformat_new_stream(fmt,nullptr));
        ctx->width=o.width;ctx->height=o.height;
        ctx->bit_rate=o.bitrate;
        ctx->time_base=clockBase;
        ctx->framerate={o.fps,1};
        nominal=clockBase.den/o.fps;
        ctx->sample_aspect_ratio={1,1};
        ctx->color_range=AVCOL_RANGE_MPEG;ctx->colorspace=AVCOL_SPC_BT709;
        ctx->color_primaries=AVCOL_PRI_BT709;ctx->color_trc=AVCOL_TRC_BT709;
        ctx->pix_fmt=o.path==Software?AV_PIX_FMT_YUV420P:AV_PIX_FMT_NV12;
        ctx->max_b_frames=0;ctx->gop_size=o.fps*2;
        ctx->flags|=AV_CODEC_FLAG_GLOBAL_HEADER|AV_CODEC_FLAG_FRAME_DURATION;
        int n=std::clamp(int(GetActiveProcessorCount(ALL_PROCESSOR_GROUPS))/2,1,8);
        ctx->thread_count=n;
        if(o.path==NVENC) {
            param(ctx,"preset",o.recording?"p3":"p5");
            param(ctx,"tune","ll");
            param(ctx,"zerolatency","1");
            param(ctx,"rc","vbr");
        }else if(o.path==Windows) {
            param(ctx,"hw_encoding","1");
        }else if(hevc){
            // A closed, low-delay GOP keeps the presentation order and the
            // first timestamp identical to the capture clock on dropped frames.
            char cfg[192]{};
            std::snprintf(cfg,sizeof cfg,"preset=%s,gop=0,threads=%d,owf=1,period=%d",
                          o.recording?"ultrafast":o.quality==2?"veryfast":"superfast",n,ctx->gop_size);
            param(ctx,"kvazaar-params",cfg);
        }else{
            param(ctx,"usage","realtime");
            param(ctx,"cpu-used",o.recording?"8":o.quality==2?"6":"8");
            param(ctx,"lag-in-frames","0");
            param(ctx,"row-mt","1");
            if(o.width>=1280 && n>=4)param(ctx,"tiles",o.width>=2560?"4x1":"2x1");
            ctx->rc_max_rate=ctx->bit_rate;
            ctx->rc_buffer_size=o.bitrate;
        }
        check(avcodec_open2(ctx,encoder,nullptr));
        s->time_base=ctx->time_base;s->avg_frame_rate=ctx->framerate;
        check(avcodec_parameters_from_context(s->codecpar,ctx));
        s->codecpar->codec_tag=hevc?MKTAG('h','v','c','1'):MKTAG('a','v','0','1');
        auto f=video.frame;
        f->width=o.width;f->height=o.height;f->format=ctx->pix_fmt;
        f->colorspace=ctx->colorspace;f->color_range=ctx->color_range;
        f->color_primaries=ctx->color_primaries;f->color_trc=ctx->color_trc;
        check(av_frame_get_buffer(f,32));
    }
    void soundtrack(const Format& o) {
        auto s=sound.stream=allocated(avformat_new_stream(fmt,nullptr));
        if(o.audio==AAC) {
            need(o.rate>=7350 && o.rate<=192000 && o.channels>0 && o.channels<=8 &&
                 o.extraSize>=2 && o.extraSize<=65536 && o.extra);
            auto params=s->codecpar;
            params->codec_type=AVMEDIA_TYPE_AUDIO;params->codec_id=AV_CODEC_ID_AAC;
            params->sample_rate=o.rate;params->frame_size=1024;
            av_channel_layout_default(&params->ch_layout,o.channels);
            params->extradata=static_cast<uint8_t*>(allocated(av_mallocz(o.extraSize+AV_INPUT_BUFFER_PADDING_SIZE)));
            std::memcpy(params->extradata,o.extra,o.extraSize);params->extradata_size=o.extraSize;
            s->time_base={1,o.rate};
            return;
        }
        need(o.audio==PCM);
        pcm=true;
        auto encoder=avcodec_find_encoder(AV_CODEC_ID_AAC);
        need(encoder!=nullptr,AVERROR_ENCODER_NOT_FOUND);
        auto ctx=sound.ctx=allocated(avcodec_alloc_context3(encoder));
        ctx->sample_fmt=AV_SAMPLE_FMT_FLTP;ctx->sample_rate=48000;
        av_channel_layout_default(&ctx->ch_layout,2);
        ctx->bit_rate=160000;
        ctx->time_base={1,48000};
        ctx->flags|=AV_CODEC_FLAG_GLOBAL_HEADER;
        check(avcodec_open2(ctx,encoder,nullptr));
        s->time_base=ctx->time_base;
        check(avcodec_parameters_from_context(s->codecpar,ctx));
        auto f=sound.frame;
        check(av_channel_layout_copy(&f->ch_layout,&ctx->ch_layout));
        f->format=ctx->sample_fmt;f->sample_rate=ctx->sample_rate;
        f->nb_samples=ctx->frame_size;
        need(f->nb_samples>0 && f->nb_samples<=8192);
        check(av_frame_get_buffer(f,0));
    }
    void open(const wchar_t* path,const Format& o) {
        need((o.codec==HEVC || o.codec==AV1) && supportedSize(o.width,o.height) &&
             o.fps>=1 && o.fps<=240 && o.bitrate>=100000 && o.bitrate<=200000000);
        check(avformat_alloc_output_context2(&fmt,nullptr,"mp4",nullptr));
        picture(o);
        if(o.audio!=Silent)soundtrack(o);
        file.open(path,true);
        fmt->pb=file.io;fmt->flags|=AVFMT_FLAG_CUSTOM_IO;
        fmt->max_interleave_delta=1000000;
        check(avformat_write_header(fmt,nullptr));
    }
    void mux(AVPacket* p,AVStream* s,AVRational from) {
        av_packet_rescale_ts(p,from,s->time_base);p->stream_index=s->index;
        check(av_interleaved_write_frame(fmt,p));
        check(file.io->error);
    }
    void encode(Process& process,AVFrame* f) {
        auto ctx=process.ctx;
        check(avcodec_send_frame(ctx,f));
        for(;;){
            auto p=packet.p;
            int r=avcodec_receive_packet(ctx,p);
            if(r==AVERROR_EOF || (r==AVERROR(EAGAIN) && f))return;
            check(r);
            if(process.stream==video.stream && p->duration<=0)
                p->duration=av_rescale_q(nominal,clockBase,ctx->time_base);
            mux(p,process.stream,ctx->time_base);
        }
    }
    void push(const uint8_t* data,int bytes,int64_t pts,int64_t length){
        auto f=video.frame;
        int w=f->width,h=f->height;
        need(!done && data && bytes>=w*h*3/2 && pts>lastVideo && length>0);
        lastVideo=pts;
        check(av_frame_make_writable(f));
        for(int y=0;y<h;++y)std::memcpy(f->data[0]+y*f->linesize[0],data+y*w,w);
        data+=w*h;
        if(f->format==AV_PIX_FMT_NV12){
            for(int y=0;y<h/2;y++)std::memcpy(f->data[1]+y*f->linesize[1],data+y*w,w);
        }else{
            for(int y=0;y<h/2;y++) {
                auto u=f->data[1]+y*f->linesize[1],v=f->data[2]+y*f->linesize[2];
                for(int x=0;x<w/2;x++){u[x]=data[x*2];v[x]=data[x*2+1];}
                data+=w;
            }
        }
        f->pts=av_rescale_q(pts,clockBase,video.ctx->time_base);
        f->duration=av_rescale_q(length,clockBase,video.ctx->time_base);
        encode(video,f);
    }
    void flushPCM(){
        if(!fill)return;
        auto f=sound.frame;
        f->pts=audioIndex;f->nb_samples=fill;
        encode(sound,f);audioIndex+=fill;fill=0;
    }
    void pushAudio(const uint8_t* src,int bytes,int64_t pts,int64_t length) {
        need(!done && src && sound.stream && bytes>0 && length>0 && pts>=0);
        if(!pcm){
            need(pts>lastAudio);
            lastAudio=pts;
            auto p=packet.p;
            check(av_new_packet(p,bytes));
            std::memcpy(p->data,src,bytes);
            p->pts=p->dts=pts;p->duration=length;p->flags=AV_PKT_FLAG_KEY;
            mux(p,sound.stream,clockBase);
            return;
        }
        need(bytes%4==0);
        const int64_t start=av_rescale_q(pts,clockBase,sound.ctx->time_base);
        const int64_t gap=start-(audioIndex+fill);
        need(gap<=60*48000);
        int skip=int(std::min<int64_t>(bytes/4,std::max<int64_t>(0,-gap)));
        // Match discontinuous PCM timestamps, while ignoring sub-sample jitter.
        auto f=sound.frame;
        for(int i=skip-int(std::max<int64_t>(0,gap));i<bytes/4;++i){
            if(!fill)check(av_frame_make_writable(f));
            for(int ch=0;ch<2;ch++) {
                int16_t value{};
                if(i>=0)std::memcpy(&value,src+i*4+ch*2,2);
                reinterpret_cast<float*>(f->data[ch])[fill]=value*(1.f/32768.f);
            }
            if(++fill==sound.ctx->frame_size)flushPCM();
        }
    }
    void finish(){
        need(!done && lastVideo>=0);done=true;
        encode(video,nullptr);
        if(pcm){flushPCM();encode(sound,nullptr);}
        check(av_write_trailer(fmt));avio_flush(file.io);check(file.io->error);
    }
};

static const Api functions{
    [](const wchar_t* path,Info* info,Reader** slot){
        return call([&](){
            auto item=std::make_unique<Reader>();item->open(path,*info);*slot=item.release();return 0;
        });
    },
    [](Reader* r,uint8_t* dst,int bytes,int64_t* pts,int64_t* length){
        return call([&](){return r->next(dst,bytes,*pts,*length);});
    },
    [](Reader* r,int64_t t){return call([&](){return r->seek(t);});},
    [](Reader* r){delete r;},
    [](const wchar_t* path,const Format* fmt,Writer** slot){
        return call([&](){
            auto item=std::make_unique<Writer>();item->open(path,*fmt);*slot=item.release();return 0;
        });
    },
    [](Writer* w,const uint8_t* src,int bytes,int64_t pts,int64_t len){
        return call([&](){w->push(src,bytes,pts,len);return 0;});
    },
    [](Writer* w,const uint8_t* src,int bytes,int64_t pts,int64_t len){
        return call([&](){w->pushAudio(src,bytes,pts,len);return 0;});
    },
    [](Writer* w){return call([&](){w->finish();return 0;});},
    [](Writer* w){delete w;},
    [](int error,char* dst,int len){av_strerror(error,dst,len);}
};
} // namespace frmedia

extern "C" __declspec(dllexport) const frmedia::Api* WinkNyaMedia(uint32_t abi) {
    return abi==frmedia::abi?&frmedia::functions:nullptr;
}
