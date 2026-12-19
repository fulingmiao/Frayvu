#pragma once
#include "base.hpp"
#include <d2d1.h>
#include <dwrite.h>
#include <map>
namespace qf {
struct FocusFrame;
// Literal colours remain unchanged in both themes (video, pointer art and masks).
struct Color {
    uint32_t light,dark;
    constexpr Color(uint32_t fixed):light(fixed),dark(fixed){}
    constexpr Color(uint32_t day,uint32_t night):light(day),dark(night){}
};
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
constexpr Color bg{0xf4f6f8,0x10161e}, paper{0xffffff,0x1b242e}, raised{0xffffff,0x2a3743},
    title{0x142c34,0xf3f7fc}, text{0x28424b,0xe1e9f0}, muted{0x546b76,0xb0c0cd},
    faint{0x788b94,0x8fa3b2}, border{0xdce5e8,0x344250}, line{0xe9eef0,0x2d3a46},
    accent{0x007462,0x59e1bf}, green{0x008974,0x3ac9a6}, primary{0x007967,0x5ae0c0},
    primaryHot{0x006454,0x7deacc}, onPrimary{0xffffff,0x092e28}, hint{0xe1f5ee,0x153e3a},
    selection{0xa1d9c9,0x277566}, hover{0xe9f0f2,0x2a3846}, hoverSoft{0xf0f7f6,0x253442},
    inset{0xf1f5f6,0x141d26}, track{0xe5edef,0x354352}, red{0xc5373d,0xff8c88},
    alert{0xffe8e7,0x512c33}, warn{0x9b5018,0xffbc76}, peach{0xffefdf,0x463424},
    dark{0x173637,0xe1edf2}, shadow{0x153749,0x000204};
}
enum class Mark { Logo, Library, Settings, Minus, Close, Back, Folder, Next, Drop, Display, Window, Region,
    Speaker, SpeakerOff, Microphone, MicOff, Camera, CameraOff, Timer, Quality, Cursor, Screenshot, Record,
    Play, Pause, Stop, Check, Plus, Refresh, Copy, Edit, Pin, Hide, Grip, Keyboard, Bell, Clock, Search,
    Arrow, Video, Image, Crop, Link, Send, Info, Color, Focus, Audio, More, Volume, Escape, Up, Down, Theme, Sun, Moon, Expand, Restore, Undo, Redo, Layers, Save, Eye, Build, ZoomOut,
    Pen, Marker, Erase, RectTool, OvalTool, Board, Trash };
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
    D2D1_COLOR_F color(Color c,float a=1.f) const {return D2D1::ColorF(dark?c.dark:c.light,a);}
    Pt origin{};
public:
    Canvas();
    bool dark{};
    void translate(float x=0,float y=0);
    Box absolute(Box b) const {return b.offset(origin.x,origin.y);}
    void begin(HDC,int,int,float);
    void end();
    void box(Box,float rad,Color,float alpha=1);
    void stroke(Box,float rad,Color,float thick=1,float alpha=1);
    void gradient(Box,float rad,Color a,Color b,bool vertical=false);
    void line(Pt a,Pt b,Color,float thick=1,float alpha=1);
    void dot(float x,float y,float radius,Color,float alpha=1);
    void ring(float x,float y,float radius,Color,float thick=1,float alpha=1);
    void arc(float x,float y,float radius,float progress,Color,float thickness);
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
