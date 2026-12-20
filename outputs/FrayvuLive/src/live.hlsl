// The input textures stay on the GPU. UV coordinates always refer to the
// actual content, without borders or title bar. Flow is in source pixels.
Texture2D<float4> older : register(t0);
Texture2D<float4> newer : register(t1);
Texture2D<float4> vectors : register(t2);
Texture2D<float4> screenSpace : register(t3);
SamplerState edges : register(s0);
struct Lens { float4 a,b,c; };
cbuffer Setup : register(b0) {
    float2 size; float2 inv;
    float2 grid; float spacing; float phase;
    float lod; float coarse; float hasPose; float fast;
    Lens toOld,toNew;
    Lens midOld,midNew;
    float fit,stableCamera,padding,hasHistory;
    float2 pathGrid;float pathStep,dense;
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
float4 fixedMask(V v):SV_TARGET {
    float2 p=v.uv;
    float2 a=project(p,toOld),b=project(p,toNew);
    float3 l=A(p,.75),r=B(p,.75);
    float same=err(l,r);
    float patch=err(A(p,2.35),B(p,2.35));
    float stationary=.65*same+.35*patch;
    float olderError=inside(b)?err(l,B(b,1)):.2;
    float newerError=inside(a)?err(r,A(a,1)):.2;
    float3 hl=l-A(p,3.8),hr=r-B(p,3.8);
    float energy=min(err(hl,0),err(hr,0));
    float anchor=smoothstep(.04,.17,energy-err(hl,hr))*(1-smoothstep(.014,.052,same));
    float gain=min(olderError,newerError)+.18*max(olderError,newerError);
    float direct=smoothstep(.031,.134,gain-1.22*stationary)*(1-smoothstep(.042,.094,stationary));
    float fixedNow=max(direct,anchor);
    float prev=screenSpace.SampleLevel(edges,p,0).x;
    float olderSupport=screenSpace.SampleLevel(edges,p,2.6).x;
    float persistent=(1-smoothstep(.056,.135,stationary))*max(prev*.975,olderSupport*.75);
    float history=max(fixedNow*(hasHistory>.5?.44+.56*saturate(prev*1.8+olderSupport):1),persistent);
    // A nearly stationary patch can still be moving independently of the camera.
    // Ask for evidence against both projections. Missing border data must not
    // count as such evidence. Exclude already identified screen overlays.
    float residual=min(olderError,newerError)-.85*stationary;
    float independent=(inside(a)&&inside(b))?smoothstep(.005,.036,residual):0;
    independent*=1-smoothstep(.09,.80,max(history,anchor));
    return float4(history,anchor,independent,1);
}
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
        float use=lerp(phase,step(.5,phase),smoothstep(.118,.355,e*.4+coarseError*.6));
        if(!la)use=1;if(!lb)use=0;
        best=float4(lerp(l,r,use),quality);
    }
}
float3 fillEdge(float2 x,bool fromLeft,float3 original) {
    float2 delta=inv*max(3.,size.y*.006);
    float3 sum=0;float total=0;
    [loop]for(int level=0;level<7;level++){
        [unroll]for(uint k=0;k<9u;k++){
            if(k==4)continue;
            float2 p=x+delta*(float2(k%3u,k/3u)-1.);
            float m=screenSpace.SampleLevel(edges,p,2.5).x;
            float z=screenSpace.SampleLevel(edges,p,.9).x;
            float t=inside(p)?(1-smoothstep(.025,.22,m+z)):0;
            if(t>0){
                sum+=t*(fromLeft?A(p,level*.42+1.5):B(p,level*.42+1.5));
                total+=t;
            }
        }
        if(total>2.2)break;
        delta*=1.72;
        sum*=2.2;total*=2.2;
    }
    return total>0?sum/total:original;
}
bool fixedLine(float2 p,float3 l,float3 r){
    if(err(l,r)>.052)return false;
    float3 c=l-A(p,2.1),d=r-B(p,2.1);
    return min(err(c,0),err(d,0))>.145 && err(c,d)<.13;
}

// Endpoint flow lives on two separate coordinate systems, one anchored to
// each captured image. Reject inconsistent trajectories after both searches.
Texture2D<float4> paths : register(t4);
struct Cross {
    float3 c,l,r,u,d;
};
float3 readAt(float2 p,bool left,float scale) {
    return left?A(p,scale):B(p,scale);
}
Cross taps(float2 p,float2 x,float2 y,bool left) {
    Cross t;
    t.c=readAt(p,left,lod);
    t.l=readAt(p-x,left,lod);t.r=readAt(p+x,left,lod);
    t.u=readAt(p-y,left,lod);t.d=readAt(p+y,left,lod);
    return t;
}
float difference(float3 a,float3 b){
    float3 d=abs(a-b);
    return min(.30,dot(d,float3(.3,.4,.3)));
}
void compareDirection(Cross fixedData,float2 p,float2 h,float2 v,bool left,float2 guide,
                      float2 proposal,float step,inout float3 best) {
    float2 loc=p+proposal*inv;
    if(!inside(loc))return;
    Cross t=taps(loc,h,v,!left);
    float raw=2*difference(fixedData.c,t.c)
             +difference(fixedData.l,t.l)+difference(fixedData.r,t.r)
             +difference(fixedData.u,t.u)+difference(fixedData.d,t.d);
    float penalize=.0014*min(length(guide-proposal)/step,7.)+.00035*min(length(proposal)/step,8.);
    float cost=raw/6.+penalize;
    if(cost<best.z)best=float3(proposal,cost);
}
float2 endpoints(float4 v,bool left){return left?v.xy:v.zw;}
float2 traceDirection(float2 p,bool left,float2 tile) {
    float stepSize=exp2(lod);
    float2 h=stepSize*float2(2.44*inv.x,0),v=stepSize*float2(0,2.44*inv.y);
    Cross sample0=taps(p,h,v,left);
    float2 flow=0;
    if(hasPose>.5)flow=((left?project(p,toNew):project(p,toOld))-p)*size;
    float2 parent=float2(floor(tile*.5)+.5);
    float2 predictor=flow;
    if(coarse<.5)predictor=endpoints(vectors.SampleLevel(edges,parent/grid,0),left);
    float3 best=float3(0,0,2.);
    compareDirection(sample0,p,h,v,left,predictor,0,stepSize,best);
    if(hasPose>.5)compareDirection(sample0,p,h,v,left,predictor,flow,stepSize,best);
    if(coarse<.5){
        compareDirection(sample0,p,h,v,left,predictor,predictor,stepSize,best);
        float2 average=endpoints(vectors.SampleLevel(edges,tile*.5/grid,0),left);
        compareDirection(sample0,p,h,v,left,predictor,average,stepSize,best);
        if(best.z>.01){
            [loop]for(int u=0;u<4;++u){
                float2 d=(parent+float2(u==0?1:(u==1?-1:0),u==2?1:(u==3?-1:0)))/grid;
                float2 alt=endpoints(vectors.SampleLevel(edges,d,0),left);
                if(length(alt-predictor)>.36*stepSize)
                    compareDirection(sample0,p,h,v,left,predictor,alt,stepSize,best);
            }
        }
    }
    if(best.z>.005 || coarse>.5){
        [loop]for(uint step=coarse>.5?8u:2u;step>0u;step>>=1u){
            float2 center=best.xy;
            [loop]for(uint j=0u;j<9u;j++){
                if(j==4u)continue;
                float2 alt=center+stepSize*step*(float2(j%3u,j/3u)-1.);
                compareDirection(sample0,p,h,v,left,predictor,alt,stepSize,best);
            }
        }
    }
    return best.xy;
}
float4 endpointFlow(V v):SV_TARGET {
    float2 p=min(v.p.xy*spacing*inv,1-.5*inv);
    return float4(traceDirection(p,true,v.p.xy),traceDirection(p,false,v.p.xy));
}

struct Scatter {
    float4 pos:SV_POSITION;
    float2 relative:TEXCOORD;
    nointerpolation float4 data:TEXCOORD1;
};
Scatter scatterVS(uint vertex:SV_VertexID,uint instance:SV_InstanceID){
    bool left=(instance&1u)==0u;
    uint index=instance>>1;
    int2 cellAt=int2(index%uint(grid.x),index/uint(grid.x));
    float2 p=min((cellAt+.5)*spacing*inv,1-.5*inv);
    float2 m=endpoints(vectors.Load(int3(cellAt,0)),left);
    float2 q=p+m*inv;
    float2 reverse=endpoints(vectors.SampleLevel(edges,q*size/spacing/grid,0),!left);
    float2 u=left?p:q;
    float2 t=left?q:p;
    float2 middle=.5*(u+t);
    float2 camera=0;
    if(hasPose>.5) {
        middle=.5*(project(u,toOld)+project(t,toNew));
        camera=(project(middle,midNew)-project(middle,midOld))*size;
    }
    float2 offset=(t-u)*size-camera;
    float mismatch=err(A(u,1.5),B(t,1.5))*.62+err(A(u,2.9),B(t,2.9))*.38;
    float consistency=length(m+reverse)/(2.8+.046*length(m));
    float reliable=exp2(-min(12.,mismatch*18.+.84*consistency));
    float weight=reliable+.004;
    float2 d=2.*float2(vertex&1u,vertex>>1u)-1.;
    float2 uv=(middle*size/spacing+1.28*d)/grid;
    Scatter o;
    o.pos=float4(uv*float2(2,-2)+float2(-1,1),0,1);
    o.relative=d;
    o.data=float4(offset,1,reliable)*weight;
    return o;
}
float4 scatterPS(Scatter p):SV_TARGET {
    float2 w=saturate(1-abs(p.relative));
    return p.data*w.x*w.y;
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
    [branch] if(stableCamera>.5){
        float4 curr=screenSpace.SampleLevel(edges,uv,0);
        float4 nearM=screenSpace.SampleLevel(edges,uv,1.8);
        float4 farM=screenSpace.SampleLevel(edges,uv,3.8);
        float mask=curr.x,around=nearM.x,region=farM.x;
        float overlay=mask*.25+around*.38+region*.37;
        bool detailed=(raw<.034 && mask>.7 && nearM.y>.08) ||
                (mask>.09 && fixedLine(uv,ra,rb));
        if((overlay>.38 && raw<.11 && mask>.08 && region>.30) ||
           (region>.51 && raw<.12 && around>.31) || detailed)
            return float4(lerp(ra,rb,phase),1);
        float3 l=A(a,0),r=B(b,0);
        bool la=inside(a),lb=inside(b);
        float sA=screenSpace.SampleLevel(edges,a,1).x;
        float sB=screenSpace.SampleLevel(edges,b,1).x;
        float4 patchA=screenSpace.SampleLevel(edges,a,3.3);
        float4 patchB=screenSpace.SampleLevel(edges,b,3.3);
        float cA=patchA.x,cB=patchB.x;
        [branch]if(!la || !lb){
            float sm=la?sA:sB,cm=la?cA:cB;
            float3 one=la?l:r;
            [branch]if(sm+cm>.68 && cm>.18)return float4(fillEdge(la?a:b,la,one),1);
            return float4(one,1);
        }

        // Check the output patch and both source patches, otherwise a
        // foreground object can be duplicated beside its original outline.
        // Wide turns expose more background, so demand stronger evidence
        // before handing a patch back to the local motion field.
        float independent=max(farM.z,max(patchA.z,patchB.z));
        float threshold=.02+.15*smoothstep(.065,.18,length(a-b));
        [branch] if(independent<threshold){
            float margin=(sA-sB)*.54+(cA-cB)*.46;
            if(cA>.20 && (margin>.115||sA>.66))return float4(r,1);
            if(cB>.20 && (margin<-.115||sB>.66))return float4(l,1);
            if(sA>.06 && fixedLine(a,l,B(a,0)))return float4(r,1);
            if(sB>.06 && fixedLine(b,A(b,0),r))return float4(l,1);
            float disagreement=err(A(a,2.8),B(b,2.8));
            if(disagreement<.034 || fit>.83)
                return float4(lerp(l,r,phase),1);
        }
    }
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
    [branch] if(dense>.5) {
        float2 center=middle;
        float4 walk=paths.SampleLevel(edges,center/(pathStep*pathGrid),0);
        float2 residual=walk.xy/max(.0001,walk.z);
        if(phase!=.5){
            walk=paths.SampleLevel(edges,(center+(.5-phase)*residual)/(pathStep*pathGrid),0);
            residual=walk.xy/max(.0001,walk.z);
        }
        float confidence=walk.w/max(.0001,walk.z);
        float2 x=a-phase*residual*inv,y=b+(1-phase)*residual*inv;
        float3 l=A(x,0),r=B(y,0);
        float error=err(A(x,2.4),B(y,2.4));
        float middleErr=err(A(x,1.25),B(y,1.25));
        float validity=.33*middleErr+.67*error;
        float weight=smoothstep(.015,.18,confidence)*smoothstep(.035,.40,walk.z)*
                     (1-smoothstep(.018,.16,validity));
        // Keep separate trajectories at disocclusions. At flat colour
        // boundaries, the two high-frequency contrasts are usually low.
        float fineContrast=min(err(l,A(x,2.4)),err(r,B(y,2.4)));
        float noisy=smoothstep(.014,.08,fineContrast)*smoothstep(.032,.15,err(.5*(l+r),best.rgb));
        weight*=1.-.84*noisy;
        if(inside(x)&&inside(y)){
            float3 midL=A(x,1.65),midR=B(y,1.65);
            float3 highL=l-midL,highR=r-midR;
            float detailMix=lerp(phase,step(.5,phase),smoothstep(.10,.29,middleErr));
            float3 detail=lerp(highL,highR,detailMix);
            float3 proposed=lerp(midL,midR,phase)+detail;
            best.rgb=lerp(best.rgb,proposed,weight);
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

// Match a narrow feature using colour relative to its own local direction.
// Both images must support the stroke, including a second check just across
// its minor axis to accommodate subpixel edges and changing widths.
float strengthAt(float3 color,float2 tone){
    float2 c=float2(color.r-.5*(color.g+color.b),.8660254*(color.g-color.b));
    float saturation=dot(c,tone);
    float off=abs(dot(c,float2(-tone.y,tone.x)));
    return smoothstep(.070,.205,saturation-.58*off);
}
float4 featureAt(float2 delta,Lens m,bool old){
    float2 dir=m.a.zw;
    float2 perp=float2(-dir.y,dir.x);
    float2 p=(m.a.xy+dir*delta.x+perp*delta.y*m.b.y)/grid;
    float3 sample0=old?A(p,0):B(p,0);
    float2 tone=m.b.zw;
    if(!inside(p))return 0;
    float support=strengthAt(sample0,tone);
    float4 best=float4(sample0,support);
    // A rotating edge passes between texels. Check the normal without
    // expanding the footprint of the stroke beyond the two input widths.
    [unroll]for(int i=0;i<4;i++){
        float stepSize=(i<2?.29:.70)*(i%2==0?1:-1)*m.b.y;
        float2 q=p+perp*stepSize/grid;
        float3 c=old?A(q,1):B(q,1);
        float found=inside(q)?strengthAt(c,tone)*(i<2?.84:.50):0;
        if(found>best.w)best=float4(c,found);
    }
    return float4(lerp(best.xyz,sample0,saturate(support*1.3)),support+best.w*.55);
}
float4 restoreDetail(V v):SV_TARGET{
    float2 position=(v.p.xy*inv)*grid-midOld.a.xy;
    float2 axis=midOld.a.zw;
    float2 delta=float2(dot(position,axis),dot(position,float2(-axis.y,axis.x)));
    float2 radius=abs(delta)/(midOld.b.xy*float2(1.28,1.2));
    float weight=1-smoothstep(.58,1,max(radius.x,radius.y));
    clip(weight-.005);
    float4 l=featureAt(delta,toOld,true),r=featureAt(delta,toNew,false);
    float strength=max(l.w,r.w);
    float exposure=dot(abs(l.rgb-r.rgb),float3(.25,.55,.2));
    float overlap=min(l.w,r.w);
    float paired=smoothstep(.05,.56,overlap);
    float extra=smoothstep(.89,1.52,strength);
    float confidence=midOld.b.z;
    // Isolated support can recover highlights but should not paint
    // the entire hidden length over a foreground silhouette.
    float both=smoothstep(.25,1.22,strength)*paired;
    float partial=extra*lerp(.50,.84,1.-smoothstep(.14,.38,exposure));
    float mix=max(both,partial);
    float alpha=weight*mix*min(1.,confidence*1.22)*smoothstep(.90,1.52,midOld.b.w);
    float t=phase*r.w/max(.001,lerp(l.w,r.w,phase));
    t=lerp(t,t*t*(3.-2.*t),.65);
    float3 core=lerp(l.rgb,r.rgb,t);
    // Length is measured on the same thumbnail as the motion. Zero
    // means the contour has no uninterrupted three-frame history.
    float similar=min(toOld.b.x,toNew.b.x)/max(.01,max(toOld.b.x,toNew.b.x));
    [branch] if(similar<=.61 || midOld.b.w<=1.28 || confidence<=.75 || mix>.99)
        return float4(core,alpha);
    // Retain texture attached to a moving coloured contour when the
    // projected neighbourhood agrees on both sides of the interval.
    float2 normal0=float2(-toOld.a.w,toOld.a.z),normal1=float2(-toNew.a.w,toNew.a.z);
    float2 base0=(toOld.a.xy+toOld.a.zw*delta.x)/grid;
    float2 base1=(toNew.a.xy+toNew.a.zw*delta.x)/grid;
    float2 u=base0+normal0*delta.y*toOld.b.y/grid,vv=base1+normal1*delta.y*toNew.b.y/grid;
    float3 c0=A(base0,1.45),c1=B(base1,1.45);
    float mass0=strengthAt(c0,toOld.b.zw);
    float mass1=strengthAt(c1,toNew.b.zw);
    float3 early=A(u,0),late=B(vv,0);
    float3 at0=A(u,1.55),at1=B(vv,1.55);
    float match=err(at0,at1)*.64+err(early,late)*.36;
    float attached=smoothstep(.04,.56,.7*max(mass0,mass1)+.3*min(mass0,mass1))*(1-smoothstep(.076,.345,match));
    attached*=smoothstep(1.4,3.4,midOld.b.x/midOld.b.y);
    // Local contrast must point in the same direction relative to the
    // ridge in each image. This rejects unrelated backgrounds and smoke.
    float agree=dot(at0-c0,at1-c1);
    attached*=smoothstep(.03,.25,agree)*(1.-smoothstep(.28,.57,err(c0,c1)));
    [branch] if(!inside(u)||!inside(vv)||!inside(base0)||!inside(base1)||attached<.001)return float4(core,alpha);
    float3 neighbor=lerp(early,late,phase);
    attached*=smoothstep(.61,.82,similar)*smoothstep(.75,.84,confidence);
    // Check for a coherent rim on the same side of the axis in
    // adjacent scanlines. A single matching background pixel is weak
    // evidence, especially for bright smoke and moving specular edges.
    float repeated=0;
    [unroll]for(int side=-1;side<=1;side+=2){
        float2 du=side*1.64*toOld.a.zw/grid,dv=side*1.64*toNew.a.zw/grid;
        if(!inside(u+du)||!inside(vv+dv)||!inside(base0+du)||!inside(base1+dv))continue;
        float3 rim0=A(u+du,2.),rim1=B(vv+dv,2.);
        float3 strip0=A(base0+du,2.),strip1=B(base1+dv,2.);
        float same=dot(rim0-strip0,rim1-strip1);
        float steady=dot((rim0-strip0)+(rim1-strip1),(at0-c0)+(at1-c1));
        repeated+=smoothstep(.012,.21,same)*smoothstep(.044,.44,steady)*(1.-smoothstep(.08,.26,err(rim0,rim1)));
    }
    attached*=smoothstep(.35,1.55,repeated);
    float use=attached*(1.-mix)*smoothstep(1.28,1.86,midOld.b.w);
    return float4(lerp(core,neighbor,use/max(.005,mix+use)),max(alpha,use*weight*min(1.,1.32*confidence)));
}
