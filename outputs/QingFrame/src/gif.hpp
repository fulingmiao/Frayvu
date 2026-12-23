#pragma once
#include "base.hpp"
#include <wincodec.h>
namespace qf {
// The Windows GIF encoder streams frames to disk. Each frame receives a
// local adaptive palette so UI text remains readable when windows change.
class GifWriter {
    com_ptr<IWICImagingFactory> factory;
    com_ptr<IWICStream> stream;
    com_ptr<IWICBitmapEncoder> encoder;
    Dims target;
public:
    GifWriter(const fs::path& temp,Dims size,bool repeat):target(size) {
        check_hresult(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.put())));
        check_hresult(factory->CreateStream(stream.put()));
        check_hresult(stream->InitializeFromFilename(temp.c_str(),GENERIC_WRITE));
        check_hresult(factory->CreateEncoder(GUID_ContainerFormatGif,nullptr,encoder.put()));
        check_hresult(encoder->Initialize(stream.get(),WICBitmapEncoderNoCache));
        if(repeat) {
            com_ptr<IWICMetadataQueryWriter> meta;
            check_hresult(encoder->GetMetadataQueryWriter(meta.put()));
            auto write=[&](const wchar_t* path,BYTE* p,ULONG count){
                PROPVARIANT v{};v.vt=VT_VECTOR|VT_UI1;v.caub.cElems=count;v.caub.pElems=p;
                check_hresult(meta->SetMetadataByName(path,&v));
            };
            BYTE tag[]="NETSCAPE2.0",data[]={3,1,0,0,0};
            write(L"/appext/Application",tag,11);
            write(L"/appext/Data",data,5);
        }
    }
    void add(Image& im,int delay) {
        com_ptr<IWICBitmapFrameEncode> frame;
        com_ptr<IPropertyBag2> options;
        check_hresult(encoder->CreateNewFrame(frame.put(),options.put()));
        check_hresult(frame->Initialize(options.get()));
        check_hresult(frame->SetSize(target.w,target.h));
        auto format=GUID_WICPixelFormat8bppIndexed;
        check_hresult(frame->SetPixelFormat(&format));
        if(format!=GUID_WICPixelFormat8bppIndexed)fail(tr(L"系统没有提供可用的 GIF 编码器。"));
        com_ptr<IWICMetadataQueryWriter> meta;
        check_hresult(frame->GetMetadataQueryWriter(meta.put()));
        PROPVARIANT hold{};hold.vt=VT_UI2;hold.uiVal=USHORT(std::clamp(delay,1,65535));
        check_hresult(meta->SetMetadataByName(L"/grctlext/Delay",&hold));
        com_ptr<IWICBitmap> raw;
        check_hresult(factory->CreateBitmapFromMemory(im.w,im.h,GUID_WICPixelFormat32bppBGR,im.w*4,
            UINT(im.bgra.size()),im.bgra.data(),raw.put()));
        com_ptr<IWICBitmapScaler> resized;
        check_hresult(factory->CreateBitmapScaler(resized.put()));
        check_hresult(resized->Initialize(raw.get(),target.w,target.h,WICBitmapInterpolationModeFant));
        com_ptr<IWICBitmap> fitted;
        check_hresult(factory->CreateBitmapFromSource(resized.get(),WICBitmapCacheOnLoad,fitted.put()));
        com_ptr<IWICPalette> palette;
        check_hresult(factory->CreatePalette(palette.put()));
        check_hresult(palette->InitializeFromBitmap(fitted.get(),256,FALSE));
        check_hresult(frame->SetPalette(palette.get()));
        com_ptr<IWICFormatConverter> indexed;
        check_hresult(factory->CreateFormatConverter(indexed.put()));
        check_hresult(indexed->Initialize(fitted.get(),format,WICBitmapDitherTypeNone,palette.get(),0,WICBitmapPaletteTypeCustom));
        check_hresult(frame->WriteSource(indexed.get(),nullptr));
        check_hresult(frame->Commit());
    }
    void finish() {
        check_hresult(encoder->Commit());
        encoder=nullptr;stream=nullptr;
    }
};
} // namespace qf
