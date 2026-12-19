#pragma once
#include "base.hpp"
#include <d2d1.h>
#include <dwrite.h>
#include <map>
namespace qf {
struct FocusFrame;
using Color = uint32_t;
using Pt = D2D1_POINT_2F;
struct Box {
    float x{},y{},w{},h{};
    float right() const {return x+w;}
    float bottom() const {return y+h;}
    float cx() const {return x+w*.5f;}
    float cy() const {return y+h*.5f;}
    bool contains(Pt p) const {return p.x>=x&&p.x<right()&&p.y>=y&&p.y<bottom();}
    D2D1_RECT_F rect() const {return {x,y,right(),bottom()};}
    Box inset(float d) const {return {x+d,y+d,w-d-d,h-d-d};}
    Box offset(float dx,float dy) const {return {x+dx,y+dy,w,h};}
};
namespace ink {
constexpr Color bg=0xf6f8f8, paper=0xffffff, title=0x162c30, text=0x2a3c40,
    muted=0x617379, faint=0x859399, border=0xe0e7e7, accent=0x007f70,
    green=0x099a83, hint=0xe3f5ee, hover=0xecf1f1, red=0xec4d42, dark=0x173637;
}
enum class Mark { Logo, Library, Settings, Minus, Close, Back, Folder, Next, Drop, Display, Window, Region,
    Speaker, SpeakerOff, Microphone, MicOff, Camera, CameraOff, Timer, Quality, Cursor, Screenshot, Record,
    Play, Pause, Stop, Check, Plus, Refresh, Copy, Edit, Pin, Hide, Grip, Keyboard, Bell, Clock, Search,
    Arrow, Video, Image, Crop, Link, Send, Info, Color, Focus, Audio, More, Volume, Escape, Up, Down };
enum class Align { Left, Center, Right };
class Canvas {
    com_ptr<ID2D1Factory> factory;
    com_ptr<IDWriteFactory> write;
    com_ptr<ID2D1DCRenderTarget> dc;
    com_ptr<ID2D1SolidColorBrush> solid;
    com_ptr<ID2D1StrokeStyle> round;
    std::map<int,com_ptr<IDWriteTextFormat>> fonts;
    com_ptr<IDWriteTextLayout> layout(const wstring&,float,float,float,int,Align,bool);
    ID2D1SolidColorBrush* brush(Color,float=1);
    void create();
public:
    Canvas();
    void begin(HDC,int,int,float);
    void end();
    void box(Box,float rad,Color,float alpha=1);
    void stroke(Box,float rad,Color,float thick=1,float alpha=1);
    void gradient(Box,float rad,Color a,Color b,bool vertical=false);
    void line(Pt a,Pt b,Color,float thick=1,float alpha=1);
    void dot(float x,float y,float radius,Color,float alpha=1);
    void ring(float x,float y,float radius,Color,float thick=1,float alpha=1);
    void poly(std::initializer_list<Pt>,Color,bool filled,float thick=1,float alpha=1);
    void text(const wstring&,Box,float,Color,int weight=400,Align align=Align::Left,bool wrap=false);
    float measure(const wstring&,float,int weight=400);
    void symbol(Mark,float x,float y,float size,Color);
    void landscape(Box,float radius=-1);
    void cursorArt(Box,const FocusFrame&);
    void alphaImage(const Image&,Box);
    void image(const Image&,Box,float radius=0,bool cover=false,Effects crop={});
    void toggle(Box,bool on,bool hover=false);
    void card(Box,float rad=14,Color bg=ink::paper);
    void clip(Box);
    void unclip();
};
} // namespace qf
