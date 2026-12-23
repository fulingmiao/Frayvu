#pragma once
#include <windows.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <wincodec.h>
#include <winrt/base.h>
#include <algorithm>
#include <cmath>
#include <iterator>

// Both programs embed the same artwork. Only the UI render target owns a
// decoded copy, never the capture, interpolation, whiteboard or export devices.
namespace winknya::art {
class Portrait {
    winrt::com_ptr<ID2D1BitmapBrush> image;
    UINT pixels{};
    D2D1_SIZE_F extent{};

    // Scale once at the current physical resolution so the eye and fingers
    // stay sharp at 100% too. A missing decoration must not block the controls.
    void load(ID2D1RenderTarget* target,UINT requested) noexcept {
        using winrt::com_ptr;
        image=nullptr;
        pixels=requested;
        auto module=GetModuleHandleW(nullptr);
        auto res=FindResourceW(module,MAKEINTRESOURCEW(102),RT_RCDATA);
        if(!res)return;
        auto handle=LoadResource(module,res);
        auto bytes=handle?static_cast<BYTE*>(LockResource(handle)):nullptr;
        auto length=SizeofResource(module,res);
        if(!bytes || !length)return;
        com_ptr<IWICImagingFactory> factory;
        com_ptr<IWICStream> stream;
        com_ptr<IWICBitmapDecoder> decoder;
        com_ptr<IWICBitmapFrameDecode> frame;
        UINT w{},h{};
        if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.put()))) ||
           FAILED(factory->CreateStream(stream.put())) ||
           FAILED(stream->InitializeFromMemory(bytes,length)) ||
           FAILED(factory->CreateDecoder(GUID_ContainerFormatJpeg,&GUID_VendorMicrosoft,decoder.put())) ||
           FAILED(decoder->Initialize(stream.get(),WICDecodeMetadataCacheOnLoad)) ||
           FAILED(decoder->GetFrame(0,frame.put())) || FAILED(frame->GetSize(&w,&h)) || !w || !h)return;

        const UINT width=std::min(requested,w);
        const UINT height=UINT(std::lround(double(width)*h/w));
        com_ptr<IWICBitmapScaler> scaler;
        com_ptr<IWICBitmapSource> converted;
        com_ptr<ID2D1Bitmap> bitmap;
        const auto props=D2D1::BitmapProperties(
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
        if(FAILED(factory->CreateBitmapScaler(scaler.put())) ||
           FAILED(scaler->Initialize(frame.get(),width,height,WICBitmapInterpolationModeFant)) ||
           FAILED(WICConvertBitmapSource(GUID_WICPixelFormat32bppPBGRA,scaler.get(),converted.put())) ||
           FAILED(target->CreateBitmapFromWicBitmap(converted.get(),&props,bitmap.put())) ||
           FAILED(target->CreateBitmapBrush(bitmap.get(),image.put())))return;
        extent=bitmap->GetSize();
    }
public:
    // Cover the right edge without stretching. Keep the original framing
    // gesture centered vertically and the label area opaque on both themes.
    bool draw(ID2D1RenderTarget* target,D2D1_RECT_F box,float radius,float span,
              UINT base,UINT mist,bool dark,bool blend=true) {
        using namespace D2D1;
        D2D1_MATRIX_3X2_F matrix;
        float dpi,dpiY;
        target->GetTransform(&matrix);
        target->GetDpi(&dpi,&dpiY);
        const float sx=matrix._11*dpi/96.f,sy=matrix._22*dpiY/96.f;
        if(sx<=0 || sy<=0 || span<=0)return false;
        const UINT size=std::max(1L,std::lround(span*sx));
        if(size!=pixels)load(target,size);
        if(!image)return false;
        const auto shape=RoundedRect(box,radius,radius);
        const float left=box.right-span;
        const float scale=pixels/(sx*extent.width);
        const float height=scale*extent.height;
        const float top=std::min(box.top,std::max(box.bottom-height,(box.top+box.bottom)*.5f-height*.36f));
        // Snap to physical pixels to avoid a second, fractional resampling.
        const float x=std::round(left*sx)/sx,y=std::round(top*sy)/sy;
        image->SetTransform(Matrix3x2F::Scale(scale,scale)*Matrix3x2F::Translation(x,y));
        if(blend)target->PushAxisAlignedClip({left,box.top,box.right,box.bottom},D2D1_ANTIALIAS_MODE_ALIASED);
        target->FillRoundedRectangle(shape,image.get());
        if(!blend)return true;
        target->PopAxisAlignedClip();
        const float start=(left-box.left)/(box.right-box.left);
        const float end=start+(1-start)*.40f;
        const D2D1_GRADIENT_STOP stops[]={
            {0,ColorF(base)},{start,ColorF(mist)},{start+(end-start)*.28f,ColorF(mist,.82f)},
            {start+(end-start)*.73f,ColorF(mist,dark?.32f:.16f)},{end,ColorF(mist,dark?.12f:0.f)}};
        winrt::com_ptr<ID2D1GradientStopCollection> colors;
        winrt::com_ptr<ID2D1LinearGradientBrush> veil;
        winrt::check_hresult(target->CreateGradientStopCollection(stops,UINT32(std::size(stops)),colors.put()));
        winrt::check_hresult(target->CreateLinearGradientBrush(
            LinearGradientBrushProperties({box.left,box.top},{box.right,box.top}),colors.get(),veil.put()));
        target->FillRoundedRectangle(shape,veil.get());
        return true;
    }
};
} // namespace winknya::art
