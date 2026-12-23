#include "draw.hpp"

namespace qf {
// Only the launcher's source selector uses this artwork. Keep mode cues in
// vectors so the same photo can be reused without embedding four bitmaps.
void Canvas::illustration(Box bounds,Mark mode) {
    const bool board=mode==Mark::Board;
    const Color base=board?Color{0xfff6ed,0x24354e}:Color{0xe6f2ff,0x193451};
    const Color mist=board?Color{0xffe6d7,0x473449}:Color{0xfce9ed,0x303752};
    const auto picture=[&](Box slot,float radius,float width,bool blend) {
        if(!portrait.draw(dc.get(),slot.rect(),radius,width,dark?base.dark:base.light,
                          dark?mist.dark:mist.light,dark,blend))
            gradient(slot,radius,base,mist);
    };
    if(mode==Mark::Window || board){
        gradient(bounds,18,base,mist);
        const float x=bounds.right()-173,y=bounds.y+10;
        const Box pane{x,y,153,116};
        if(!board){
            box(pane.offset(7,-3),11,{0x96baf1,0x496997},.80f);
            box(pane.offset(0,3),11,ink::shadow,.16f);
            box(pane,11,ink::paper);
            picture({x+4,y+16,145,96},7,145,false);
            for(int i=0;i<3;i++)
                dot(x+10+6.f*i,y+8,1.9f,i==0?0xff7168:i==1?0xffb64d:0x5da1ff);
            box({x+69,y+6,74,4},2,ink::border);
        }else{
            box(pane.offset(-5,3),9,{0x619bf2,0x3162ab});
            box(pane,8,ink::raised);
            picture({x+5,y+12,143,99},5,143,false);
            for(int i=0;i<9;i++)box({x+14+15.5f*i,y-3,3,11},1.5f,ink::muted);
            // Pencil rests on the edge of the page, outside the face.
            line({x+5,y+98},{x-12,y+57},0x6c5231,10,.15f);
            line({x+4,y+96},{x-13,y+55},0xffae38,9);
            line({x+5,y+94},{x-10,y+57},0xffd48e,2);
            line({x-12,y+57},{x-14,y+52},0xf36565,9);
            poly({{x,y+98},{x+9,y+95},{x+9,y+106}},0xffdfbc,true);
            dot(x+9,y+106,1.5f,0x314765);
        }
    }else{
        picture(bounds,18,186,true);
        if(mode==Mark::Region){
            const Box pick{bounds.right()-141,bounds.y+16,122,104};
            stroke(pick,3,0x175eb6,3,.80f);
            stroke(pick,3,0xffffff,1.4f);
            for(float x:{pick.x,pick.right()})for(float y:{pick.y,pick.bottom()}){
                box({x-3.5f,y-3.5f,7,7},2,0xffffff);
                stroke({x-3.5f,y-3.5f,7,7},2,0x165ecb,1.4f);
            }
        }
    }
    stroke(bounds.inset(.5f),17.5f,board?Color{0xae581f,0xc8e3ff}:Color{0x1360c3,0xc8e3ff},1,.12f);
}
} // namespace qf
