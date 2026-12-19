// QingFrame: the capture texture remains on the GPU through composition and conversion.
// Pixel coordinates are relative to the output, not to a DPI-virtualized desktop.
Texture2D<float4> source : register(t0);
Texture2D<float4> camera : register(t1);
SamplerState linearEdge : register(s0);
cbuffer Layout : register(b0) {
    float4 canvas;       // width, height, window-fit scale xy
    float4 crop;         // texture-space origin xy and extent xy
    float4 view;         // zoom origin xy, visible span, corner radius
    float4 click;        // captured coord xy, age [0,1], ring radius
    float4 cam;          // bubble center px, radius, mirror (+1/-1)
    float4 misc;         // camera aspect crop xy, style, reserved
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
float4 composite(Vertex v) : SV_TARGET {
    const float2 res = canvas.xy;
    float2 p = v.position.xy;
    float2 at = (v.uv - .5) / canvas.zw + .5;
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
    float2 delta = p - res*.5;
    float2 halfSize = canvas.zw*res*.5;
    float dist = roundedBox(delta,halfSize,view.w);
    float3 back = float3(.035,.047,.065);
    if (misc.z > .5) {
        float t = saturate(v.uv.x*.76 + v.uv.y*.42);
        float3 a = float3(.06,.25,.31), b = float3(.28,.73,.67), c = float3(.78,.91,.73);
        if (misc.z > 1.5) {a=float3(.23,.22,.49); b=float3(.55,.59,.94); c=float3(1.,.76,.69);}
        back = lerp(lerp(a,b,t),c,smoothstep(.42,1.15,t));
        float shade = roundedBox(delta-float2(0,res.y*.013),halfSize,view.w);
        back *= 1.-.33*exp(-max(0.,shade)/max(1.,res.y*.017));
        back = lerp(back,1.,.38*saturate(1.6-abs(dist)));
    }
    rgb = lerp(back,rgb,saturate(.5-dist));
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
    float2 cursorPos; float cursorRadius; float unused;
    float4 covers[32];
};
float3 sharpen(float2 uv) {
    float3 s=source.SampleLevel(linearEdge,uv,0.).rgb;
    // A small, bounded high-pass keeps small UI lettering legible at 2x–4x.
    float2 h=1./canvas.xy;
    float3 around=source.SampleLevel(linearEdge,uv+float2(0,h.y),0).rgb
        +source.SampleLevel(linearEdge,uv-float2(0,h.y),0).rgb
        +source.SampleLevel(linearEdge,uv+float2(h.x,0),0).rgb
        +source.SampleLevel(linearEdge,uv-float2(h.x,0),0).rgb;
    return s+clamp((s-.25*around)*.72*(1.-span),-.045,.045);
}
float4 studioFrame(Vertex v):SV_TARGET {
    float2 p=origin+span*v.uv;
    [loop]for(uint i=0;i<coverCount;i++) {
        float4 r=covers[i];
        float2 pad=2./canvas.xy;
        if(all(p>=r.xy-pad)&&all(p<=r.zw+pad))return float4(.034,.075,.091,1.);
    }
    float3 c=sharpen(p);
    if(cursorRadius>0.) {
        float dist=length((p-cursorPos)*canvas.xy)/span;
        c=lerp(c,float3(1.,.78,.11),.29*saturate(cursorRadius-dist));
        c=lerp(c,float3(1.,.77,.14),.93*saturate(max(1.7,cursorRadius*.087)+.6-abs(cursorRadius-dist)));
    }
    return float4(c,1.);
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

