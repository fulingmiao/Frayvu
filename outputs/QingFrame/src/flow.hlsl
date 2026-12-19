// File-to-file interpolation. Each vector connects positions in the two real
// frames straddling the output time. All coordinates are in pixels at this mip.
Texture2D<float4> first : register(t0);
Texture2D<float4> last : register(t1);
Texture2D<float4> field : register(t2);
SamplerState bilinear : register(s0);
struct Displacement {float4 rect; float4 offset; float4 color;};
cbuffer Params : register(b0) {
    float2 fullSize;
    float mip;
    float fraction;
    float2 priorGrid;
    float hasPrior;
    float tile;
    int tracked;
    int2 scroll;
    int layered; // Multi-depth movement without a reliable global camera model
    Displacement objects[10];
}
struct V { float4 p:SV_POSITION; float2 uv:TEXCOORD0; };
float3 getA(float2 q,float level) {return first.SampleLevel(bilinear,q,level).rgb;}
float3 getB(float2 q,float level) {return last.SampleLevel(bilinear,q,level).rgb;}
float diff(float3 a,float3 b) {return dot(abs(a-b),float3(.26,.56,.18));}
float2 lookup(float2 grid) {return field.SampleLevel(bilinear,grid,0).xy;}
float4 original(V v):SV_TARGET {
    return float4(getB(v.uv,0),1.);
}
// Truncated block SAD. Sample a larger patch at coarse levels. An out-of-bounds
// penalty prevents a moving edge from getting stuck in the border's clamp color.
float cost(float2 center,float2 d,float2 stepUV,float priorCost) {
    float2 halfMotion=.5*d*stepUV;
    float2 displacement=max(float2(0.,0.),abs(center-.5)+abs(halfMotion)-.5);
    float score=priorCost + dot(displacement/stepUV,float2(.024,.024));
    [unroll] for(int j=0;j<4;j++) {
        [unroll] for(int i=0;i<4;i++) {
            float2 q=center+stepUV*(float2(i,j)-1.5)*2.65;
            float3 x=getA(q-halfMotion,mip);
            float3 y=getB(q+halfMotion,mip);
            score+=min(.43,diff(x,y))*.0625;
        }
    }
    return score;
}
void offer(float2 center,float2 stepUV,float2 d,float2 prediction,inout float3 best) {
    float bias=.00008*length(d)+.00065*min(6.,length(d-prediction));
    float e=cost(center,d,stepUV,bias);
    if (e<best.z) best=float3(d,e);
}
// Coarse-to-fine motion at the midpoint. The previous level supplies both the
// local estimate and neighbors, so small details can follow a larger surface.
float4 estimate(V v):SV_TARGET {
    float2 stepUV=exp2(mip)/fullSize;
    float2 center=min((v.p.xy*tile)*stepUV,1.-.5*stepUV);
    float2 parent=(floor(v.p.xy*.5)+.5)/priorGrid;
    float2 prediction=0.;
    if (hasPrior>.5) prediction=round(lookup(parent)*2.);
    float baseline=cost(center,0.,stepUV,0.);
    if (baseline<.004 && dot(prediction,prediction)<.7) return float4(0.,0.,baseline,baseline);
    float3 best=float3(0.,0.,baseline+min(length(prediction)*.0005,.003));
    if (hasPrior>.5) {
        offer(center,stepUV,prediction,prediction,best);
        [loop] for (int n=0;n<4;n++) {
            float2 offset=float2(n==0?1:(n==1?-1:0),n==2?1:(n==3?-1:0));
            float2 alt=round(lookup(parent+offset/priorGrid)*2.);
            if (any(alt!=prediction)) offer(center,stepUV,alt,prediction,best);
        }
    }
    if (best.z>.0025 || !hasPrior) {
        [loop] for(uint radius=(hasPrior>.5?2u:4u);radius>=1u;radius>>=1) {
            float2 basis=best.xy;
            [loop] for(uint n=0u;n<9u;n++) {
                if (n==4) continue;
                float2 pos=basis+(float2(n%3u,n/3u)-1.)*radius;
                offer(center,stepUV,pos,prediction,best);
            }
        }
    }
    if (mip<.5 && best.z>.006) {
        float2 basis=best.xy;
        [loop] for (int n=0;n<4;n++) {
            float2 sub=float2(n==0?.5:(n==1?-.5:0),n==2?.5:(n==3?-.5:0));
            offer(center,stepUV,basis+sub,prediction,best);
        }
    }
    if (baseline<.004 && best.z>baseline*.85) best=float3(0.,0.,baseline);
    return float4(best,baseline);
}

float4 vectorAt(float2 cell) {
    return field.SampleLevel(bilinear,(cell+.5)/priorGrid,0);
}
void testVector(float2 uv,float4 data,float weight,inout float4 outputValue) {
    float2 d=data.xy/fullSize;
    float3 left=getA(uv-d*fraction,0);
    float3 right=getB(uv+d*(1.-fraction),0);
    float mismatch=diff(left,right);
    float score=mismatch + .16*data.z + weight;
    if(layered!=0) {
        float2 qa=uv-d*fraction,qb=uv+d*(1.-fraction);
        float2 margin=max(abs(qa-.5),abs(qb-.5));
        float e=diff(getA(qa,1.6),getB(qb,1.6));
        score=.64*mismatch+.36*e+.46*data.z+weight*1.28;
        if(any(margin>.5))score+=.24;
    }
    if (score<outputValue.w) {
        float use=fraction;
        // When a surface is only visible in one real frame, avoid a long cross-fade.
        if (mismatch>.14) use=lerp(fraction,step(.5,fraction),smoothstep(.14,.35,mismatch));
        outputValue=float4(lerp(left,right,use),score);
    }
}
float colorError(float3 a,float3 b) {return dot(abs(a-b),float3(1.,1.,1.));}
float4 interpolate(V v):SV_TARGET {
    float2 uv=v.uv;
    float3 a=getA(uv,0),b=getB(uv,0);
    // Explicit foreground correspondences bridge distances larger than the
    // object itself. Vacated pixels use the background visible in the other sample.
    float4 provision=0.;
    [loop] for(int i=0;i<tracked;i++) {
        float4 rect=objects[i].rect;
        float2 d=objects[i].offset.xy;
        float2 p=v.p.xy;
        float2 q=p-d*fraction;
        bool start=all(p>=rect.xy) && all(p<rect.zw);
        bool end=all(p-d>=rect.xy) && all(p-d<rect.zw);
        if (objects[i].color.w>.5) {
            float3 fg=objects[i].color.rgb;
            bool oldHit=start && colorError(a,fg)<.19;
            bool newHit=end && colorError(b,fg)<.19;
            float2 q0=p-round(d*fraction);
            if (all(q0>=rect.xy) && all(q0<rect.zw)) {
                float2 uv0=q0/fullSize,uv1=(q0+d)/fullSize;
                float3 aa=getA(uv0,0),bb=getB(uv1,0);
                bool matchA=colorError(aa,fg)<.19;
                bool matchB=colorError(bb,fg)<.19;
                if (matchA && matchB) return float4(lerp(aa,bb,fraction),1.);
                if (diff(aa,bb)<.115 || objects[i].offset.z>.5) {
                    // Text and the outline can have a different color from their
                    // moving surface. Confirm nearby support before taking them.
                    bool nearSurface=false,nearA=false,nearB=false;
                    [unroll] for(int k=0;k<4;k++) {
                        float2 off=float2(k==0?7:(k==1?-7:0),k==2?7:(k==3?-7:0))/fullSize;
                        bool sa=colorError(getA(uv0+off,0),fg)<.16;
                        bool sb=colorError(getB(uv1+off,0),fg)<.16;
                        nearA=nearA || sa;nearB=nearB || sb;nearSurface=nearSurface||(sa&&sb);
                    }
                    if (nearSurface && diff(aa,bb)<.115) provision=float4(lerp(aa,bb,fraction),.95);
                    else if (objects[i].offset.z>.5 && nearA!=nearB && provision.w<.6) provision=float4(nearA?aa:bb,.6);
                }
                if ((matchA||matchB) && provision.w<.7) provision=float4(matchA?aa:bb,.7);
            }
            if (oldHit!=newHit && provision.w<.3) provision=float4(oldHit?b:a,.3);
            continue;
        }
        if (all(q>=rect.xy) && all(q<rect.zw)) {
            float3 x=getA(q/fullSize,0);
            float3 y=getB((q+d)/fullSize,0);
            if (diff(x,y)<.145) return float4(lerp(x,y,fraction),1.);
        }
        if (start && !end) return float4(b,1.);
        if (end && !start) return float4(a,1.);
    }
    if (provision.w>.31) return float4(provision.xyz,1.);
    if (any(scroll!=0)) {
        float2 motion=float2(scroll);
        float2 qa=uv-round(motion*fraction)/fullSize;
        float2 qb=qa+motion/fullSize;
        float3 x=getA(qa,0),y=getB(qb,0);
        float stable=diff(a,b), aligned=diff(x,y);
        float activity=diff(x,getB(qa,0))+diff(y,getA(qb,0));
        if (all(qa>0.) && all(qa<1.) && all(qb>0.) && all(qb<1.)) {
            float2 grid0=v.p.xy/tile;
            float here=vectorAt(floor(grid0)).w;
            if (aligned<.115 && (stable>.022 || activity>.055 || here>.021))
                return float4(lerp(x,y,fraction),1.);
            if (stable<.022) return float4(lerp(a,b,fraction),1.);
            if (aligned<stable) return float4(fraction<.5?x:y,1.);
        } else {
            if (stable<.022 && activity<.045) return float4(a,1.);
            return float4(any(qa<=0.) || any(qa>=1.)?y:x,1.);
        }
    }
    float base=diff(a,b);
    float2 grid=v.p.xy/tile;
    float4 lead=vectorAt(floor(grid));
    if (base<.012 && (lead.w<.014 || length(lead.xy)<.6)) return float4(lerp(a,b,fraction),1.);
    if (abs(fraction-.5)>.01) grid+=lead.xy*(.5-fraction)/tile;
    float2 root=floor(grid-.5);
    float4 best=float4(0.,0.,0.,100.);
    [unroll] for(int n=0;n<4;n++) {
        float2 cell=root+float2(n%2,n/2);
        float4 data=vectorAt(cell);
        float distanceCost=length(grid-cell-.5)*.013;
        testVector(uv,data,distanceCost,best);
    }
    // Protect static lettering and HUDs from the motion in the surrounding tiles.
    if (provision.w>.1 && best.w>.054) return float4(provision.xyz,1.);
    if(layered!=0) {
        float stationary=diff(getA(uv,1.6),getB(uv,1.6));
        if(base<.017 && stationary<.025)return float4(lerp(a,b,fraction),1.);
        base=.64*base+.36*stationary;
    }
    if (base<.009 || base+.012<best.w)
        return float4(lerp(a,b,fraction),1.);
    if (best.w>.085) {
        [unroll] for (int n=0;n<4;n++) {
            float2 offset=float2(n==0?2:(n==1?-2:0),n==2?2:(n==3?-2:0));
            testVector(uv,vectorAt(floor(grid)+offset),.026,best);
        }
    }
    if (best.w>.16) {
        float3 realFrame=fraction<.5?a:b;
        best.xyz=lerp(best.xyz,realFrame,smoothstep(.16,.36,best.w));
    }
    return float4(best.xyz,1.);
}
