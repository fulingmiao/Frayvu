// QingFrame: the capture texture remains on the GPU through composition and conversion.
// Pixel coordinates are relative to the output, not to a DPI-virtualized desktop.
Texture2D<float4> source : register(t0);
Texture2D<float4> camera : register(t1);
Texture2D<float4> wallpaper : register(t2);
Texture2D<float4> tipPixels : register(t3);
Texture2D<float4> liveInk : register(t4);
SamplerState linearEdge : register(s0);
cbuffer Layout : register(b0) {
    float4 canvas;       // width, height, window-fit scale xy
    float4 crop;         // texture-space origin xy and extent xy
    float4 view;         // zoom origin xy, visible span, corner radius
    float4 click;        // captured coord xy, age [0,1], ring radius
    float4 cam;          // bubble center px, radius, mirror (+1/-1)
    float4 misc;         // camera aspect crop xy, style, ink (0 none, 1 screen, 2 white)
    float4 layerCenter;  // video midpoint xy
    float4 paperBox;     // background origin and extent, in canvas fractions
    float4 safeArea;     // texture center bounds, to avoid adjacent pixels on a crop
};
struct Vertex { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };
Vertex quad(uint id : SV_VertexID) {
    Vertex v;
    v.uv = float2((id << 1) & 2, id & 2);
    v.position = float4(v.uv * float2(2,-2) + float2(-1,1), 0, 1);
    return v;
}
float roundedBox(float2 coord, float2 halfSize, float radius) {
    float2 d = abs(coord) - halfSize + radius;
    return min(max(d.x,d.y),0.) + length(max(d,0.)) - radius;
}
// Both the live capture and studio use the same projection. The foreground
// crop, pointer, and masks stay in the coordinates of the original picture.
float3 frameLayer(float2 uv,float3 rgb) {
    float2 res=canvas.xy;
    float2 delta=(uv-layerCenter.xy)*res;
    float2 halfSize=canvas.zw*res*.5;
    float dist=roundedBox(delta,halfSize,view.w);
    if(dist<=-.5)return rgb;
    float3 back=float3(9.,12.,17.)/255.;
    if(misc.z>.5) {
        float2 paper=(uv-paperBox.xy)/paperBox.zw;
        if(all(paper>=0.) && all(paper<=1.)) {
            if(misc.z>2.5 && misc.z<4.5) {
                back=wallpaper.SampleLevel(linearEdge,paper,0).rgb;
            } else if(misc.z<2.5) {
                float t=saturate(paper.x*.76+paper.y*.42);
                float3 a=float3(.06,.25,.31),b=float3(.28,.73,.67),c=float3(.78,.91,.73);
                if(misc.z>1.5){a=float3(.23,.22,.49);b=float3(.55,.59,.94);c=float3(1.,.76,.69);}
                back=lerp(lerp(a,b,t),c,smoothstep(.42,1.15,t));
            }
        }
        float shade=roundedBox(delta-float2(0,res.y*.013),halfSize,view.w);
        back*=1.-.33*exp(-max(0.,shade)/max(1.,res.y*.017));
        back=lerp(back,1.,.38*saturate(1.6-abs(dist)));
    }
    return lerp(back,rgb,saturate(.5-dist));
}
float4 composite(Vertex v) : SV_TARGET {
    const float2 res = canvas.xy;
    float2 p = v.position.xy;
    float2 at = (v.uv - layerCenter.xy) / canvas.zw + .5;
    float2 src = view.xy + at * view.z;
    float2 tex = clamp(crop.xy + src * crop.zw, safeArea.xy, safeArea.zw);
    float3 rgb = source.Sample(linearEdge,tex).rgb;
    if (click.z >= 0.) {
        float d = length((src - click.xy) / view.z * canvas.zw * res);
        float r = click.w * (1. - (1. - click.z) * (1. - click.z)) + 2.;
        float rim = abs(d - r);
        float glow = saturate((r-d)*.45) * .18;
        rgb = lerp(rgb,float3(.015,.18,.17),saturate(3.8 - rim) * .32 * (1.-click.z));
        rgb = lerp(rgb,float3(.28,1.,.82),(saturate(2.1-rim)*.87 + glow)*(1.-click.z));
    }
    // The interactive windows are excluded from WGC. Ink follows the source
    // through area crops and zoom, before the video frame, wallpaper and camera.
    if (misc.w > .5) {
        float4 mark = liveInk.SampleLevel(linearEdge,src,0);
        float3 paper = misc.w > 1.5 ? float3(1.,1.,1.) : rgb;
        rgb = mark.rgb + paper * (1. - mark.a);
    }
    rgb = frameLayer(v.uv,rgb);
    if (cam.z > 0.) {
        float2 u = (p-cam.xy) / cam.z;
        float d = length(p-cam.xy)-cam.z;
        float2 cuv = u * float2(cam.w,1.) * misc.xy * .5 + .5;
        float3 face = camera.SampleLevel(linearEdge,cuv,0).rgb;
        rgb = lerp(rgb,0.,.24*saturate(1.-(length(p-cam.xy-float2(0,cam.z*.05))-cam.z)/(cam.z*.14)));
        rgb = lerp(rgb,1.,saturate(cam.z*.023+1.-d));
        rgb = lerp(rgb,face,saturate(.5-d));
    }
    return float4(rgb,1.);
}
// Studio overlays run on the final timeline, including interpolated frames.
// The opaque covers deliberately have no translucent pixels at their edges.
cbuffer Focus : register(b1) {
    float2 origin; float span; uint coverCount;
    float2 cursorPos; float cursorRadius; float cursorShape;
    float2 tipPos; float tipSize; float pulseAge;
    float2 pulsePos; float2 cursorPad;
    float4 tint;
    float4 tipArt;
    float4 covers[32];
};
float3 sharpen(float2 uv) {
    float3 s=source.SampleLevel(linearEdge,uv,0.).rgb;
    // A small, bounded high-pass keeps small UI lettering legible at 2x–4x.
    float2 h=1./misc.xy;
    float3 around=source.SampleLevel(linearEdge,uv+float2(0,h.y),0).rgb
        +source.SampleLevel(linearEdge,uv-float2(0,h.y),0).rgb
        +source.SampleLevel(linearEdge,uv+float2(h.x,0),0).rgb
        +source.SampleLevel(linearEdge,uv-float2(h.x,0),0).rgb;
    return s+clamp((s-.25*around)*.72*(1.-span),-.045,.045);
}
// Signed distance to a seven-edge cursor with its hotspot at the origin.
float arrowDistance(float2 q) {
    const float2 points[7]={float2(0.,0.),float2(.045,.875),float2(.275,.66),
        float2(.46,1.),float2(.625,.905),float2(.44,.565),float2(.765,.555)};
    bool within=false;
    float nearest=4.;
    [unroll]for(int i=0;i<7;++i) {
        float2 a=points[i],b=points[i==6?0:i+1];
        float2 d=b-a,rel=q-a;
        float2 offset=rel-d*saturate(dot(d,rel)/dot(d,d));
        nearest=min(nearest,dot(offset,offset));
        if((q.y<a.y)!=(q.y<b.y) && q.x<a.x+rel.y*d.x/d.y)within=!within;
    }
    return sqrt(nearest)*(within?-1.:1.);
}
float3 cursorSymbol(float3 pixel,float2 q,float size) {
    if(any(abs(q) > size*1.4+3.))return pixel;
    bool dotShape=cursorShape>3.5;
    float dist=dotShape?length(q)-.26*size:arrowDistance(q/size)*size;
    float outline=max(1.,.061*size);
    float3 dark=float3(.055,.14,.158);
    float3 light=float3(.995,1.,1.);
    float3 fill=cursorShape<1.5?dark:(cursorShape<2.5?light:tint.rgb);
    float3 border=cursorShape<1.5?light:dark;
    pixel=lerp(pixel,border,saturate(outline+.5-dist));
    return lerp(pixel,fill,saturate(.5-dist));
}
float4 studioPixel(float2 at) {
    float2 p=origin+span*at;
    [loop]for(uint i=0;i<coverCount;i++) {
        float4 r=covers[i];
        float2 pad=2./misc.xy;
        if(all(p>=r.xy-pad)&&all(p<=r.zw+pad))return float4(.034,.075,.091,1.);
    }
    float3 c=sharpen(p);
    if(cursorRadius>0.) {
        float dist=length((p-cursorPos)*misc.xy)/span;
        c=lerp(c,tint.rgb,.29*saturate(cursorRadius-dist));
        c=lerp(c,tint.rgb,.93*saturate(max(1.7,cursorRadius*.087)+.6-abs(cursorRadius-dist)));
    }
    if(pulseAge>=0.) {
        float side=min(misc.x,misc.y);
        float dist=length((p-pulsePos)*misc.xy)/span;
        float radius=side*(.014+.058*pulseAge*(2.-pulseAge));
        float ring=saturate(max(1.,side*.0024)+.5-abs(dist-radius));
        c=lerp(c,tint.rgb,(1.-pulseAge)*ring);
    }
    if(tipSize>0.) {
        float2 q=(p-tipPos)*misc.xy/span;
        if(cursorShape>4.5) {
            // Premultiplied icon, uniform fit and a normalized click hotspot.
            float2 size=tipSize*tipArt.xy/max(1.,max(tipArt.x,tipArt.y));
            float2 tex=q/size+tipArt.zw;
            if(all(tex>=0.) && all(tex<1.)) {
                float minSide=min(canvas.x*canvas.z/misc.x,canvas.y*canvas.w/misc.y);
                float level=log2(max(tipArt.x,tipArt.y)/max(.1,tipSize*minSide));
                float4 icon=tipPixels.SampleLevel(linearEdge,tex,max(level,0.));
                c=icon.rgb+c*(1.-icon.a);
            }
        } else c=cursorSymbol(c,q,tipSize);
    }
    return float4(c,1.);
}
float4 studioFrame(Vertex v):SV_TARGET {
    if(misc.z<.5 && all(canvas.zw>=.99999))return studioPixel(v.uv);
    float2 at=(v.uv-layerCenter.xy)/canvas.zw+.5;
    float3 rgb=0.;
    if(all(at>=0.) && all(at<=1.))rgb=studioPixel(at).rgb;
    return float4(frameLayer(v.uv,rgb),1.);
}
// BT.709 limited range, chroma centered over each 2x2 group of pixels.
float y709(float3 rgb) {
    return (16. + 219.*dot(rgb,float3(.2126,.7152,.0722)))/255.;
}
float2 uv709(float3 rgb) {
    return (128. + 224.*float2(dot(rgb,float3(-.114572,-.385428,.5)),
                                dot(rgb,float3(.5,-.454153,-.045847))))/255.;
}
float planeY(Vertex v) : SV_TARGET {
    return y709(source.Load(int3(v.position.xy,0)).rgb);
}
float2 planeUV(Vertex v) : SV_TARGET {
    return uv709(source.SampleLevel(linearEdge,v.uv,0).rgb);
}
float packed(Vertex v) : SV_TARGET {
    uint2 xy = (uint2)v.position.xy;
    if (xy.y < (uint)canvas.y) return y709(source.Load(int3(xy,0)).rgb);
    xy.y -= (uint)canvas.y;
    float2 uv = float2((xy.x & ~1u)+1,xy.y*2+1) / canvas.xy;
    float2 val = uv709(source.SampleLevel(linearEdge,uv,0).rgb);
    return (xy.x & 1) == 0 ? val.x : val.y;
}
