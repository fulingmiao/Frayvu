#pragma once
#include <d2d1.h>
#include <d2d1helper.h>
#include <initializer_list>
#include <winrt/base.h>

// Common vector artwork for both title bars, the Live panel and Windows icons.
// All coordinates below are local, independent of monitor DPI.
namespace winknya::art {
using Point=D2D1_POINT_2F;
using Matrix=D2D1::Matrix3x2F;
struct Transform {
    ID2D1RenderTarget* target;
    D2D1_MATRIX_3X2_F prior;
    Transform(ID2D1RenderTarget* rt,const Matrix& change):target(rt) {
        target->GetTransform(&prior);
        target->SetTransform(change*prior);
    }
    ~Transform(){target->SetTransform(prior);}
};
struct Curve {float x1,y1,x2,y2,x,y;};
struct Pen {
    ID2D1RenderTarget* rt;
    ID2D1Factory* factory;
    ID2D1SolidColorBrush* ink;
    ID2D1Brush* paint(UINT rgb,float alpha=1)const {
        ink->SetColor(D2D1::ColorF(rgb,alpha));
        return ink;
    }
    void oval(float x,float y,float w,float h,UINT rgb,float opacity=1)const {
        rt->FillEllipse({{x,y},w,h},paint(rgb,opacity));
    }
    void line(Point a,Point b,float width,UINT rgb)const {
        rt->DrawLine(a,b,paint(rgb),width);
        oval(a.x,a.y,width*.5f,width*.5f,rgb);
        oval(b.x,b.y,width*.5f,width*.5f,rgb);
    }
    void shape(Point start,std::initializer_list<Curve> curves,UINT rgb,float alpha=1)const {
        winrt::com_ptr<ID2D1PathGeometry> path;
        winrt::com_ptr<ID2D1GeometrySink> pen;
        winrt::check_hresult(factory->CreatePathGeometry(path.put()));
        winrt::check_hresult(path->Open(pen.put()));
        pen->BeginFigure(start,D2D1_FIGURE_BEGIN_FILLED);
        for(auto& s:curves)pen->AddBezier({{s.x1,s.y1},{s.x2,s.y2},{s.x,s.y}});
        pen->EndFigure(D2D1_FIGURE_END_CLOSED);
        winrt::check_hresult(pen->Close());
        rt->FillGeometry(path.get(),paint(rgb,alpha));
    }
    void star(float x,float y,float radius,UINT rgb)const {
        Transform local(rt,Matrix::Scale(radius,radius)*Matrix::Translation(x,y));
        shape({0,-1.2f},{{.14f,-.3f,.21f,-.14f,1,0},{.21f,.14f,.14f,.3f,0,1.2f},
                        {-.14f,.3f,-.21f,.14f,-1,0},{-.21f,-.14f,-.14f,-.3f,0,-1.2f}},rgb);
    }
    void cat(float x,float y,float scale,float tilt,bool detail)const {
        Transform local(rt,Matrix::Scale(scale,scale)*Matrix::Rotation(tilt)*Matrix::Translation(x,y));
        constexpr UINT navy=0x152c5b;
        shape({-33,-9},{{-34,-18,-34,-32,-31,-34},{-28,-36,-17,-29,-11,-23},
            {-5,-24,5,-24,11,-23},{17,-29,28,-36,31,-34},{34,-32,34,-18,33,-9},
            {43,14,28,27,0,27},{-28,27,-43,14,-33,-9}},0xffffff);
        if(detail) {
            for(float side:{1.f,-1.f}){
                Transform mirror(rt,Matrix::Scale(side,1));
                shape({19,-21},{{22,-24,26,-27,28,-27},{29,-25,29,-20,28,-16},
                      {25,-18,22,-20,19,-21}},0xffabb8);
                oval(23,9.5f,6,2.75f,0xff9dad);
            }
        }
        oval(-15,0,5.45f,7.7f,navy);
        if(detail)oval(-16.4f,-2.9f,1.92f,2.1f,0xffffff);
        line({10,1},{21,-5},5.6f,navy);
        line({10,1},{21,2.6f},5.6f,navy);
        shape({-10,10},{{-11,7,-7,6,-6,9},{-5,12,-3,12,-2,9},{-1,7,1,7,2,9},
              {3,12,5,12,6,9},{7,6,11,7,10,10},{9,16,4,18,0,15},{-4,18,-9,16,-10,10}},navy);
    }
    void icon(float x,float y,float size,bool live,bool edge,bool detail=true)const {
        Transform root(rt,Matrix::Scale(size/100,size/100)*Matrix::Translation(x,y));
        D2D1_GRADIENT_STOP stops[]={{0,D2D1::ColorF(live?0x315cba:0x50a2ff)},
            {.6f,D2D1::ColorF(live?0x162f67:0x2269f3)},{1,D2D1::ColorF(live?0x0d2048:0x154aca)}};
        winrt::com_ptr<ID2D1GradientStopCollection> colors;
        winrt::com_ptr<ID2D1LinearGradientBrush> brush;
        winrt::check_hresult(rt->CreateGradientStopCollection(stops,3,colors.put()));
        winrt::check_hresult(rt->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({20,0},{67,100}),colors.get(),brush.put()));
        rt->FillRoundedRectangle({{0,0,100,100},25,25},brush.get());
        if(edge)rt->DrawRoundedRectangle({{1,1,99,99},24,24},paint(0xffffff,.30f),1.8f);
        if(live){
            line({16,39},{50,39},7,0x68b9ff);
            line({9,54},{45,54},8,0xa7e5ff);
            line({16,69},{49,69},6,0x4597ff);
            cat(59,54,.88f,-9,detail);
            star(57,16,detail?9.f:11.f,0xffcb69);
        }else{
            for(float angle:{0.f,180.f}){
                Transform rot(rt,Matrix::Rotation(angle,{50,50}));
                line({12,29},{12,18},5.3f,0xbbe2ff);
                line({12,18},{18,12},5.3f,0xbbe2ff);
                line({18,12},{31,12},5.3f,0xbbe2ff);
            }
            cat(49,56,.86f,0,detail);
            oval(82,16,10,10,0xffffff);
            oval(82,16,7.6f,7.6f,0xff4960);
        }
    }
};
} // namespace winknya::art
