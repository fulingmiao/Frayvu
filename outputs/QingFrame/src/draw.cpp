#include "draw.hpp"
namespace qf {
void Canvas::translate(float x,float y) {
    origin={x,y};
    dc->SetTransform(D2D1::Matrix3x2F::Translation(x,y));
}
Canvas::Canvas() {
    check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.put()));
    check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(write.put())));
    auto props=D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_LINE_JOIN_ROUND);
    check_hresult(factory->CreateStrokeStyle(props,nullptr,0,round.put()));
}
void Canvas::create() {
    auto fmt=D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE);
    auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,fmt,96,96);
    check_hresult(factory->CreateDCRenderTarget(&props,dc.put()));
    check_hresult(dc->CreateSolidColorBrush(color(0),solid.put()));
}
ID2D1SolidColorBrush* Canvas::brush(Color c,float alpha) {
    solid->SetColor(color(c,alpha)); return solid.get();
}
void Canvas::begin(HDC h,int w,int ht,float dpi) {
    if (!dc) create();
    RECT r{0,0,w,ht};
    check_hresult(dc->BindDC(h,&r));
    dc->SetDpi(dpi,dpi);
    dc->BeginDraw();
    translate();
    dc->Clear(color(ink::bg));
    dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
}
void Canvas::end() {
    HRESULT hr=dc->EndDraw();
    if (hr==D2DERR_RECREATE_TARGET) {solid=nullptr; dc=nullptr;}
    else check_hresult(hr);
}
void Canvas::box(Box r,float radius,Color c,float alpha) {
    if (r.w<=0 || r.h<=0) return;
    if (radius>0) dc->FillRoundedRectangle({r.rect(),radius,radius},brush(c,alpha));
    else dc->FillRectangle(r.rect(),brush(c,alpha));
}
void Canvas::stroke(Box r,float rad,Color c,float thick,float alpha) {
    dc->DrawRoundedRectangle({r.rect(),rad,rad},brush(c,alpha),thick);
}
void Canvas::gradient(Box r,float radius,Color a,Color b,bool vertical) {
    D2D1_GRADIENT_STOP stops[]={{0,color(a)},{1,color(b)}};
    com_ptr<ID2D1GradientStopCollection> collection;
    check_hresult(dc->CreateGradientStopCollection(stops,2,collection.put()));
    com_ptr<ID2D1LinearGradientBrush> bg;
    auto coords=D2D1::LinearGradientBrushProperties({r.x,r.y},vertical?Pt{r.x,r.bottom()}:Pt{r.right(),r.y});
    check_hresult(dc->CreateLinearGradientBrush(coords,collection.get(),bg.put()));
    dc->FillRoundedRectangle({r.rect(),radius,radius},bg.get());
}
void Canvas::dot(float x,float y,float radius,Color c,float alpha) {
    dc->FillEllipse({{x,y},radius,radius},brush(c,alpha));
}
void Canvas::ring(float x,float y,float radius,Color c,float thick,float alpha) {
    dc->DrawEllipse({{x,y},radius,radius},brush(c,alpha),thick);
}
void Canvas::arc(float cx,float cy,float radius,float progress,Color color,float thickness) {
    if(progress<=0)return;
    if(progress>=1){ring(cx,cy,radius,color,thickness);return;}
    com_ptr<ID2D1PathGeometry> path;
    com_ptr<ID2D1GeometrySink> sink;
    check_hresult(factory->CreatePathGeometry(path.put()));
    check_hresult(path->Open(sink.put()));
    const auto angle=2.f*std::numbers::pi_v<float>*progress;
    sink->BeginFigure({cx,cy-radius},D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddArc({{cx+radius*std::sin(angle),cy-radius*std::cos(angle)},{radius,radius},
        0,D2D1_SWEEP_DIRECTION_CLOCKWISE,progress>.5f?D2D1_ARC_SIZE_LARGE:D2D1_ARC_SIZE_SMALL});
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    check_hresult(sink->Close());
    dc->DrawGeometry(path.get(),brush(color),thickness,round.get());
}
void Canvas::line(Pt a,Pt b,Color c,float thick,float alpha) {
    dc->DrawLine(a,b,brush(c,alpha),thick,round.get());
}
void Canvas::poly(std::initializer_list<Pt> points,Color c,bool filled,float thick,float alpha) {
    if (points.size()<2) return;
    com_ptr<ID2D1PathGeometry> path;
    com_ptr<ID2D1GeometrySink> sink;
    check_hresult(factory->CreatePathGeometry(path.put()));
    check_hresult(path->Open(sink.put()));
    sink->BeginFigure(*points.begin(),filled ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddLines(points.begin()+1,UINT32(points.size()-1));
    sink->EndFigure(filled ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
    check_hresult(sink->Close());
    if (filled) dc->FillGeometry(path.get(),brush(c,alpha));
    else dc->DrawGeometry(path.get(),brush(c,alpha),thick,round.get());
}
com_ptr<IDWriteTextLayout> Canvas::layout(const wstring& text,float width,float height,float size,int weight,Align align,bool wrap) {
    int key=int(size*10)*1000+weight;
    auto& font=fonts[key];
    if (!font) {
        check_hresult(write->CreateTextFormat(L"Microsoft YaHei UI",nullptr,DWRITE_FONT_WEIGHT(weight),
            DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"zh-CN",font.put()));
        font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        com_ptr<IDWriteInlineObject> dot;
        if (SUCCEEDED(write->CreateEllipsisTrimmingSign(font.get(),dot.put()))) {
            DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
            font->SetTrimming(&trim,dot.get());
        }
    }
    com_ptr<IDWriteTextLayout> l;
    check_hresult(write->CreateTextLayout(text.c_str(),UINT32(text.size()),font.get(),width,height,l.put()));
    if (align!=Align::Left) l->SetTextAlignment(align==Align::Center?DWRITE_TEXT_ALIGNMENT_CENTER:DWRITE_TEXT_ALIGNMENT_TRAILING);
    if (wrap) l->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    return l;
}
void Canvas::text(const wstring& s,Box r,float size,Color c,int weight,Align align,bool wrap) {
    if (s.empty() || r.w<=0 || r.h<=0) return;
    auto l=layout(s,r.w,r.h,size,weight,align,wrap);
    dc->DrawTextLayout({r.x,r.y},l.get(),brush(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
float Canvas::measure(const wstring& s,float size,int weight) {
    auto l=layout(s,16384,100,size,weight,Align::Left,false);
    DWRITE_TEXT_METRICS met{};
    check_hresult(l->GetMetrics(&met));
    return met.widthIncludingTrailingWhitespace;
}
void Canvas::clip(Box r) { dc->PushAxisAlignedClip(r.rect(),D2D1_ANTIALIAS_MODE_ALIASED); }
void Canvas::unclip() { dc->PopAxisAlignedClip(); }
void Canvas::toggle(Box b,bool on,bool hover,float position) {
    float r=b.h*.5f;
    if(position<0)position=on?1.f:0.f;
    auto track=on?(hover?ink::primaryHot:ink::active):hover?Color{0x96a7c0,0x617797}:Color{0xbac8dc,0x4d6281};
    box(b,r,track);
    stroke(b.inset(.45f),r-.45f,ink::shadow,.9f,.07f);
    float x=b.x+r+position*(b.w-b.h);
    dot(x,b.cy()+.85f,r-2.05f,0x0a2146,.17f);
    dot(x,b.cy(),r-2.55f,on?ink::onPrimary:Color{0xffffff,0xf4f8ff});
}
void Canvas::card(Box b,float r,Color tint) {
    if(b.h>=55)box(b.inset(1).offset(0,3.8f),r,ink::shadow,dark?.12f:.024f);
    box(b.offset(0,1.45f),r,ink::shadow,dark?.16f:.035f);
    box(b,r,tint);
    stroke(b.inset(.5f),r-.5f,ink::border,.92f,dark?.79f:.72f);
}
void Canvas::action(Box b,float r,bool hot,bool down,bool record) {
    const auto shade=record?Color{0xd92a40,0x5c041d}:Color{0x195bc9,0x04142f};
    if(b.h>=40 && !down){
        box(b.inset(1).offset(0,4),r,shade,record?.082f:.057f);
        box(b.offset(0,1.75f),r,shade,record?.11f:.075f);
    }
    Color a=hot?Color{0x195fdc,0xbfdfff}:Color{0x206cec,0xa3cfff};
    Color z=hot?Color{0x0d47b6,0x91c1ff}:Color{0x1053ce,0x7fb6ff};
    if(record){
        a=hot?0xdb233b:0xe93340;
        z=hot?0xc31838:0xd91f43;
    }
    gradient(b,r,a,z);
    stroke(b.inset(.5f),r-.5f,0xffffff,1,.15f);
    if(down)box(b,r,0x081936,.15f);
}
void Canvas::tabs(Box b,int count,float selected) {
    const float step=b.w/count;
    box(b,15,ink::rail);
    stroke(b.inset(.5f),14.5f,ink::border,1,dark?.62f:.52f);
    const Box cap{b.x+step*selected+4,b.y+4,step-8,b.h-8};
    box(cap.offset(0,1.65f),11,ink::shadow,dark?.35f:.07f);
    box(cap,11,ink::raised);
    stroke(cap.inset(.5f),10.5f,Color{0xffffff,0x486388},1,dark?.85f:1);
}
void Canvas::alphaImage(const Image& icon,Box dst) {
    if(!icon || dst.w<=0 || dst.h<=0)return;
    com_ptr<ID2D1Bitmap> bmp;
    auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
    check_hresult(dc->CreateBitmap({UINT32(icon.w),UINT32(icon.h)},icon.bgra.data(),icon.w*4,props,bmp.put()));
    dc->DrawBitmap(bmp.get(),dst.rect(),1,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
}
void Canvas::image(const Image& im,Box r,float radius,bool cover,Effects crop) {
    if (!im) return;
    com_ptr<ID2D1Bitmap> bmp;
    auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE));
    check_hresult(dc->CreateBitmap({UINT32(im.w),UINT32(im.h)},im.bgra.data(),im.w*4,props,bmp.put()));
    float factor=cover?std::max(r.w/im.w,r.h/im.h):std::min(r.w/im.w,r.h/im.h);
    Box dst{r.cx()-factor*im.w*.5f,r.cy()-factor*im.h*.5f,factor*im.w,factor*im.h};
    com_ptr<ID2D1RoundedRectangleGeometry> frame;
    if (radius>0) {
        check_hresult(factory->CreateRoundedRectangleGeometry({r.rect(),radius,radius},frame.put()));
        dc->PushLayer(D2D1::LayerParameters(r.rect(),frame.get()),nullptr);
    } else clip(r);
    D2D1_RECT_F source{im.w*crop.originX,im.h*crop.originY,im.w*(crop.originX+crop.span),im.h*(crop.originY+crop.span)};
    dc->DrawBitmap(bmp.get(),dst.rect(),1,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,source);
    if (radius>0) dc->PopLayer(); else unclip();
}

void Canvas::symbol(Mark id,float x,float y,float size,Color c) {
    D2D1_MATRIX_3X2_F old;
    dc->GetTransform(&old);
    dc->SetTransform(D2D1::Matrix3x2F::Scale(size/24,size/24)*D2D1::Matrix3x2F::Translation(x,y)*old);
    const float s=1.83f;
    auto wire=[&](std::initializer_list<Pt> points){poly(points,c,false,s);};
    auto fill=[&](std::initializer_list<Pt> points){poly(points,c,true);};
    auto rect=[&](float l,float top,float w,float h,float r=2.f){stroke({l,top,w,h},r,c,s);};
    auto bar=[&](float a,float b,float d,float e){line({a,b},{d,e},c,s);};
    auto corners=[&]{
        wire({{3,8},{3,3},{8,3}}); wire({{16,3},{21,3},{21,8}});
        wire({{3,16},{3,21},{8,21}}); wire({{16,21},{21,21},{21,16}});
    };
    auto slash=[&]{bar(3,3,21,21);};
    switch (id) {
    case Mark::Speed:
        wire({{3,17},{2.7f,14},{3.2f,10.5f},{5,7.6f},{8.3f,5.5f},{12,4.8f},{15.7f,5.5f},{19,7.6f},{20.8f,10.5f},{21.3f,14},{21,17}});
        bar(6,17.8f,18,17.8f);bar(12,14,16,9.8f);dot(12,14,1.8f,c);break;
    case Mark::Aperture:
        ring(12,12,9,c,s);
        for(int i=0;i<6;i++){
            float a=i*std::numbers::pi_v<float>/3;
            bar(12+8.5f*std::cos(a),12+8.5f*std::sin(a),12+3.75f*std::cos(a+1.43f),12+3.75f*std::sin(a+1.43f));
        }break;
    case Mark::Lock:
        wire({{7,10},{7,7.6f},{7.5f,5.3f},{9.5f,3.3f},{12,2.8f},{14.5f,3.3f},{16.5f,5.3f},{17,7.6f},{17,10}});
        rect(4,10,16,11,3);bar(12,14,12,17);break;
    case Mark::Device:
        rect(2.8f,6,18.4f,12,4);
        dot(7.6f,12,1.65f,c);bar(12,12,17,12);break;
    case Mark::QualityBars:
        for(int i=0;i<4;i++)box({3.f+i*5.f,14.f-i*3.4f,2.8f,5.f+i*3.4f},1.4f,c);break;
    case Mark::Chip:
        rect(5,5,14,14,3); rect(9,9,6,6,.8f);
        for(float a:{9.f,15.f}){bar(a,2,a,5);bar(a,19,a,22);bar(2,a,5,a);bar(19,a,22,a);}break;
    case Mark::Spark:
        wire({{11,3},{13.2f,9.7f},{20,12},{13.2f,14.3f},{11,21},{8.8f,14.3f},{2,12},{8.8f,9.7f},{11,3}});
        bar(18,3,18,7);bar(16,5,20,5);break;
    case Mark::Theme:
        ring(12,12,9,c,s);
        fill({{12,3.4f},{15.4f,4.1f},{18.2f,6},{20.1f,8.7f},{20.7f,12},{20.1f,15.4f},{18.1f,18.3f},{15.4f,20},{12,20.6f}});
        break;
    case Mark::Sun:
        ring(12,12,4.6f,c,s);
        for(int i=0;i<8;i++) {
            float u=std::cos(i*.78539816f),v=std::sin(i*.78539816f);
            bar(12+u*8,12+v*8,12+10*u,12+10*v);
        }break;
    case Mark::Moon:
        wire({{10.1f,2.8f},{7.3f,4},{4.9f,6.1f},{3.2f,9},{2.8f,12.5f},{3.7f,15.9f},{5.8f,18.8f},{8.7f,20.6f},
              {12,21.1f},{15.3f,20.5f},{18.2f,18.9f},{20.3f,16.4f},{21.3f,13.9f},{18.3f,15.1f},{14.4f,14.9f},
              {11.4f,13.5f},{9.5f,10.8f},{8.8f,8},{9,5.1f},{10.1f,2.8f}});break;
    case Mark::Expand: rect(4.4f,4.4f,15.2f,15.2f,1.9f);break;
    case Mark::Restore:rect(3.4f,8,12.8f,12.8f,1.6f);wire({{8,5.2f},{8,3.4f},{20.6f,3.4f},{20.6f,16},{18.9f,16}});break;
    case Mark::Undo:case Mark::Redo:{
        float sign=id==Mark::Undo?1.f:-1.f;
        auto at=[&](float a,float b)->Pt{return {12+sign*(a-12),b};};
        wire({at(9,4),at(3,10),at(9,16)});
        wire({at(3,10),at(13,10),at(16.7f,10.8f),at(19.1f,12.5f),at(20.6f,15.2f),at(21,19.6f)});break;
    }
    case Mark::Layers:wire({{12,3},{2,8},{12,13},{22,8},{12,3}});wire({{2,12},{12,17},{22,12}});wire({{2,16.5f},{12,21.5f},{22,16.5f}});break;
    case Mark::Save:
        wire({{4,3},{16,3},{21,8},{21,21},{3,21},{3,3},{4,3}});bar(8,7,14,7);
        wire({{7,20},{7,13},{17,13},{17,20}});break;
    case Mark::Hide:
        rect(3.5f,5,17,14,2.5f);bar(5,13,11,6);bar(7,18,18,6);bar(14,18,20,11);break;
    case Mark::Eye:
        wire({{2,12},{4.5f,8.3f},{8,5.9f},{12,5.3f},{16,5.9f},{19.5f,8.3f},{22,12},{19.5f,15.7f},{16,18.1f},{12,18.7f},{8,18.1f},{4.5f,15.7f},{2,12}});
        ring(12,12,3.1f,c,s);break;
    case Mark::Build:
        wire({{4,14.5f},{2.5f,13},{2.5f,5.5f},{4.5f,3.5f},{14.5f,3.5f},{16.5f,5.5f}});
        rect(7,8.5f,14.5f,11.5f,2.4f);
        fill({{12.2f,11.6f},{12.2f,17.1f},{17,14.3f}});break;
    case Mark::ZoomOut:ring(10,10,7.1f,c,s);bar(15.5f,15.5f,21.5f,21.5f);bar(7,10,13,10);break;
    case Mark::Logo: {
        gradient({0,0,24,24},6,0x409bff,0x0c53ca,true);
        if(dark)stroke({.4f,.4f,23.2f,23.2f},5.7f,0xffffff,.8f,.35f);
        com_ptr<ID2D1PathGeometry> cornersPath;
        com_ptr<ID2D1GeometrySink> cornersSink;
        check_hresult(factory->CreatePathGeometry(cornersPath.put()));
        check_hresult(cornersPath->Open(cornersSink.put()));
        for(float side:{1.f,-1.f}) {
            auto pt=[side](float u,float v){return Pt{12+u*side,12+v*side};};
            cornersSink->BeginFigure(pt(-7.1f,-1.2f),D2D1_FIGURE_BEGIN_HOLLOW);
            cornersSink->AddLine(pt(-7.1f,-4.4f));
            cornersSink->AddArc({pt(-4.4f,-7.1f),{2.7f,2.7f},0,D2D1_SWEEP_DIRECTION_CLOCKWISE,D2D1_ARC_SIZE_SMALL});
            cornersSink->AddLine(pt(0,-7.1f));
            cornersSink->EndFigure(D2D1_FIGURE_END_OPEN);
        }
        check_hresult(cornersSink->Close());
        dc->DrawGeometry(cornersPath.get(),brush(0xffffff),1.7f,round.get());
        dot(12,12,4.1f,0xffffff); dot(18.9f,5.1f,1.72f,0xff5156);break;
    }
    case Mark::Library:
        wire({{3,5},{3,10},{8,10}});
        wire({{3.3f,9.7f},{4.3f,6.8f},{7,4.1f},{10,3},{14,3},{17,4.1f},{19.9f,7},{21,10},{21,14},
              {19.7f,17.4f},{17,20},{13.8f,21},{10,21},{7,19.8f},{4.5f,17.6f}});
        wire({{12,7.2f},{12,12.3f},{15.1f,14.2f}}); break;
    case Mark::Settings:
        ring(12,12,3.15f,c,s);
        for (int i=0;i<8;i++) {
            float a=i*.78539816f;
            auto p=[&](float radius,float d){return Pt{12+radius*std::cos(a+d),12+radius*std::sin(a+d)};};
            wire({p(7.9f,-.39f),p(8,-.24f),p(10,-.16f),p(10,.16f),p(8,.24f),p(7.9f,.39f)});
        } break;
    case Mark::Minus: bar(5,12,19,12); break;
    case Mark::Close: bar(5.5f,5.5f,18.5f,18.5f); bar(18.5f,5.5f,5.5f,18.5f); break;
    case Mark::Back: wire({{11,5},{4,12},{11,19}});bar(4,12,21,12); break;
    case Mark::Folder:
        wire({{2.5f,9},{2.5f,6},{3.8f,4.5f},{9,4.5f},{11.8f,7},{19.8f,7},{21.5f,8.5f},{21.5f,18},{20,19.6f},
              {4,19.6f},{2.5f,18},{2.5f,9},{13,9}}); break;
    case Mark::Next:wire({{9,5},{16,12},{9,19}});break;
    case Mark::Drop: case Mark::Down: wire({{5,9},{12,16},{19,9}});break;
    case Mark::Up:wire({{5,15},{12,8},{19,15}});break;
    case Mark::Display: rect(2,3.5f,20,13.5f,2.3f); bar(12,17,12,20.8f);bar(8,20.8f,16,20.8f);break;
    case Mark::Window:
        rect(2.5f,3.5f,19,17,2.5f); bar(2.5f,9,21.5f,9); dot(6,6.3f,.91f,c); dot(9.2f,6.3f,.91f,c); break;
    case Mark::Region: corners(); bar(11,3,13,3); bar(11,21,13,21);bar(3,11,3,13);bar(21,11,21,13);break;
    case Mark::Speaker: case Mark::SpeakerOff: case Mark::Volume:
        wire({{11.4f,4},{6,8.6f},{2.7f,8.6f},{2.7f,15.4f},{6,15.4f},{11.4f,20},{11.4f,4}});
        if (id==Mark::SpeakerOff) {bar(16,10,21,15);bar(16,15,21,10);}
        else {wire({{15,8.3f},{16.4f,10.2f},{16.7f,12},{16.4f,13.8f},{15,15.7f}});
              wire({{18.3f,5.5f},{20.2f,8},{21,10.4f},{21,13.6f},{20.2f,16},{18.3f,18.5f}});}break;
    case Mark::Microphone:case Mark::MicOff:
        rect(8.6f,2.3f,6.8f,12,3.4f);
        wire({{5,11.5f},{5.5f,13.8f},{6.8f,15.8f},{9.1f,17.3f},{12,17.8f},{14.8f,17.3f},{17.2f,15.8f},{18.5f,13.8f},{19,11.5f}});
        bar(12,18,12,21.8f);bar(9,21.8f,15,21.8f);if (id==Mark::MicOff) slash();break;
    case Mark::Camera:case Mark::CameraOff:case Mark::Video:
        rect(2,5.5f,13.7f,13,2.5f);
        wire({{16,10},{21.7f,6.4f},{21.7f,17.6f},{16,14}});
        if (id==Mark::CameraOff) slash();break;
    case Mark::Timer:ring(12,13.5f,8.1f,c,s);bar(9,2,15,2);bar(18,7,20,5);bar(12,13.5f,14.9f,9.9f);break;
    case Mark::Clock:ring(12,12,9.2f,c,s);wire({{12,6.6f},{12,12.7f},{15.6f,14.6f}});break;
    case Mark::Quality:
        rect(2.1f,4.2f,19.8f,15.6f,2.7f);bar(6.4f,9,6.4f,15);bar(10.3f,9,10.3f,15);bar(6.4f,12,10.3f,12);
        wire({{13.8f,9},{13.8f,15},{16.2f,15},{17.7f,13.4f},{17.7f,10.6f},{16.2f,9},{13.8f,9}});break;
    case Mark::Cursor:
        wire({{4.1f,3.2f},{10.3f,20.9f},{13,13},{20.9f,10.3f},{4.1f,3.2f}});bar(14,14,20.4f,20.4f);break;
    case Mark::Screenshot:
        wire({{2.3f,9},{2.3f,7.9f},{3.3f,6.8f},{7.1f,6.8f},{8.7f,4},{15.3f,4},{16.9f,6.8f},{20.7f,6.8f},{21.7f,8},
              {21.7f,18.4f},{20.2f,20},{3.8f,20},{2.3f,18.4f},{2.3f,9}});
        ring(12,13,3.7f,c,s);break;
    case Mark::Record:ring(12,12,9.4f,c,1.85f);dot(12,12,5.5f,c);break;
    case Mark::Play:fill({{6.3f,3.5f},{21,12},{6.3f,20.5f}});break;
    case Mark::Pause:box({5,4,5,16},1.3f,c);box({14,4,5,16},1.3f,c);break;
    case Mark::Stop:box({4,4,16,16},3.2f,c);break;
    case Mark::Check:wire({{4.5f,12.5f},{10,18},{20,6.5f}});break;
    case Mark::Plus:bar(4,12,20,12);bar(12,4,12,20);break;
    case Mark::Refresh:
        wire({{20.6f,9.2f},{19,6.3f},{16,4.1f},{13,3.2f},{9,3.7f},{6,5.4f},{4,8.5f},{3.4f,12},{4,15.5f},
              {6,18.5f},{9.3f,20.4f},{12.8f,20.8f},{16.5f,19.7f},{19.5f,17},{20.7f,14.2f}});
        wire({{21,4},{21,9.5f},{15.5f,9.5f}});break;
    case Mark::Copy:
        rect(8,8,13,13,2.5f);wire({{5,16},{3.2f,14.5f},{3.2f,5},{5,3.2f},{14.5f,3.2f},{16,5}});break;
    case Mark::Crop:wire({{6,2},{6,18},{22,18}});wire({{2,6},{18,6},{18,22}});break;
    case Mark::Edit:
        ring(6,6,3.4f,c,s);ring(6,18,3.4f,c,s);bar(8.8f,8.3f,21,20.5f);bar(8.8f,15.7f,21,3.5f);break;
    case Mark::Pen:
        wire({{4,16},{15,5},{19,9},{8,20},{3,21},{4,16}});
        wire({{15,5},{17.5f,2.5f},{21.5f,6.5f},{19,9}});bar(4,16,8,20);break;
    case Mark::Marker:
        wire({{6,12},{15,3},{21,9},{12,18},{6,12}});
        wire({{7,13},{4,16},{8,20},{11,17}});bar(3,21,18,21);bar(17,6,20,9);break;
    case Mark::Erase:
        wire({{3,15},{15,3},{22,10},{12,20},{8,20},{3,15}});
        bar(8,10,15,17);bar(12,20,21,20);break;
    case Mark::RectTool:rect(3,5,18,14,1.8f);break;
    case Mark::OvalTool:ring(12,12,8.6f,c,s);break;
    case Mark::Board:
        rect(3,4,18,13,1.5f);bar(2,4,22,4);bar(12,17,12,21);bar(8,21,16,21);bar(14,14,17,14);break;
    case Mark::Trash:
        wire({{5,7},{6.5f,21},{17.5f,21},{19,7}});
        bar(3,6,21,6);wire({{9,6},{10,3},{14,3},{15,6}});bar(10,10,10,17);bar(14,10,14,17);break;
    case Mark::Grip: for (float u:{9.f,15.f}) for(float v:{6.f,12.f,18.f}) dot(u,v,1.4f,c);break;
    case Mark::Keyboard:
        rect(2,5,20,14);bar(8,15.5f,16,15.5f);
        for(float u=6;u<20;u+=4) {dot(u,9,1,c);dot(u,12,1,c);}break;
    case Mark::Feedback:
        wire({{6,4},{18,4},{20,5},{21,7},{21,15},{20,17},{18,18},{11,18},
              {6,21},{6,18},{4,17},{3,15},{3,7},{4,5},{6,4}});
        for(float i:{8.f,12.f,16.f})dot(i,11,1.12f,c);
        break;
    case Mark::Send:
        wire({{5,14},{5,20},{19,20},{19,14}});wire({{6.5f,8.5f},{12,3},{17.5f,8.5f}});bar(12,3,12,15.5f);break;
    case Mark::Arrow:wire({{7,5},{19,5},{19,17}});bar(19,5,5,19);break;
    case Mark::Image:
        rect(3,3,18,18,3);dot(8.5f,8.5f,1.8f,c);wire({{4,18},{9,13},{12,16},{17,11},{21,15}});break;
    case Mark::Info:ring(12,12,9,c,s);bar(12,11,12,17);dot(12,7.5f,1.1f,c);break;
    case Mark::Color: ring(12,12,9,c,s);dot(8,9,1.4f,c);dot(12,7,1.4f,c);dot(16,9,1.4f,c);dot(12,15,2.2f,c);break;
    case Mark::Focus:ring(10,10,7.1f,c,s);bar(15.5f,15.5f,21.5f,21.5f);bar(7,10,13,10);bar(10,7,10,13);break;
    case Mark::Audio:for (int j=0;j<5;j++) {float h=9.f-std::abs(j-2)*3.f;bar(4.f+j*4,12-h,4.f+j*4,12+h);}break;
    default:dot(5,12,1.65f,c);dot(12,12,1.65f,c);dot(19,12,1.65f,c);break;
    }
    dc->SetTransform(old);
}

// A small original landscape, drawn at the current DPI without shipping bitmap assets.
void Canvas::landscape(Box b,float radius) {
    D2D1_MATRIX_3X2_F old;
    dc->GetTransform(&old);
    dc->SetTransform(D2D1::Matrix3x2F::Scale(b.w/410,b.h/116)*D2D1::Matrix3x2F::Translation(b.x,b.y)*old);
    const Box full{0,0,410,116};
    com_ptr<ID2D1RoundedRectangleGeometry> mask;
    check_hresult(factory->CreateRoundedRectangleGeometry({full.rect(),radius<0?15.f:radius*410/b.w,radius<0?15.f:radius*116/b.h},mask.put()));
    dc->PushLayer(D2D1::LayerParameters(full.rect(),mask.get()),nullptr);
    bool night=dark && radius<0;
    gradient(full,0,night?0x0c2446:0xa8d7ff,night?0x587daf:0xffe3d5,true);
    if(night) {
        for(int i=0;i<30;++i) {
            float x=217.f+(i*109)%193,y=6.f+(i*23)%48;
            if(std::abs(x-311)>32)dot(x,y,.5f+.25f*(i%3),0xffffff,.4f+.18f*(i%4));
        }
        for(auto v:{Pt{259,28},Pt{368,16},Pt{394,28}}) {
            line({v.x-1.8f,v.y},{v.x+1.8f,v.y},0xe6f1ff,.8f);
            line({v.x,v.y-2.3f},{v.x,v.y+2.3f},0xf2f9ff,1.f);
        }
        dot(311,41,33,0xf2f9ff,.08f);
        dot(311,41,24,0xf2f9ff,.12f);
        dot(311,41,16,0xffdecc);
        dot(311,40,15.2f,0xffffff);
        dot(305,45,2.8f,0xc4ddff,.75f);dot(313,36,4.4f,0x85a6d3,.38f);
        dot(319,42,2.3f,0xb6cfef,.34f);
    } else {
        dot(311,43,33,0xffffff,.20f);dot(311,43,24.5f,0xffffff,.43f);
        dot(311,43,17.2f,0xffaf85);dot(311,41.6f,16.2f,0xfff2d3);
    }
    const Color haze=night?0xccd9ed:0xffffff;
    box({268,36,32,1.6f},.8f,haze,.6f);
    box({287,40,22,1.4f},.7f,haze,.7f);
    box({348,22,29,1.4f},.7f,haze,.47f);
    box({352,25,13,1.2f},.6f,haze,.47f);
    poly({{158,77},{201,60},{219,62},{246,51},{252,52},{266,45},{281,48},{288,53},{298,54},{322,66},
          {363,61},{370,54},{405,47},{412,49},{412,100},{166,100}},(night?0x6585ad:0xb5cce3),true);
    poly({{227,88},{258,72},{272,69},{296,55},{306,57},{316,52},{323,54},{339,44},{348,41},{360,33},
          {367,35},{376,42},{389,46},{410,40},{410,96},{227,96}},(night?0x446999:0x84b0e4),true);
    poly({{318,64},{342,45},{349,41},{360,33},{356,40},{355,45},{350,50},{346,51},{343,55},{339,54},{334,59}},(night?0xc6e3ff:0xfff3ed),true);
    poly({{360,33},{366,34},{378,43},{391,47},{412,54},{412,68},{378,64},{375,56},{369,54},{365,48},{361,43}},(night?0x345480:0x6197d0),true);
    poly({{120,83},{205,55},{228,58},{247,63},{251,62},{270,69},{282,71},{297,77},{314,81},{325,91},{120,98}},
          (night?0x365882:0x87b8f0),true);
    poly({{185,78},{201,71},{218,68},{231,70},{240,74},{258,76},{282,81},{295,89},{305,93},{175,97}},(night?0x234878:0x639ee3),true);
    poly({{275,89},{300,79},{321,72},{333,72},{345,68},{364,62},{379,52},{392,48},{410,45},{410,101},{283,98}},
          (night?0x204475:0x4784cf),true);
    gradient({130,85,280,32},0,(night?0x4f72a2:0xffdbc5),(night?0x284d78:0x6da4da),true);
    for(int i=0;i<25;i++) {
        float x=float(224+(i*43)%152), y=float(87+(i*11)%29), w=float(4+(i*5)%29);
        line({x,y},{x+w,y},i%3?(night?0xfff3d3:0xffffff):(night?0x345480:0x5684bf),.9f,i%3?.46f:.32f);
    }
    poly({{181,74},{211,78},{223,80},{238,84},{251,85},{268,89},{281,95},{188,96}},(night?0x1b3761:0x365882),true);
    poly({{301,86},{321,82},{343,80},{365,73},{393,65},{410,57},{410,90},{330,87}},(night?0x142f56:0x3264a6),true);
    poly({{312,117},{333,107},{348,102},{363,94},{374,94},{395,82},{410,78},{410,117}},(night?0x0e2547:0x184679),true);
    auto tree=[&](float x,float y,float h,Color tint) {
        const float d=h*.167f;
        poly({{x,y-h},{x-d*.61f,y-h*.56f},{x-d*.28f,y-h*.61f},{x-d*.85f,y-h*.29f},{x-d*.51f,y-h*.34f},
              {x-d,y-h*.08f},{x-d*.18f,y-h*.09f},{x,y},{x+d*.14f,y-h*.1f},{x+d,y-h*.07f},
              {x+d*.52f,y-h*.36f},{x+d*.88f,y-h*.27f},{x+d*.3f,y-h*.62f},{x+d*.59f,y-h*.56f}},tint,true);
    };
    for(int i=0;i<21;i++) tree(321+i*4.5f,86.f-i*.59f,6.f+(i*17)%13+i*.47f,(night?0x142f56:0x3264a6));
    tree(364,109,36,(night?0x12294a:0x22568f)); tree(377,105,56,(night?0x12294a:0x22568f));
    tree(391,97,64,(night?0x0e2547:0x184679)); tree(404,100,75,(night?0x10284e:0x225087));
    for(int i=0;i<14;i++) tree(335+i*5.9f,120.f-i*1.6f,10.f+(i*17)%13+i*1.9f,(night?0x09182e:0x12335e));
    for(int i=0;i<11;i++) tree(197+i*5.f,87.f+i*.45f,8.f+((i*23)%13),(night?0x1b3761:0x365882));
    const auto bird=[&](float x,float y,float scale) {
        poly({{x-4*scale,y-1.5f*scale},{x-1*scale,y-.6f*scale},{x,y+1.2f*scale},{x+1*scale,y-.7f*scale},{x+4*scale,y-2.5f*scale}},
             0x3e6e9f,false,1.15f);
    };
    if(!night){bird(268,24,1.02f);bird(255,31,.66f);bird(277,32,.58f);}
    const Color fogTint=night?0x193350:0xe7f3ff;
    D2D1_GRADIENT_STOP veil[]={{0,color(fogTint)},{.38f,color(fogTint,.99f)},{.48f,color(fogTint,.88f)},{.68f,color(fogTint,0)}};
    com_ptr<ID2D1GradientStopCollection> collection;
    check_hresult(dc->CreateGradientStopCollection(veil,4,collection.put()));
    com_ptr<ID2D1LinearGradientBrush> fog;
    check_hresult(dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0,0},{410,0}),collection.get(),fog.put()));
    dc->FillRectangle(full.rect(),fog.get());
    dc->PopLayer();
    if(radius<0)stroke(full.inset(.5f),15,night?0xffffff:0x2869bd,.8f,.07f);
    dc->SetTransform(old);
}
} // namespace qf
