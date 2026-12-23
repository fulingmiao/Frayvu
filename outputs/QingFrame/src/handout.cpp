#include "handout.hpp"
#include <shobjidl.h>
#include <d3d11.h>
#include <windows.data.pdf.interop.h>
#pragma comment(lib,"windows.data.pdf.lib")
#include <shlwapi.h>
#include <shcore.h>
#include <wincodec.h>
#include <propvarutil.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Data.Pdf.h>
#pragma comment(lib,"shcore.lib")

namespace qf {
Dims contained(double w,double h,Dims box) {
    if(!(w>0 && h>0) || !std::isfinite(w+h) || box.w<=0 || box.h<=0 || int64_t(box.w)*box.h>36'000'000)
        fail(tr(L"页面尺寸无效"));
    double scale=std::min({box.w/w,box.h/h,8192./std::max(w,h)});
    return {std::max(1,int(std::round(w*scale))),std::max(1,int(std::round(h*scale)))};
}
vector<uint32_t> mountPage(const Image& im,Dims box) {
    if(!im)return {};
    auto [w,h]=box;
    auto [rw,rh]=contained(im.w,im.h,box);
    if(im.bgra.size()!=size_t(im.w)*im.h*4)fail(tr(L"无法显示这一页"));
    const int left=(w-rw)/2,top=(h-rh)/2;
    vector<uint32_t> pixels(size_t(w)*h,0xffffffffu);
    for(int y=0;y<rh;y++) {
        const auto row=im.bgra.data()+(size_t(y)*im.h/rh)*im.w*4;
        auto dst=pixels.data()+size_t(top+y)*w+left;
        // WIC delivers premultiplied BGRA. Alpha never exposes the desktop.
        for(int x=0;x<rw;x++) {
            const auto p=row+(size_t(x)*im.w/rw)*4;
            int white=255-p[3];
            dst[x]=0xff000000u | (std::min(255,p[2]+white)<<16) |
                (std::min(255,p[1]+white)<<8) | std::min(255,p[0]+white);
        }
    }
    return pixels;
}
Image paperPicture(IStream* stream,Dims box) {
    com_ptr<IWICImagingFactory> factory;
    check_hresult(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(factory.put())));
    com_ptr<IWICBitmapDecoder> decoder;
    check_hresult(stream->Seek({},STREAM_SEEK_SET,nullptr));
    require(factory->CreateDecoderFromStream(stream,nullptr,WICDecodeMetadataCacheOnDemand,decoder.put()),tr(L"无法读取图片，请换用 PNG 或 JPEG"));
    com_ptr<IWICBitmapFrameDecode> frame;
    check_hresult(decoder->GetFrame(0,frame.put()));
    UINT w{},h{};check_hresult(frame->GetSize(&w,&h));
    if(!w || !h || w>32768 || h>32768 || uint64_t(w)*h>120'000'000)fail(tr(L"图片尺寸过大"));
    UINT facing=1;
    com_ptr<IWICMetadataQueryReader> meta;
    if(SUCCEEDED(frame->GetMetadataQueryReader(meta.put()))) {
        PROPVARIANT tag{};
        if(SUCCEEDED(meta->GetMetadataByName(L"/app1/ifd/{ushort=274}",&tag))) {
            if(tag.vt==VT_UI2)facing=tag.uiVal;
            PropVariantClear(&tag);
        }
    }
    bool swap=facing>=5 && facing<=8;
    auto dims=swap?contained(h,w,box):contained(w,h,box);
    com_ptr<IWICBitmapScaler> scale;
    check_hresult(factory->CreateBitmapScaler(scale.put()));
    check_hresult(scale->Initialize(frame.get(),swap?dims.h:dims.w,swap?dims.w:dims.h,WICBitmapInterpolationModeFant));
    com_ptr<IWICBitmapSource> bitmap=scale.as<IWICBitmapSource>();
    if(facing>=2 && facing<=8) {
        constexpr int rotate[]{0,0,8,2,16,9,1,17,3};
        com_ptr<IWICBitmapFlipRotator> oriented;
        check_hresult(factory->CreateBitmapFlipRotator(oriented.put()));
        check_hresult(oriented->Initialize(scale.get(),WICBitmapTransformOptions(rotate[facing])));
        bitmap=oriented.as<IWICBitmapSource>();
    }
    com_ptr<IWICFormatConverter> pixels;
    check_hresult(factory->CreateFormatConverter(pixels.put()));
    check_hresult(pixels->Initialize(bitmap.get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
    Image im{dims.w,dims.h,vector<BYTE>(size_t(dims.w)*dims.h*4)};
    check_hresult(pixels->CopyPixels(nullptr,dims.w*4,UINT(im.bgra.size()),im.bgra.data()));
    return im;
}
namespace {
using namespace winrt::Windows::Data::Pdf;
using namespace winrt::Windows::Storage::Streams;
com_ptr<IStream> sourceStream(const fs::path& file) {
    com_ptr<IStream> stream;
    require(SHCreateStreamOnFileEx(file.c_str(),STGM_READ|STGM_SHARE_DENY_WRITE,0,FALSE,nullptr,stream.put()),
            tr(L"文件已移动或正在使用，请关闭后重试"));
    return stream;
}
struct Photo final:BoardBook {
    fs::path file;
    explicit Photo(const fs::path& f):file(f) {count=1;}
    Image render(int,Dims size) const override {
        return paperPicture(sourceStream(file).get(),size);
    }
};
struct PDF final:BoardBook {
    PdfDocument pdf{nullptr};
    PDF(const fs::path& file,bool ephemeral) {
        auto stream=sourceStream(file);
        if(ephemeral) {
            // Office's output file can be discarded as soon as it is read.
            STATSTG stat{};check_hresult(stream->Stat(&stat,STATFLAG_NONAME));
            if(!stat.cbSize.QuadPart || stat.cbSize.QuadPart>256u*1024*1024)fail(tr(L"请分批导入超大文档"));
            com_ptr<IStream> memory;
            check_hresult(CreateStreamOnHGlobal(nullptr,TRUE,memory.put()));
            ULARGE_INTEGER written{};
            check_hresult(stream->CopyTo(memory.get(),stat.cbSize,nullptr,&written));
            if(written.QuadPart!=stat.cbSize.QuadPart)fail(tr(L"无法读取转换结果"));
            check_hresult(memory->Seek({},STREAM_SEEK_SET,nullptr));
            stream=std::move(memory);
        }
        IRandomAccessStream input{nullptr};
        check_hresult(CreateRandomAccessStreamOverStream(stream.get(),BSOS_DEFAULT,winrt::guid_of<IRandomAccessStream>(),winrt::put_abi(input)));
        try {pdf=PdfDocument::LoadFromStreamAsync(input).get();}
        catch(...) {fail(tr(L"无法读取 PDF，请检查文件是否完整或加密"));}
        count=int(pdf.PageCount());
    }
    Image render(int index,Dims size) const override {
        auto page=pdf.GetPage(index);
        Finally close([&]{try{page.Close();}catch(...){}});
        auto dim=page.Size();
        const auto dst=contained(dim.Width,dim.Height,size);
        // Own the drawing device for this one page. The stream renderer
        // retains a global device until DLL shutdown on some Windows builds.
        // Render directly into BGRA and release all graphics resources here.
        com_ptr<ID3D11Device> device;
        com_ptr<ID3D11DeviceContext> context;
        check_hresult(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            nullptr,0,D3D11_SDK_VERSION,device.put(),nullptr,context.put()));
        com_ptr<IPdfRendererNative> renderer;
        check_hresult(PdfCreateRenderer(device.as<IDXGIDevice>().get(),renderer.put()));
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=dst.w;desc.Height=dst.h;
        desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        com_ptr<ID3D11Texture2D> surface,staging;
        check_hresult(device->CreateTexture2D(&desc,nullptr,surface.put()));
        auto params=PdfRenderParams({},dst.w,dst.h);
        check_hresult(renderer->RenderPageToSurface(winrt::get_unknown(page),surface.as<IDXGISurface>().get(),{},&params));
        desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        check_hresult(device->CreateTexture2D(&desc,nullptr,staging.put()));
        context->CopyResource(staging.get(),surface.get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check_hresult(context->Map(staging.get(),0,D3D11_MAP_READ,0,&mapped));
        Finally unmap([&]{context->Unmap(staging.get(),0);});
        Image im{dst.w,dst.h,vector<BYTE>(size_t(dst.w)*dst.h*4)};
        for(int y=0;y<dst.h;y++)
            memcpy(im.bgra.data()+size_t(y)*dst.w*4,static_cast<BYTE*>(mapped.pData)+size_t(y)*mapped.RowPitch,dst.w*4);
        return im;
    }
};
bool matches(const fs::path& p,std::initializer_list<const wchar_t*> formats) {
    const auto suffix=p.extension();
    for(auto format:formats)if(!_wcsicmp(suffix.c_str(),format))return true;
    return false;
}
}
std::shared_ptr<BoardBook> pdfHandout(const fs::path& file,bool ephemeral) {return std::make_shared<PDF>(file,ephemeral);}
bool handoutFormat(const fs::path& file) {
    return matches(file,{L".png",L".jpg",L".jpeg",L".bmp",L".gif",L".tif",L".tiff",L".webp",
        L".pdf",L".ppt",L".pptx",L".doc",L".docx"});
}
vector<BoardPage> readHandouts(const vector<fs::path>& files,Dims size,std::stop_token stop) {
    vector<BoardPage> result;
    if(files.empty() || files.size()>128)fail(tr(L"一次请选择 1 到 128 个文件"));
    for(auto& file:files) {
        if(stop.stop_requested())return {};
        if(!handoutFormat(file))fail(tr(L"请选择图片、PPT、Word 或 PDF 文件"));
        std::error_code ec;
        if(!fs::is_regular_file(file,ec))fail(tr(L"找不到文件，请重新选择"));
        std::shared_ptr<BoardBook> src;
        if(matches(file,{L".pdf"}))src=pdfHandout(file);
        else if(matches(file,{L".ppt",L".pptx",L".doc",L".docx"}))src=officeHandout(file,size,stop);
        else src=std::make_shared<Photo>(file);
        if(stop.stop_requested())return {};
        if(!src || src->count<=0)fail(tr(L"文件里没有可用的页面"));
        src->name=file.filename().wstring();
        if(src->count>4096 || result.size()+src->count>4096)fail(tr(L"请分批导入，每次最多 4096 页"));
        for(int i=0;i<src->count;i++)result.push_back({src,i});
    }
    return result;
}
vector<fs::path> pickHandouts(HWND owner) {
    com_ptr<IFileOpenDialog> dlg;
    check_hresult(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(dlg.put())));
    COMDLG_FILTERSPEC filters[]{
        {tr(L"图片、PowerPoint、Word 和 PDF"),L"*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp;*.tif;*.tiff;*.ppt;*.pptx;*.doc;*.docx;*.pdf"},
        {tr(L"图片"),L"*.png;*.jpg;*.jpeg;*.bmp;*.gif;*.webp;*.tif;*.tiff"},
        {L"PowerPoint",L"*.ppt;*.pptx"},{L"Word",L"*.doc;*.docx"},{L"PDF",L"*.pdf"}};
    dlg->SetTitle(tr(L"导入白板  ·  可多选，原文件不变"));
    dlg->SetOkButtonLabel(tr(L"导入"));
    dlg->SetFileTypes(UINT(std::size(filters)),filters);
    dlg->SetOptions(FOS_ALLOWMULTISELECT|FOS_FILEMUSTEXIST|FOS_PATHMUSTEXIST|FOS_FORCEFILESYSTEM|FOS_DONTADDTORECENT|FOS_NOCHANGEDIR);
    HRESULT hr=dlg->Show(owner);
    if(hr==HRESULT_FROM_WIN32(ERROR_CANCELLED))return {};
    check_hresult(hr);
    com_ptr<IShellItemArray> items;
    check_hresult(dlg->GetResults(items.put()));
    DWORD count{};check_hresult(items->GetCount(&count));
    if(count>128)fail(tr(L"一次最多选择 128 个文件"));
    vector<fs::path> files;
    for(DWORD i=0;i<count;i++) {
        com_ptr<IShellItem> item;
        check_hresult(items->GetItemAt(i,item.put()));
        PWSTR p{};
        check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH,&p));
        Finally free([&]{CoTaskMemFree(p);});
        files.emplace_back(p);
    }
    return files;
}
} // namespace qf
