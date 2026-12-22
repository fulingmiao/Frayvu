#include "draw.hpp"

namespace qf {
namespace {
// The title and device menu occupy the first 210 DIPs. The drawing is kept
// separate from captured frames and the user's background presets.
struct Harbor {
    Canvas& c;
    void star(float x,float y,float s) {
        c.poly({{x-s,y},{x-.22f*s,y-.21f*s},{x,y-1.36f*s},{x+.22f*s,y-.21f*s},
                {x+s,y},{x+.21f*s,y+.22f*s},{x,y+1.36f*s},{x-.21f*s,y+.22f*s}},0xfafaff,true);
    }
    void sky() {
        c.gradient({0,0,410,136},0,{0x73bafb,0x0a2148},{0xffe8dd,0x466aa0},true);
        if(c.dark){
            for(int i=0;i<29;i++){
                float x=190.f+(i*67)%220,y=6.f+(i*37)%62;
                if(std::hypot(x-302,y-42)>24)
                    c.dot(x,y,.52f+.15f*(i%3),0xf0f9ff,.45f+.12f*(i%4));
            }
            for(Pt p:{Pt{250,27},Pt{323,12},Pt{378,38}})star(p.x,p.y,2.3f);
            c.line({343,12},{325,23},0xd4ecff,1,.55f);
            c.dot(325,23,1.1f,0xffffff);
        }
    }
    void sun(float x,float y,float radius) {
        auto halo=Color{0xfff8ee,0xb4dcff};
        c.dot(x,y,radius*1.82f,halo,c.dark?.052f:.17f);
        c.dot(x,y,radius*1.38f,halo,c.dark?.105f:.28f);
        c.dot(x,y+1,radius,{0xffb065,0x9bc3ff});
        c.dot(x,y,radius-.25f,{0xffefda,0xf6faff});
        if(c.dark){
            c.dot(x+radius*.35f,y-radius*.3f,radius*.21f,0xcee4ff,.9f);
            c.dot(x+radius*.06f,y-radius*.62f,radius*.085f,0xd7e8ff);
            c.dot(x-radius*.44f,y+radius*.28f,radius*.14f,0xd7e8ff);
        }
    }
    void cloud(float x,float y,float size) {
        Color ink{0xffffff,0xb4cbec};
        const float strength=c.dark?.13f:.69f;
        auto tick=[&](float u,float v,float len,float h){
            c.box({x+u*size,y+v*size,len*size,h*size},.5f*h*size,ink,strength);
        };
        tick(-14,-3.1f,33,1.65f);tick(-35,0,41,2.2f);tick(9,.2f,8,1.7f);
    }
    void bird(float x,float y,float s) {
        c.poly({{x-5*s,y-1.5f*s},{x-1.7f*s,y-.8f*s},{x,y+.8f*s},
                {x+1.5f*s,y-1.3f*s},{x+4.6f*s,y-2.5f*s}},0x275589,false,1.2f*s);
    }
    void water(float sx) {
        c.gradient({116,82,294,55},0,{0x94c7ff,0x547fb8},{0x277acb,0x143764},true);
        c.line({165,83},{410,83},{0xfffbf0,0xc1e0ff},1.5f,.68f);
        for(int i=0;i<53;i++){
            float x=172.f+(i*73)%235,y=86.f+(i*17)%49;
            float len=3.f+(i*7)%22;
            c.box({x,y,len,.8f+.35f*(i%3)},1,i%3?Color{0xf2faff,0x94bde6}:Color{0x125cb1,0x0d305e},i%3?.46f:.25f);
        }
        for(int i=0;i<10;i++){
            float w=28-i*2.f+(i*3)%8;
            float x=sx-w*.5f+(i*7)%12-6;
            c.box({x,84.4f+i*3.25f,w,1.45f},.72f,{0xffd4ae,0xd6eaff},.98f-i*.06f);
        }
    }
    void ridges(){
        c.poly({{156,76},{217,58},{233,61},{245,56},{258,57},{266,51},{284,58},{291,57},
                {310,69},{328,66},{361,52},{372,55},{394,43},{416,52},{416,84},{156,84}},
               {0x90b4da,0x3c5e90},true);
        c.poly({{172,67},{208,59},{229,68},{253,72},{269,71},{289,78},{316,79},{326,75},{335,69},
                {361,65},{375,59},{388,60},{412,53},{412,83},{172,83}},{0x5689c7,0x23477b},true);
        c.poly({{136,49},{213,63},{242,73},{250,74},{260,80},{274,80},{283,83},{136,83}},
               {0x245c9e,0x193965},true);
        c.poly({{310,83},{326,78},{334,73},{348,74},{363,63},{382,64},{413,54},{413,84}},
               {0x285e9f,0x153764},true);
    }
    void sailboat(float x,float y,float s){
        auto p=[=](float u,float v)->Pt{return {x+u*s,y+v*s};};
        c.line(p(-19,2.5f),p(12,2.5f),0xc6e4ff,1.2f,.8f);
        c.poly({p(-11,-2),p(13,-2),p(8,1.8f),p(-7,1.8f)},{0x133c76,0x091e3e},true);
        c.line(p(1,-24),p(1,-2),{0x265286,0xb0d5ff},1.1f);
        c.poly({p(-.8f,-24),p(-.8f,-4),p(-12,-4)},{0xffffff,0xc7e4ff},true);
        c.poly({p(2.4f,-20),p(2.4f,-4),p(10,-4)},{0xff9952,0xffba80},true);
        c.line(p(-5,5),p(6,5),0xf3f8ff,1.25f,.65f);
    }
    void lighthouse(){
        // The illuminated face and the shaded face meet at the tower's ridge.
        if(c.dark)c.poly({{356,37},{221,30},{221,57},{356,41}},0xffe7a1,true,1,.115f);
        c.poly({{342,89},{348,47},{364,47},{370,89}},{0xfff9ec,0xd6e7ff},true);
        c.poly({{360,47},{364,47},{370,89},{361,89}},{0xadc4e0,0x7095c7},true);
        c.poly({{346,59},{366,59},{368,70},{344.5f,70}},{0xf05244,0xd25850},true);
        c.poly({{360,59},{366,59},{368,70},{361,70}},{0xbb3842,0x9c393e},true);
        c.box({352,76,6,12},2.6f,0x123663);
        c.box({352,51,3,5},.8f,{0x184178,0xffcc78});
        c.box({352,62,3,4.5f},.75f,{0x85353e,0xffd38b});
        c.box({343,45,26,3.8f},1.2f,0x13345e);
        c.box({345,41,22,1},.5f,0x1b416e);
        for(float x:{345.f,350.f,362.f,367.f})c.line({x,41},{x,45},0x143967,1);
        c.box({348.5f,33,15,12},.7f,0x123462);
        c.box({350.4f,34,11.2f,9},.8f,{0xffbd54,0xffda85});
        c.box({353,34,5,9},.7f,0xfff4bd);
        c.dot(355,39,9.4f,0xffc053,c.dark?.33f:.09f);
        c.line({356,24},{356,17},0x193a69,1.3f);
        c.poly({{356,17},{365,19},{356,22}},0xff5447,true);
        c.poly({{345,33},{356,24},{367,33}},{0xee4e42,0xe5634f},true);
        c.poly({{356,24},{367,33},{360,33}},0xb93240,true);
        c.line({345,33},{367,33},0x163862,1.4f);
        c.box({371,76,20,13},0,{0xffefd0,0xa8bfdf});
        c.poly({{368,77},{377,68},{388,68},{395,77}},0xd64a3e,true);
        c.box({377,80,4,6},0,{0x163f74,0xffdd8d});
        for(int i=0;i<7;i++){
            float x=391.f+i*4.2f;
            float y=86.f-(x-391)*.23f;
            float h=13.f+((i*19)%14)+i*2.7f;
            c.poly({{x,y-h},{x-3,y-h*.44f},{x-1.5f,y-h*.46f},{x-5.4f,y},
                    {x+5.4f,y},{x+2,y-h*.44f},{x+3,y-h*.4f}},{0x143e73,0x0a2146},true);
        }
        c.poly({{284,136},{312,122},{324,112},{329,95},{341,86},{356,85},{370,83},{381,86},{397,81},
                {411,77},{411,136}},{0x194d89,0x102a53},true);
        c.poly({{296,133},{320,114},{326,98},{343,88},{367,85},{385,88},{373,91},{347,92},{330,101},{325,115}},
               {0xffb879,0x6386b2},true);
        c.poly({{304,136},{319,124},{331,118},{334,104},{354,93},{348,114},{361,107},{368,98},{380,95},
                {385,104},{396,91},{412,85},{412,136}},{0x103564,0x081c39},true);
        c.poly({{367,137},{377,123},{389,118},{398,103},{412,97},{412,137}},{0x092a51,0x05152e},true);
        c.line({274,130},{290,130},0xf0f8ff,1.5f,.7f);
        c.line({286,126},{301,126},0xf0f8ff,1,.48f);
    }
    void full() {
        sky();sun(298,42,19);
        cloud(279,49,.83f);cloud(407,23,.75f);
        if(!c.dark){bird(252,27,1.15f);bird(236,36,.78f);bird(268,35,.65f);}
        ridges();water(298);sailboat(266,107,.97f);lighthouse();
    }
    void pointer(float x,float y){
        auto shape=[&](float d,Color color,float w,bool fill) {
            c.poly({{x,y+d},{x+22,y+14+d},{x+12.5f,y+15+d},{x+18,y+25+d},{x+13,y+27.5f+d},
                    {x+8,y+17+d},{x+2,y+24+d},{x,y+d}},color,fill,w);
        };
        shape(2.5f,0x275484,3,false);
        shape(0,0xffffff,4.2f,false);
        shape(0,0x0b3465,1,true);
    }
    void window(){
        c.gradient({0,0,410,136},0,{0xc7e3ff,0x132a4f},{0x8bc4ff,0x20558b},true);
        c.dot(382,81,95,0xdbecff,.12f);c.dot(307,18,84,0xffffff,.12f);
        for(int i=0;i<5;i++)for(int j=0;j<4;j++)
            c.dot(219.f+i*9,18.f+j*9,1.05f,{0x2367ad,0x80b4fa},.27f);
        auto pane=[&](Box b,Color face){
            c.box(b.offset(0,5),9,0x062b68,.09f);
            c.box(b.offset(0,2),9,0x062b68,.1f);
            c.box(b,9,face);
            c.stroke(b.inset(.5f),8.5f,0xffffff,1,.62f);
        };
        pane({280,15,113,82},{0x4185e3,0x3476c4});
        c.box({290,22,69,3},1.5f,0xffffff,.85f);
        pane({243,32,130,89},{0xffffff,0x213d64});
        for(int j=0;j<3;j++)c.dot(253.f+j*7,40,2.1f,j==0?0xff6454:j==1?0xffb34f:0x579afe);
        c.box({297,38,65,4},2,{0xd7e6fb,0x426389});
        c.gradient({248,48,120,68},5,{0x86c8ff,0x0b2c59},{0xffdccb,0x88afd9},true);
        sun(292,71,10.6f);
        if(!c.dark){bird(316,63,.7f);bird(324,59,.52f);}
        c.poly({{248,84},{266,72},{275,77},{288,91},{307,78},{319,85},{337,68},{361,82},{368,79},
                {368,101},{248,101}},{0x73a3db,0x3e6192},true);
        c.poly({{248,103},{261,94},{280,98},{299,88},{308,89},{322,78},{336,66},{359,80},{368,85},
                {368,109},{248,109}},{0x3970b2,0x244475},true);
        c.poly({{317,83},{336,66},{344,70},{350,77},{339,73},{336,76},{331,74}},{0xfff5e2,0xc3e2ff},true);
        c.gradient({248,99,120,11},0,{0xffc7a1,0x9abde6},{0x609edc,0x528ccd},true);
        c.box({248,108,120,8},4,{0x538ed1,0x396194});
        c.poly({{248,85},{266,97},{285,103},{274,104},{248,103}},0x245691,true);
        c.poly({{310,110},{326,101},{336,101},{351,93},{368,90},{368,110}},0x103b72,true);
        c.line({279,102},{293,102},0xfff5da,1.35f);c.line({287,105},{300,105},0xfff5da,1);
        pointer(348,90);
    }
    void region(){
        sky();sun(361,36,13);cloud(263,31,.75f);ridges();water(360);
        if(!c.dark){bird(239,52,.88f);bird(229,60,.6f);}
        c.poly({{327,55},{317,73},{313,77},{303,72},{296,57}},{0xffb261,0xff9d51},true);
        c.dot(311.5f,51,18.5f,0xf6503e);
        c.poly({{311,32.5f},{301,45},{301,57},{310,76},{316,76},{321,58},{321,45}},{0xffb562,0xffc981},true);
        c.poly({{311,32},{307,47},{308,60},{312,76},{315,76},{316,55},{315,43}},0xffedca,true);
        c.line({308,74},{310,80},0x174881,1);c.line({317,74},{315,80},0x174881,1);
        c.box({308,79,9,6},1.5f,0x153962);
        c.box({310,80,5,2},.6f,0xffce7f);
        c.poly({{208,114},{242,111},{252,104},{283,98},{306,100},{325,94},{353,100},{390,96},{410,93},
                {410,136},{208,136}},{0x2064aa,0x122e55},true);
        for(auto r:{Box{142,0,268,20},Box{142,20,112,87},Box{367,20,43,87},Box{142,107,268,29}})
            c.box(r,0,0x0e3260,.36f);
        Box pick{254,20,113,87};
        c.stroke(pick,2,0x135edd,3.4f);
        c.stroke(pick,2,0xf4faff,1.35f);
        for(float x:{254.f,367.f})for(float y:{20.f,107.f}){
            c.box({x-4.5f,y-4.5f,9,9},2.5f,0xffffff);
            c.stroke({x-4.5f,y-4.5f,9,9},2.5f,0x1361d8,1.7f);
        }
        pointer(367,100);
    }
    void board(){
        c.gradient({0,0,410,136},0,{0xe8f2ff,0x172c48},{0xffe3c9,0x304d71});
        for(float x=212;x<410;x+=10)for(float y=5;y<136;y+=10)c.dot(x,y,.92f,{0xb27043,0x97c1e9},.3f);
        c.dot(313,71,64,0xffb47d,c.dark?.09f:.36f);
        c.poly({{254,32},{350,14},{371,108},{272,126}},0x1d4276,true,1,.15f);
        c.poly({{249,27},{344,10},{364,103},{267,121}},{0x2262cb,0x306be2},true);
        c.poly({{255,33},{349,16},{368,106},{274,123}},{0x6dacf9,0x5396e8},true);
        Box sheet{263,22,95,92};
        c.box(sheet.offset(0,3.2f),5,0x0a2856,.19f);
        c.box(sheet.offset(0,1.7f),4.5f,{0xcedeff,0x152543});
        c.box(sheet,4.5f,{0xfffdf8,0x1e3c63});
        for(float y=41;y<111;y+=9)c.line({268,y},{353,y},{0xcddff2,0x335477},.72f);
        for(float x=274;x<358;x+=9)c.line({x,35},{x,108},{0xdce9f8,0x335477},.72f);
        for(int i=0;i<7;i++){
            float x=275.f+12*i;
            c.dot(x,29,2.4f,{0xa5c7ed,0x0e2441});
            c.box({x-1.4f,18.5f,2.8f,11.2f},1.4f,{0x184272,0xb0cfff});
        }
        auto edge=Color{0x165fcd,0x92c5ff};
        c.poly({{278,84},{305,46},{338,84}},0x4b97fc,true,1,.24f);
        c.line({278,85},{339,85},0xffad56,6,.72f);
        c.line({305,47},{305,83},edge,1,.58f);
        c.poly({{305,76},{312,76},{312,83}},edge,false,1.3f);
        c.poly({{278,84},{305,46},{338,84},{278,84}},edge,false,2.1f);
        for(Pt v:{Pt{278,84},Pt{305,46},Pt{338,84}})c.dot(v.x,v.y,2.8f,edge);
        c.line({278,98},{303,98},edge,2.5f);c.line({309,98},{321,98},edge,2.5f);
        auto pencil=[&](float u,float v){return Pt{333+.61f*u-.792f*v,97-.792f*u-.61f*v};};
        auto strip=[&](float x,float y,float end,float y2,Color color,float alpha=1.f){
            c.poly({pencil(x,y),pencil(end,y),pencil(end,y2),pencil(x,y2)},color,true,1,alpha);
        };
        strip(10,-9,75,4,0x12355c,.16f);
        c.poly({pencil(0,0),pencil(14,6.5f),pencil(14,-6.5f)},0xf7d29d,true);
        c.poly({pencil(-1,0),pencil(5,2.6f),pencil(5,-2.6f)},0x142740,true);
        strip(14,-6.5f,69,6.5f,0xff9e32);
        strip(14,2.5f,69,6.5f,0xffcf51);
        strip(14,-6.5f,69,-2.6f,0xd5652a);
        c.line(pencil(70,0),pencil(72,0),0xf25249,13);
        strip(64,-6.5f,70,6.5f,0x193f69);
        strip(64,1.5f,70,4,0x658bb0);
        c.line({237,48},{229,43},edge,1.9f);c.line({234,55},{226,56},edge,1.9f);
    }
};
} // namespace
void Canvas::illustration(Box bounds,Mark mode) {
    D2D1_MATRIX_3X2_F old;
    dc->GetTransform(&old);
    const Box full{0,0,410,136};
    com_ptr<ID2D1RoundedRectangleGeometry> mask;
    check_hresult(factory->CreateRoundedRectangleGeometry({full.rect(),18,18},mask.put()));
    dc->SetTransform(D2D1::Matrix3x2F::Scale(bounds.w/full.w,bounds.h/full.h)*
                     D2D1::Matrix3x2F::Translation(bounds.x,bounds.y)*old);
    dc->PushLayer(D2D1::LayerParameters(full.rect(),mask.get()),nullptr);
    {
        Finally restore([&]{dc->PopLayer();dc->SetTransform(old);});
        Harbor art{*this};
        if(mode==Mark::Board)art.board();
        else if(mode==Mark::Region)art.region();
        else if(mode==Mark::Window)art.window();
        else art.full();
        const Color mist=mode==Mark::Board?Color{0xfff5e9,0x203450}:Color{0xe6f2ff,0x193451};
        D2D1_GRADIENT_STOP stops[]={{0,color(mist)}, {.34f,color(mist)},{.421f,color(mist,.98f)},
                {.461f,color(mist,.917f)},{.496f,color(mist,.777f)},{.54f,color(mist,.462f)},
                {.594f,color(mist,.124f)},{.66f,color(mist,0)}};
        com_ptr<ID2D1GradientStopCollection> ramp;
        check_hresult(dc->CreateGradientStopCollection(stops,UINT32(std::size(stops)),ramp.put()));
        com_ptr<ID2D1LinearGradientBrush> light;
        check_hresult(dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0,0},{410,0}),ramp.get(),light.put()));
        dc->FillRectangle(full.rect(),light.get());
    }
    stroke(bounds.inset(.5f),17.5f,mode==Mark::Board?Color{0xae581f,0xc8e3ff}:Color{0x1360c3,0xc8e3ff},1,.10f);
}
} // namespace qf
