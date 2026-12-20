// The input textures stay on the GPU. UV coordinates always refer to the
// actual content, without borders or title bar. Flow is in source pixels.
Texture2D<float4> older : register(t0);
Texture2D<float4> newer : register(t1);
Texture2D<float4> vectors : register(t2);
SamplerState edges : register(s0);
struct Lens { float4 a,b,c; };
cbuffer Setup : register(b0) {
    float2 size; float2 inv;
    float2 grid; float spacing; float phase;
    float lod; float coarse; float hasPose; float fast;
    Lens toOld,toNew;
    Lens midOld,midNew;
};
struct V {float4 p:SV_POSITION;float2 uv:TEXCOORD;};
V screenVS(uint id:SV_VertexID){
    V f;
    f.uv=float2((id<<1)&2,id&2);
    f.p=float4(f.uv*float2(2,-2)+float2(-1,1),0,1);
    return f;
}
float3 A(float2 uv,float level){return older.SampleLevel(edges,uv,level).rgb;}
float3 B(float2 uv,float level){return newer.SampleLevel(edges,uv,level).rgb;}
float err(float3 x,float3 y){return dot(abs(x-y),float3(.254,.574,.172));}
float2 project(float2 uv,Lens m) {
    float3 ray=float3((uv-.5)*size*inv.x,m.a.w);
    float2 t=float2(dot(m.a.xyz,ray),dot(m.b.xyz,ray));
    return .5+t*m.b.w*size.x*inv/max(.02,dot(m.c.xyz,ray));
}
bool inside(float2 uv) {return all(abs(uv-.5)<.5);}
float2 cell(float2 p){return vectors.SampleLevel(edges,(p+.5)/grid,0).xy;}
float sampleCost(float2 a,float2 b,float2 offs) {
    return min(.32,err(A(a+offs,lod),B(b+offs,lod)));
}
// A small cross covers two texture axes. At finer levels diagonal comparisons
// distinguish objects whose leading edges have similar brightness.
float score(float2 a,float2 b,float2 residual,float scale) {
    float2 r=.5*residual*inv;
    a-=r;b+=r;
    float2 u=float2(inv.x,0)*scale*2.12,v=float2(0,inv.y)*scale*2.12;
    float s=2*sampleCost(a,b,0)+sampleCost(a,b,u)+sampleCost(a,b,-u)
            +sampleCost(a,b,v)+sampleCost(a,b,-v);
    if(fast<.5){
        s+=sampleCost(a,b,u+v)+sampleCost(a,b,u-v)
           +sampleCost(a,b,v-u)+sampleCost(a,b,-v-u);
        s*=.1;
    }else s/=6.;
    float2 overshoot=max(0.,max(abs(a-.5),abs(b-.5))-.5)*size/scale;
    return s+min(.2,(overshoot.x+overshoot.y)*.035);
}
void vote(float2 a,float2 b,float2 prediction,float2 d,float unit,inout float3 best) {
    float prior=.00023*min(7.,length(d-prediction)/unit)+.000028*length(d)/unit;
    float e=score(a,b,d,unit)+prior;
    if(e<best.z) best=float3(d,e);
}
float4 locate(V v):SV_TARGET{
    float2 uv=min(v.p.xy*spacing*inv,1-.5*inv);
    float unit=exp2(lod);
    float2 a=uv,b=uv;
    if(hasPose>.5){ a=project(uv,midOld);b=project(uv,midNew); }
    float2 global=(b-a)*size;
    float staticCost=score(uv,uv,0,unit);
    float2 c=floor(.5*v.p.xy);
    float2 predicted=coarse>.5?float2(0,0):cell(c);
    float3 best=float3(-global,staticCost+.00025*min(length(predicted)/unit,4.));
    if(staticCost<.002 && dot(predicted,predicted)<.5 && hasPose<.5) return float4(0,0,staticCost,staticCost);
    if(hasPose>.5){
        if(!inside(a)||!inside(b)) return float4(0,0,.002,staticCost);
        vote(a,b,predicted,0,unit,best);
    }
    if(coarse<.5){
        vote(a,b,predicted,predicted,unit,best);
        [loop] for(int s=0;s<4;s++){
            float2 k=float2(s==0?-1:(s==1?1:0),s==2?-1:(s==3?1:0));
            float2 alt=cell(c+k);
            if(length(alt-predicted)>.48*unit)vote(a,b,predicted,alt,unit,best);
        }
    }
    if(best.z>.003 || coarse>.5){
        uint radius=coarse>.5?4u:2u;
        [loop] for(uint stride=radius;stride>0u;stride>>=1u){
            float2 center=best.xy;
            [loop] for(uint k=0u;k<9u;k++){
                if(k==4 || (fast>.5 && stride==2 && coarse<.5 && (k%2u)==0u))continue;
                float2 d=center+unit*stride*(float2(k%3u,k/3u)-1.);
                vote(a,b,predicted,d,unit,best);
            }
        }
    }
    if(lod<.1 && fast<.5 && best.z>.009){
        float2 center=best.xy;
        [unroll]for(int i=0;i<4;i++){
            float2 d=center+.5*float2(i==0?1:(i==1?-1:0),i==2?1:(i==3?-1:0));
            vote(a,b,predicted,d,unit,best);
        }
    }
    return float4(best,staticCost);
}
float4 realFrame(V v):SV_TARGET {return float4(B(v.uv,0),1);}
float4 badge(V v):SV_TARGET {
    float2 d=abs(v.uv-.5)*size-.5*size+7;
    clip(7-length(max(d,0.)));
    return float4(B(v.uv,0),1);
}
// Evaluate competing motion hypotheses in full resolution. At disocclusions
// prefer the single valid source; do not smear an object over both surfaces.
void resolve(float2 a0,float2 b0,float2 offset,float bias,inout float4 best) {
    float2 a=a0-offset*phase*inv,b=b0+offset*(1-phase)*inv;
    bool la=inside(a),lb=inside(b);
    if(!la && !lb)return;
    float3 l=A(a,0),r=B(b,0);
    float e=err(l,r);
    float coarseError=err(A(a,1.25),B(b,1.25));
    float quality=e*.6+coarseError*.4+bias;
    if(!la || !lb)quality=bias+.048;
    if(quality<best.w) {
        float use=lerp(phase,step(.5,phase),smoothstep(.075,.235,e*.5+coarseError*.5));
        if(!la)use=1;if(!lb)use=0;
        best=float4(lerp(l,r,use),quality);
    }
}
float4 synth(V v):SV_TARGET {
    float2 uv=v.uv;
    float3 ra=A(uv,0),rb=B(uv,0);
    float raw=err(ra,rb);
    float2 a=uv,b=uv;
    if(hasPose>.5){a=project(uv,toOld);b=project(uv,toNew);}
    float2 pos=v.p.xy;
    float2 initial=pos/spacing;
    float4 d=vectors.SampleLevel(edges,initial/grid,0);
    if(phase!=.5)initial=(pos+(.5-phase)*d.xy)/spacing;
    float4 nearest=vectors.SampleLevel(edges,(floor(initial)+.5)/grid,0);
    if(raw<.003 && d.w<.0035 && dot(d.xy,d.xy)<.25 && hasPose<.5)return float4(rb,1);
    float4 best=float4(phase<.5?ra:rb,1.);
    if(hasPose>.5)resolve(a,b,0,.002,best);
    resolve(a,b,nearest.xy,nearest.z*.22,best);
    if(length(d.xy-nearest.xy)>.3)resolve(a,b,d.xy,d.z*.21+.002,best);
    [branch] if(fast<.5 && best.w>.027){
        float2 first=floor(initial-.5);
        [unroll] for(int k=0;k<4;k++){
            float2 p=first+float2(k%2,k/2);
            float4 z=vectors.SampleLevel(edges,(p+.5)/grid,0);
            if(length(z.xy-nearest.xy)>.6)
                resolve(a,b,z.xy,.27*z.z+.004*length(p+.5-initial),best);
        }
    }
    // Fixed HUD: require stable neighbourhood or stable local contrast as
    // well as matching color. Merely matching a sky pixel is not enough.
    if(raw<.028) {
        float2 u=float2(inv.x,0)*1.5,vv=float2(0,inv.y)*1.5;
        float3 aa=A(uv+u,0),ab=A(uv-u,0),ac=A(uv+vv,0),ad=A(uv-vv,0);
        float surround=(err(aa,B(uv+u,0))+err(ab,B(uv-u,0))+err(ac,B(uv+vv,0))+err(ad,B(uv-vv,0)))*.25;
        float contrast=max(max(err(ra,aa),err(ra,ab)),max(err(ra,ac),err(ra,ad)));
        if(surround<.011 || (raw<.012 && contrast>.12 && surround<.065))return float4(lerp(ra,rb,phase),1);
    }
    if(best.w>.20 && hasPose<.5 && raw<best.w*.55)return float4(phase<.5?ra:rb,1);
    return float4(best.rgb,1);
}
