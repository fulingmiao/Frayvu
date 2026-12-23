#pragma once
#include "base.hpp"
#include <d2d1.h>
#include <dwrite.h>
#include <map>
#include "../../FrayvuLive/src/portrait.hpp"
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
// Ink stays black on light paper. Blue is reserved for controls, selection
// and focus. Red means recording or an irreversible action.
constexpr Color bg{0xf4f7fc,0x101927}, paper{0xffffff,0x1b273a}, raised{0xffffff,0x30435c},
    title{0x000000,0xffffff}, text{0x000000,0xf4f8ff}, muted{0x485a73,0xbfcee3},
    faint{0x7184a0,0xa2b5d1}, border{0xdbe5f2,0x34465f}, line{0xe7edf6,0x2e4057},
    accent{0x1155be,0x98c7ff}, active{0x1966e5,0x82baff}, primary{0x185bd5,0x90c1ff},
    primaryHot{0x104cbb,0xb2d7ff}, onPrimary{0xffffff,0x081e3c}, hint{0xe9f2ff,0x233e62},
    selection{0xc8dfff,0x38649b}, hover{0xe1edff,0x2d496f}, hoverSoft{0xf0f6ff,0x243850},
    inset{0xf0f4fa,0x152135}, track{0xe5ecf6,0x3c506d}, red{0xda2946,0xff879a},
    alert{0xffebef,0x502737}, warn{0x914009,0xffc187}, peach{0xffefe0,0x4c3424},
    dark{0x112039,0xf4f8ff}, shadow{0x173a74,0x030914}, rail{0xeaf0f8,0x142136},
    ice{0xf7faff,0x1a2c43}, icon{0x235ec7,0x99c6ff};
}
enum class Mark { Logo, Library, Settings, Minus, Close, Back, Folder, Next, Drop, Display, Window, Region,
    Speaker, SpeakerOff, Microphone, MicOff, Camera, CameraOff, Timer, Quality, Cursor, Screenshot, Record,
    Play, Pause, Stop, Check, Plus, Refresh, Copy, Edit, Pin, Hide, Grip, Keyboard, Bell, Clock, Search,
    Arrow, Video, Image, Crop, Link, Send, Info, Color, Focus, Audio, More, Volume, Escape, Up, Down, Theme, Sun, Moon, Expand, Restore, Undo, Redo, Layers, Save, Eye, Build, ZoomOut,
    Pen, Marker, Erase, RectTool, OvalTool, Board, Trash, Speed, Aperture, Lock, Device, QualityBars, Chip, Spark, Feedback, Globe };
enum class Align { Left, Center, Right };
class Canvas {
    com_ptr<ID2D1Factory> factory;
    com_ptr<IDWriteFactory> write;
    com_ptr<ID2D1DCRenderTarget> dc;
    winknya::art::Portrait portrait;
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
    void appIcon(float size,bool live,bool detail);
    void landscape(Box,float radius=-1);
    void illustration(Box,Mark);
    void action(Box,float radius,bool hot,bool down,bool record=false);
    void tabs(Box,int count,float selected);
    void cursorArt(Box,const FocusFrame&);
    void alphaImage(const Image&,Box);
    void image(const Image&,Box,float radius=0,bool cover=false,Effects crop={});
    void toggle(Box,bool on,bool hover=false,float position=-1);
    void card(Box,float rad=14,Color bg=ink::paper);
    void clip(Box);
    void unclip();
};
} // namespace qf
