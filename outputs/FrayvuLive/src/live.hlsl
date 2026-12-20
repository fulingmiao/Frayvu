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
        // Interpolate the coarser solution within a surface. Still compare
        // with individual neighbours on either side of a motion boundary.
        if(fast<.5 && best.z>.004){
            float2 smooth=cell(.5*v.p.xy-.5);
            if(length(smooth-predicted)>.23*unit)vote(a,b,predicted,smooth,unit,best);
        }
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
// A single scanline of costs covers both directions, including aliases
// separated by a whole line of text. Read back only the scores, not pixels.
float shiftCost(V v):SV_TARGET {
    float d=floor(v.p.x)-midOld.a.z;
    float2 axis=midOld.a.xy;
    if(d==0 || abs(d)>dot(axis,size)*.333)return 1;
    float2 delta=axis*d*inv;
    float raw=0,cost=0,valid=0,total=0;
    [loop]for(uint j=0u;j<216u;j++){
        float2 p=(float2(j%18u,j/18u)+frac(float2(.3819,.7432)*j+.311))/float2(18,12);
        float2 q=(floor(p*size)+.5)*inv;
        float3 a=A(q,0),b=B(q,0);
        float before=err(a,b);
        if(before>=.055)total++;
        if(!inside(q+delta) || !inside(q-delta))continue;
        // A moving object may have a wide uniform interior. Penalize
        // candidates that align only its changing edges and miss the body.
        cost+=.052*(min(.15,err(A(q,1.65),B(q+delta,1.65)))+
                    min(.15,err(B(q,1.65),A(q-delta,1.65))));
        if(before<.055)continue;
        valid++;
        raw+=min(.34,before);
        cost+=min(.34,err(a,B(q+delta,0)))+min(.34,err(b,A(q-delta,0)));
    }
    if(valid<14 || valid<total*.42)return 1;
    return cost/max(.001,2*raw)+.022*(1-valid/max(1.,total));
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
    float quality=e*.33+coarseError*.67+bias;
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
    [branch] if(hasPose<-.5){
        // Interpolate the light, anchoring fine detail to one exposure.
        float3 lo=A(uv,3),hi=B(uv,3);
        float3 detail=phase<.5 ? ra-lo : rb-hi;
        return float4(lerp(lo,hi,phase)+detail,1);
    }
    [branch] if(hasPose>1.5){
        float2 motion=midOld.a.xy*inv;
        float2 x=uv-phase*motion,y=uv+(1-phase)*motion;
        float3 ca=A(x,0),cb=B(y,0);
        // Fixed headers and side panels keep their native pixels. Compare
        // a neighbourhood so two white gaps cannot erase a scrolling glyph.
        float held=err(ra,rb)+err(A(uv,2),B(uv,2))+err(A(uv,3.8),B(uv,3.8));
        float moved=err(ca,cb)+err(A(x,2),B(y,2))+err(A(x,3.8),B(y,3.8));
        // A moving stroke may land exactly in the gap between its two
        // original locations. Preserve it when both projected samples and
        // the nearby moving texture agree.
        if(held<.028 && moved>.031){
            float near=err(A(uv+motion*.5,0),B(uv+motion*.5,0))+
                       err(A(uv-motion*.5,0),B(uv-motion*.5,0));
            if(near<.06 || err(ca,cb)>.016)return float4(rb,1);
        }
        if(!inside(x))return float4(cb,1);
        if(!inside(y))return float4(ca,1);
        [branch] if(moved>.04) {
            // A fixed toolbar can hide the origin of one sample. Prefer the
            // exposed side instead of dragging the toolbar into the page.
            float fromA=err(ca,B(x,0))+err(A(x,2),B(x,2))+err(A(x,4),B(x,4));
            float fromB=err(cb,A(y,0))+err(A(y,2),B(y,2))+err(A(y,4),B(y,4));
            if(fromA<.025 && fromB<.025 && held<.065)return float4(rb,1);
            if(fromB<.035 && fromA>fromB+.05)return float4(ca,1);
            if(fromA<.035 && fromB>fromA+.05)return float4(cb,1);
        }
        float weight=lerp(phase,step(.5,phase),smoothstep(.07,.28,err(ca,cb)));
        return float4(lerp(ca,cb,weight),1);
    }
    float raw=err(ra,rb);
    float2 a=uv,b=uv;
    if(hasPose>.5){a=project(uv,toOld);b=project(uv,toNew);}
    float2 pos=v.p.xy;
    // Trust the intermediate camera only when it explains the background.
    // Local objects use the unrotated estimate as another candidate.
    float2 middle=hasPose>.5 && phase!=.5?project(uv,midOld)*size:pos;
    float2 initial=pos/spacing;
    float4 d=vectors.SampleLevel(edges,initial/grid,0);
    if(phase!=.5)initial=(middle+(.5-phase)*d.xy)/spacing;
    float4 nearest=vectors.SampleLevel(edges,(floor(initial)+.5)/grid,0);
    if(raw<.003 && d.w<.0035 && dot(d.xy,d.xy)<.25 && hasPose<.5)return float4(rb,1);
    float4 best=float4(phase<.5?ra:rb,1.);
    if(hasPose>.5)resolve(a,b,0,.002,best);
    resolve(a,b,nearest.xy,nearest.z*.38,best);
    if(length(d.xy-nearest.xy)>.3)resolve(a,b,d.xy,d.z*.36+.001,best);
    [branch] if(phase!=.5 && hasPose>.5 && best.w>.014 && fast<.5){
        float4 local=vectors.SampleLevel(edges,initial/grid,0);
        resolve(a,b,local.xy,local.z*.38+.001,best);
    }
    [branch] if(fast<.5 && best.w>.027){
        float2 first=floor(initial-.5);
        [unroll] for(int k=0;k<4;k++){
            float2 p=first+float2(k%2,k/2);
            float4 z=vectors.SampleLevel(edges,(p+.5)/grid,0);
            if(length(z.xy-nearest.xy)>.6)
                resolve(a,b,z.xy,.43*z.z+.006*length(p+.5-initial),best);
        }
    }
    // Fixed HUD: require stable neighbourhood or stable local contrast as
    // well as matching color. Merely matching a sky pixel is not enough.
    if(raw<.028) {
        float2 u=float2(inv.x,0)*1.5,vv=float2(0,inv.y)*1.5;
        float3 aa=A(uv+u,0),ab=A(uv-u,0),ac=A(uv+vv,0),ad=A(uv-vv,0);
        float surround=(err(aa,B(uv+u,0))+err(ab,B(uv-u,0))+err(ac,B(uv+vv,0))+err(ad,B(uv-vv,0)))*.25;
        float contrast=max(max(err(ra,aa),err(ra,ab)),max(err(ra,ac),err(ra,ad)));
        if((surround<.011 && (contrast>.025 || best.w>.023 || err(best.rgb,rb)<.036)) ||
           (raw<.012 && contrast>.12 && surround<.065))return float4(lerp(ra,rb,phase),1);
    }
    if(best.w>.20 && hasPose<.5 && raw<best.w*.55)return float4(phase<.5?ra:rb,1);
    return float4(best.rgb,1);
}
