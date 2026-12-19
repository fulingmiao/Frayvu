// The same output ray is traced back into both real views. Prefer the frame
// with visible geometry at a disocclusion. A separate stationary overlay pass
// keeps screen-space information away from world-space sampling.
Texture2D<float4> A : register(t0);
Texture2D<float4> B : register(t1);
Texture2D<float4> aux : register(t2);
Texture2D<float4> overlay : register(t3);
Texture2D<float4> screenFlow : register(t4);
Texture2D<float4> region : register(t5);
Texture2D<float4> olderFrame : register(t6);
Texture2D<float4> newerFrame : register(t7);
SamplerState linearEdge : register(s0);
struct RayTransform { float4 x,y,z; };
cbuffer Turn : register(b1) {
    RayTransform toA, toB, forwardRays, backRays;
    float2 dimensions; float phase; float useMemory;
    float direction, padding, doLocal, parallax;
    RayTransform pastRays, futureRays;
    float hasOlder,hasNewer,priorScreen,laterScreen;
};
struct V { float4 p:SV_POSITION; float2 uv:TEXCOORD0; };
float3 old(float2 p,float level=0.) { return A.SampleLevel(linearEdge,p,level).rgb; }
float3 next(float2 p,float level=0.) { return B.SampleLevel(linearEdge,p,level).rgb; }
float delta(float3 a,float3 b) {return dot(abs(a-b),float3(.265,.56,.175));}
float2 ray(float2 location,RayTransform transform) {
    float3 r=float3((location-.5)*dimensions/dimensions.x, transform.x.w);
    float2 xy=float2(dot(transform.x.xyz,r),dot(transform.y.xyz,r));
    float depth=dot(transform.z.xyz,r);
    return .5+xy*transform.y.w/max(depth,.001)*dimensions.x/dimensions;
}
bool inside(float2 uv) {return all(abs(uv-.5)<.5);}
float mask(float2 p){return overlay.SampleLevel(linearEdge,p,0).r;}
float4 stationary(V v):SV_TARGET {
    float2 p=v.uv;
    float3 a=old(p),b=next(p);
    float raw=delta(a,b);
    if (raw>.19) return 0.;
    float2 q=ray(p,forwardRays),r=ray(p,backRays);
    float2 history=useMemory>0?aux.SampleLevel(linearEdge,p,0).rg:0.;
    float past=history.r;
    float mismatch=0.,scaled=0.,stability=0.,gradient=0.,shape=0.;
    float confident=0.;
    [unroll] for(int i=0;i<5;i++) {
        float2 step=float2(i==0?-1:(i==1?1:0),i==2?1:(i==3?-1:0));
        float2 off=step*2.2/dimensions;
        float d=0.,z=0.;
        float level=i==4?0.:1.;
        float3 x=old(p+off,level),y=next(p+off,level);
        float diff=delta(x,y);
        if(inside(q)) { d+=delta(x,next(q+off,level)); z+=1.; }
        if(inside(r)) { d+=delta(y,old(r+off,level)); z+=1.; }
        d/=max(1.,z);
        float3 da=x-a,db=y-b;
        float common=min(delta(x,a),delta(y,b));
        float coherent=saturate(1.-delta(da,db)/(.08+common));
        gradient=max(gradient,common*coherent);
        shape+=smoothstep(.035,.14,common)*coherent;
        mismatch+=min(.35,d);
        scaled+=min(.20,diff);
        stability+=1.-smoothstep(.06,.14,diff);
        confident+=smoothstep(.047,.15,d-1.45*diff);
    }
    float temporal=1.-smoothstep(.086,.16,raw);
    float patch=smoothstep(2.,4.7,stability);
    float discrepancy=smoothstep(.052,.132,(mismatch-1.3*scaled)*.2);
    float edge=smoothstep(.11,.32,gradient)*smoothstep(.25,1.2,shape);
    float support=smoothstep(1.25,3.8,confident);
    float field=patch*max(discrepancy,support);
    float local=(1.-smoothstep(.018,.09,raw))*edge*smoothstep(.032,.136,mismatch*.2);
    float score=max(field*temporal,local);
    if (past>.35)score=max(score,past*temporal*(.44+.16*patch+.48*history.g+.16*discrepancy));
    float key=smoothstep(.15,.37,gradient)*smoothstep(.35,1.2,shape)*(1.-smoothstep(.035,.10,raw));
    key*=smoothstep(.016,.106,mismatch*.2);
    if(parallax>.10) {
        float err=raw;
        if(priorScreen>.5)err=max(err,delta(a,olderFrame.SampleLevel(linearEdge,p,0).rgb));
        if(laterScreen>.5)err=max(err,delta(b,newerFrame.SampleLevel(linearEdge,p,0).rgb));
        float persistent=1.-smoothstep(.080,.174,err);
        float context=lerp(.64,1.,patch);
        return float4(saturate(score)*context*persistent,temporal*lerp(.54,1.,persistent),patch*persistent,key);
    }
    return float4(saturate(score),temporal,patch,key);
}
cbuffer Search : register(b0) {
    float2 sizeInPixels; float octave, subframe;
    float2 previousGrid; float useGrid, tileSize;
};
float4 fieldAt(float2 p) {
    float2 grid=ceil(dimensions/tileSize);
    return screenFlow.SampleLevel(linearEdge,(floor(p*dimensions/tileSize)+.5)/grid,0);
}
float visibleMask(float2 p,bool first) {
    float4 info=overlay.SampleLevel(linearEdge,p,0);
    return max(info.r,first?info.b:info.a);
}
float2 attached(float2 p,float4 outer) {
    // A second correspondence on the screen plane is accepted only where
    // it explains the color better than moving it with the world. Directional
    // confidence keeps a moving edge from occluding the wrong source frame.
    float2 q=ray(p,forwardRays),r=ray(p,backRays);
    float speed=min(length((q-p)*dimensions),length((r-p)*dimensions));
    if(speed<10.)return 0.;
    float3 a=old(p),b=next(p);
    float2 world=float2(delta(a,next(q)),delta(b,old(r)));
    if(max(world.x,world.y)<.052)return 0.;
    float2 look=clamp(dimensions.x*.013,12.,27.)/dimensions;
    float2 maxima=outer.rg;
    [unroll]for(int t=0;t<4;t++){
        float2 pos=float2(t==0?-1:(t==1?1:0),t==2?-1:(t==3?1:0));
        float3 vote=aux.SampleLevel(linearEdge,p+pos*look,4.).rgb;
        maxima=max(maxima,vote.rg*min(1.,vote.b*1.8));
    }
    float trust=smoothstep(.25,.54,maxima.x)*smoothstep(.60,.89,maxima.y);
    if(trust<.02 && parallax<=.1)return 0.;
    float2 best=0.;
    // A short, coherent motion can belong to a camera-relative object.
    // Check the displacement on neighbouring blocks and in the surrounding
    // frames before allowing it to hide one of the two background samples.
    float2 advected=0.;
    [loop]for(int k=0;k<9;k++){
        if(k>=5 && parallax<=.1)break;
        int side=k<=4?k:k-5;
        float2 offset=float2(side==0?1:(side==1?-1:0),side==2?1:(side==3?-1:0));
        float2 cell=p+offset*tileSize*(k<5?1.8:3.15)/dimensions;
        float4 f=fieldAt(cell);
        float magnitude=length(f.xy);
        if(f.z>.093 || magnitude<.85 || magnitude>.7*speed || f.w<.004)continue;
        float2 d=f.xy/dimensions;
        float confidence=(1.-smoothstep(.024,.082,f.z))*smoothstep(.002,.026,f.w-f.z);
        float2 screen=float2(delta(a,next(p+d)),delta(b,old(p-d)));
        float2 patch=float2(delta(old(p,1.),next(p+d,1.)),delta(next(p,1.),old(p-d,1.)));
        float2 prior=float2(trust,trust);
        float2 value=confidence*(1.-smoothstep(.035,.12,screen+.4*patch));
        if(parallax>.10 && f.z<.043 && f.w-f.z>.035 && magnitude<.55*speed) {
            float aligned=0.;
            [unroll]for(int neighbor=0;neighbor<4;neighbor++){
                float2 step=float2(neighbor==0?1:(neighbor==1?-1:0),neighbor==2?1:(neighbor==3?-1:0));
                float4 other=fieldAt(cell+step*tileSize/dimensions);
                float similar=1.-smoothstep(1.25,3.8,length(other.xy-f.xy));
                aligned+=similar*(1.-smoothstep(.024,.075,other.z))*smoothstep(.004,.032,other.w-other.z);
            }
            float2 linked=1.-smoothstep(.018,.072,screen+.6*patch);
            float2 large=float2(delta(old(p,2.),next(p+d,2.)),delta(next(p,2.),old(p-d,2.)));
            float2 priorMatch=float2(1.,1.);
            if(priorScreen>.5)priorMatch.x=1.-smoothstep(.060,.196,delta(a,olderFrame.SampleLevel(linearEdge,p-d,0).rgb));
            if(laterScreen>.5)priorMatch.y=1.-smoothstep(.060,.196,delta(b,newerFrame.SampleLevel(linearEdge,p+d,0).rgb));
            float evidence=(1.-smoothstep(.014,.043,f.z))*smoothstep(.035,.105,f.w-f.z);
            evidence*=smoothstep(.32,1.68,aligned);
            float2 soft=linked*(1.-smoothstep(.026,.09,large))*lerp(.39,1.,priorMatch);
            advected=max(advected,soft*evidence);
        }
        best=max(best,value*prior);
    }
    if(parallax>.10) {
        best*=smoothstep(.44,.8,outer.g)*smoothstep(.15,.45,outer.r+outer.a);
        best=max(best,advected);
    }
    return best*smoothstep(.032,.102,world);
}
float4 expandUI(V v):SV_TARGET {
    float2 p=v.uv;
    float4 here=aux.SampleLevel(linearEdge,p,0);
    float4 outer=aux.SampleLevel(linearEdge,p,4.);
    float2 nearPair=attached(p,outer);
    if(here.g<.01)return float4(0.,0.,nearPair);
    float4 local=aux.SampleLevel(linearEdge,p,2.);
    float4 field=aux.SampleLevel(linearEdge,p,3.3);
    // Stationary UI has persistent edges and a stable interior. Use a
    // neighborhood vote to reject a coincidental match on a moving railing.
    float cluster=max(field.r+field.a*.82,outer.r+outer.a*1.38);
    float base=smoothstep(.15,.55,here.r)*smoothstep(.059,.34,local.r+field.r*.46);
    float coherent=smoothstep(.70,.93,max(outer.b,field.b));
    float area=smoothstep(.09,.35,cluster)*max(coherent,min(field.b,local.b));
    float detail=smoothstep(.22,.55,local.r+field.r*.4+local.a*.5);
    float anchor=smoothstep(.09,.46,local.a+field.a*.8)*max(here.a,here.b);
    float stable=max(max(area,detail),anchor);
    float support=saturate(max(base,stable*here.g));
    float2 previous=useMemory>0?overlay.SampleLevel(linearEdge,p,0).rg:0.;
    // Keep a separate age term. After several consistent observations a
    // translucent panel stays put even as its backing scenery changes.
    float evidence=here.g*(.78+.22*here.b);
    float age=saturate(.85*previous.g+.27)*evidence;
    if(useMemory>0) {
        float confirmed=smoothstep(.2,.7,age);
        float hold=previous.r*here.g*(.52+.56*confirmed);
        support=max(support*(.66+.34*confirmed),hold);
        float areaTrust=max(field.r+field.a,outer.r+outer.a);
        support=max(support,smoothstep(.63,.94,age)*smoothstep(.103,.32,areaTrust));
    }
    // This test only applies to the surface locked to the display. Moving
    // objects are allowed to change their position in adjacent views.
    float historyFit=1.;
    if(hasOlder>.5)historyFit*=1.-.9*smoothstep(.087,.20,delta(old(p),olderFrame.SampleLevel(linearEdge,p,0).rgb));
    if(hasNewer>.5)historyFit*=1.-.9*smoothstep(.087,.20,delta(next(p),newerFrame.SampleLevel(linearEdge,p,0).rgb));
    if(parallax>.10) {
        float accepted=smoothstep(.38,.79,max(field.g,outer.g))*smoothstep(.16,.4,cluster);
        float locked=smoothstep(.02,.145,local.a+field.a)*here.g;
        support*=max(max(accepted,locked),max(anchor,here.a));
    }
    return float4(support*historyFit,age*historyFit,nearPair);
}
float3 uncover(float2 p,bool first) {
    // A fixed overlay may cover the only visible source at the edge of the
    // frame. Continue from its nearest unobstructed side rather than copying
    // the overlay to a second position.
    float2 safe=clamp(p,.5/dimensions,1.-.5/dimensions);
    float3 base=first?old(safe):next(safe);
    float confidence=visibleMask(safe,first);
    if (confidence<.25)return base;
    // A newly visible edge can be covered by a minimap or a status bar
    // in both immediate sources. Look for the same ray one real frame
    // farther away before trying to fill a hole with spatial neighbours.
    if(first && hasOlder>.5) {
        float2 uv=ray(p,pastRays);
        if(inside(uv) && mask(uv)<.22)
            return olderFrame.SampleLevel(linearEdge,uv,0).rgb;
    }
    if(!first && hasNewer>.5) {
        float2 uv=ray(p,futureRays);
        if(inside(uv) && mask(uv)<.22)
            return newerFrame.SampleLevel(linearEdge,uv,0).rgb;
    }
    float3 sum=0.;float weight=0.;
    [loop] for(int i=0;i<7 && weight<.5;i++){
        float d=2.5*exp2(float(i));
        [unroll] for(int k=0;k<4;k++) {
            float2 at=safe+float2(k==0?1:(k==1?-1:0),k==2?1:(k==3?-1:0))*d/dimensions;
            float w=inside(at)?1.-smoothstep(.04,.18,visibleMask(at,first)):0.;
            sum+=w*(first?old(at):next(at));weight+=w;
        }
    }
    return weight>.1?sum/weight:base;
}
// Estimate the small remaining displacement after camera motion, in the
// coordinate system of a virtual view halfway through the turn. This lets a
// foreground object have parallax without bending the entire background.
float disagreement(float2 a,float2 b,float2 du,float2 dv,float limit) {
    float error=0.;
    [unroll]for(int j=-1;j<=1;j++) {
        [unroll]for(int i=-1;i<=1;i++) {
            float2 offset=float2(i,j);
            float3 x=old(a+du*offset,octave);
            float3 y=next(b+dv*offset,octave);
            error+=min(limit,delta(x,y));
        }
    }
    return error/9.;
}
float measured(float2 center,float2 d,float2 scale) {
    float2 halfD=scale*d*.5;
    float2 a=ray(center-halfD,toA),b=ray(center+halfD,toB);
    if(!inside(a)||!inside(b))return .6;
    float fine=disagreement(a,b,scale*2.65,scale*2.65,.34);
    if(parallax>.10 && octave<2.) {
        float extra=0.;
        [unroll]for(uint k=0;k<4;++k){
            float2 t=float2(k==0?1:(k==1?-1:0),k==2?1:(k==3?-1:0));
            float2 off=scale*5.6*t;
            extra+=min(.22,delta(old(a+off,octave+1.3),next(b+off,octave+1.3)));
        }
        return .7*fine+.075*extra;
    }
    return fine;
}
void candidate(inout float3 best,float2 center,float2 d,float2 scale,float2 guide) {
    float error=measured(center,d,scale);
    float travel=length(d);
    float cost=error+lerp(.00095*travel,.00016*min(16.,travel),parallax)
                    +lerp(.0017,.0025,parallax)*min(4.,length(d-guide));
    if(cost<best.z)best=float3(d,cost);
}
// Endpoint fields use the same virtual camera as the residual search.
// Each vector is in pixels of its own mip until atEnd changes units.
Texture2D<float4> traceA : register(t8);
Texture2D<float4> traceB : register(t9);
float4 atEnd(float2 p,bool right) {
    float2 blocks=ceil(dimensions/(tileSize*2.));
    float2 t=(floor(p*dimensions/(tileSize*2.))+.5)/blocks;
    float4 f=right?traceB.SampleLevel(linearEdge,t,0.):traceA.SampleLevel(linearEdge,t,0.);
    return float4((right?-2.:2.)*f.xy,f.zw);
}
float oneWayError(float2 c,float2 d,float2 scale) {
    float2 a=ray(c+(direction>0.?d*scale:0.),toA);
    float2 b=ray(c+(direction<0.?d*scale:0.),toB);
    if(!inside(a)||!inside(b))return .7;
    float2 pitch=scale*(octave>=2.?1.70:2.12);
    float sum=0.;
    [unroll]for(int j=-1;j<=1;j++) {
        [unroll]for(int i=-1;i<=1;i++) {
            float2 off=pitch*float2(i,j);
            float3 x=old(a+off,octave);
            float3 y=next(b+off,octave);
            sum+=min(.32,delta(x,y));
        }
    }
    float wide=delta(old(a,octave+1),next(b,octave+1));
    return .82*sum/9.+.18*wide;
}
void checkEnd(inout float3 best,float2 center,float2 d,float2 scale,float2 guide) {
    float error=oneWayError(center,d,scale)+.000045*length(d)+.0021*min(5.,length(d-guide));
    if(error<best.z)best=float3(d,error);
}
float4 endpoint(V v):SV_TARGET {
    float2 s=exp2(octave)/dimensions;
    float2 c=min(v.p.xy*tileSize*s,1.-.5*s);
    float base=oneWayError(c,0.,s);
    float3 best=float3(0.,0.,base);
    float2 seed=0.;
    if(useGrid>.5) {
        float2 root=(floor(v.p.xy*.5)+.5)/previousGrid;
        seed=round(aux.SampleLevel(linearEdge,root,0.).xy*2.);
        checkEnd(best,c,seed,s,seed);
        [loop]for(int i=0;i<4;i++) {
            float2 offset=float2(i==0?-1:(i==1?1:0),i==2?1:(i==3?-1:0));
            float2 alt=round(aux.SampleLevel(linearEdge,root+offset/previousGrid,0.).xy*2.);
            if(any(alt!=seed))checkEnd(best,c,alt,s,seed);
        }
    }
    if(useGrid<.5) {
        [loop]for(int v0=-6;v0<=6;++v0)
            [loop]for(int u0=-9;u0<=9;++u0)
                checkEnd(best,c,float2(u0,v0),s,0.);
    } else if(best.z>.0035) {
        [loop]for(uint r=2u;r>0;r>>=1) {
            float2 start=best.xy;
            [loop]for(uint i=0;i<9;i++) {
                if(i==4)continue;
                checkEnd(best,c,start+r*(float2(i%3u,i/3u)-1.),s,seed);
            }
        }
    }
    return float4(best,base);
}
float4 residual(V v):SV_TARGET {
    float2 scale=exp2(octave)/dimensions;
    float2 center=min(v.p.xy*tileSize*scale,1.-.5*scale);
    float base=measured(center,0.,scale);
    if(base<lerp(.008,.002,parallax)||base>.54)return float4(0.,0.,base,base);
    float2 parent=(floor(v.p.xy*.5)+.5)/previousGrid;
    float2 guide=0.;
    float3 best=float3(0.,0.,base);
    if(useGrid>.5) {
        guide=round(aux.SampleLevel(linearEdge,parent,0).xy*2.);
        candidate(best,center,guide,scale,guide);
        [loop] for(int k=0;k<4;k++) {
            float2 n=float2(k==0?1:(k==1?-1:0),k==2?1:(k==3?-1:0));
            float2 alt=round(aux.SampleLevel(linearEdge,parent+n/previousGrid,0).xy*2.);
            if(any(alt!=guide))candidate(best,center,alt,scale,guide);
        }
    }
    if(parallax>.1 && octave<2. && best.z>.005) {
        float unit=exp2(octave);
        float2 halfOff=.5*best.xy*scale;
        [loop]for(int k=0;k<6;++k) {
            bool right=(k&1)!=0;
            float2 at=center;
            if(k>=2)at+=right?halfOff:-halfOff;
            float4 end=atEnd(at,right);
            float2 d=round(end.xy/unit);
            if(k>=4)d=round(atEnd(center+(right?.5:-.5)*d*scale,right).xy/unit);
            if(end.z<.11 && any(d!=best.xy))candidate(best,center,d,scale,d);
        }
    }
    if(parallax>.1 && octave<.5 && base>.018) {
        [loop]for(uint k=0;k<24u;++k) {
            float2 t=float2((k&3u)==0?1:((k&3u)==1?-1:0),(k&3u)==2?1:((k&3u)==3?-1:0));
            float2 p=center+t*(1.55+2.33*(k/8u))*tileSize*2./dimensions;
            float4 data=atEnd(p,(k&4u)!=0u);
            if(any(data.xy!=best.xy) && data.z<.055 && dot(data.xy,data.xy)>4.)
                candidate(best,center,data.xy,scale,data.xy);
        }
    }
    if(best.z>lerp(.007,.003,parallax)) {
        [loop] for(uint r=useGrid>.5?2u:4u;r>0u;r>>=1) {
            float2 here=best.xy;
            [loop] for(uint n=0;n<9;n++) {
                if(n==4) continue;
                candidate(best,center,here+r*(float2(n%3u,n/3u)-1.),scale,guide);
            }
        }
    }
    if(octave<.5 && parallax>.1 && best.z>.007) {
        float2 anchor=best.xy;
        [loop] for(int t=0;t<4;t++) {
            float2 off=float2(t==0?.5:(t==1?-.5:0.),t==2?.5:(t==3?-.5:0.));
            candidate(best,center,anchor+off,scale,guide);
        }
    }
    return float4(best,base);
}
void proposal(float2 p,float2 cell,float2 grid,inout float4 best) {
    float4 data=aux.SampleLevel(linearEdge,(cell+.5)/previousGrid,0);
    if(data.z>lerp(.93,1.05,parallax)*data.w || dot(data.xy,data.xy)<.4)return;
    float2 d=data.xy/dimensions;
    float2 a=ray(p-d*phase,toA),b=ray(p+d*(1.-phase),toB);
    if(!inside(a)||!inside(b)) return;
    float m=delta(old(a),next(b));
    float e=delta(old(a,1.5),next(b,1.5));
    float value=m+.86*e+lerp(.36,.25,parallax)*data.z+.007*length(grid-cell-.5)
        +lerp(.0007,.00010,parallax)*length(data.xy);
    if(value<best.w && max(visibleMask(a,true),visibleMask(b,false))<.24)
        best=float4(data.xy,m,value);
}
// Compare two points expected to describe one surface at the output time.
// An endpoint that maps elsewhere may be an occluder rather than a matched
// point. Treat a round trip supported by both frames as stronger evidence.
float2 checkLink(float2 p,float2 d) {
    float2 a=p-d*phase/dimensions,b=p+d*(1.-phase)/dimensions;
    float4 u=atEnd(a,false),v=atEnd(b,true);
    float2 dist=float2(length(u.xy-d),length(v.xy-d));
    float2 cost=float2(u.z,v.z);
    float2 meaningful=1.-smoothstep(.035,.117,cost);
    return (1.-smoothstep(1.75,6.+.08*length(d),dist))*meaningful;
}
void bidirectional(float2 p,float2 d,float weight,inout float4 best) {
    float2 a=ray(p-d*phase/dimensions,toA),b=ray(p+d*(1.-phase)/dimensions,toB);
    if(!inside(a)||!inside(b))return;
    float m=delta(old(a),next(b));
    if(m>best.w+.035)return;
    float broad=delta(old(a,1.5),next(b,1.5))+.55*delta(old(a,2.6),next(b,2.6));
    float2 ok=checkLink(p,d);
    float cost=m+.85*broad+weight-.013*(ok.x+ok.y)-.032*min(ok.x,ok.y);
    if(any(d!=0.))cost+=.017*max(visibleMask(a,true),visibleMask(b,false))*(1.-min(ok.x,ok.y));
    if(cost<best.w)
        best=float4(d,m,cost);
}
float4 layered(float2 p,float2 grid,float mismatch) {
    float4 best=float4(0.,0.,0.,100.);
    bidirectional(p,float2(0.,0.),0.,best);
    float2 root=floor(grid-.5);
    [loop]for(uint k=0;k<8;k++){
        float2 cell=root+float2(k%2,k/2);
        if(k>=4)cell=floor(grid)+float2(k==4?2:(k==5?-2:0),k==6?2:(k==7?-2:0));
        float4 data=aux.SampleLevel(linearEdge,(cell+.5)/previousGrid,0);
        if(any(data.xy!=best.xy))bidirectional(p,data.xy,.11*data.z+.0045*length(grid-cell-.5),best);
        if(k==3 && best.w<-.012)break;
    }
    if(best.w>-.011 || mismatch>.13) {
        [loop]for(uint k=0;k<4;k++){
            bool right=(k&1u)>0u;
            float2 sampleAt=p;
            if(k>=2)sampleAt+=(right?1.-phase:-phase)*best.xy/dimensions;
            float4 f=atEnd(sampleAt,right);
            if(any(f.xy!=best.xy) && f.z<.12)
                bidirectional(p,f.xy,.12*f.z+.006,best);
        }
    }
    return best;
}
float2 displaced(float2 p,float2 d) {
    float2 u=p-d*phase/dimensions,v=p+d*(1.-phase)/dimensions;
    float4 flowA=atEnd(u,false),flowB=atEnd(v,true);
    float2 a=ray(u,toA),b=ray(v,toB);
    float2 away=float2(length(flowA.xy-d),length(flowB.xy-d));
    float2 error=float2(flowA.z,flowB.z);
    float2 fromA=ray(u+flowA.xy/dimensions,toB),fromB=ray(v-flowB.xy/dimensions,toA);
    float2 linked=float2(delta(old(a),next(fromA)),delta(next(b),old(fromB)));
    float2 valid=float2(inside(fromA)?1.:0.,inside(fromB)?1.:0.);
    return valid*smoothstep(2.5,10.,away)*(1.-smoothstep(.035,.125,error+.55*linked));
}
float4 reproject(V v):SV_TARGET {
    float2 p=v.uv;
    float2 qa=ray(p,toA),qb=ray(p,toB);
    bool inA=inside(qa),inB=inside(qb);
    float3 result;
    if(!inA && !inB)result=phase<.5?old(p):next(p);
    else if(!inA)result=uncover(qb,false);
    else if(!inB)result=uncover(qa,true);
    else {
        float3 a=old(qa),b=next(qb);
        float2 picked=0.;
        float ta=visibleMask(qa,true),tb=visibleMask(qb,false);
        if(doLocal>.5 && (parallax>.10 || (max(ta,tb)<.27 && mask(p)<.31))) {
            float mismatch=delta(a,b)+.77*delta(old(qa,1.5),next(qb,1.5));
            if(mismatch>lerp(.043,.022,parallax)) {
                float2 grid=v.p.xy/tileSize;
                float2 lead=aux.SampleLevel(linearEdge,grid/previousGrid,0).xy;
                grid+=lead*(.5-phase)/tileSize;
                float2 root=floor(grid-.5);
                float4 best=float4(0.,0.,0.,mismatch-lerp(.012,.002,parallax));
                if(parallax>.1)best=layered(p,grid,mismatch);
                else {
                    [unroll]for(int k=0;k<4;k++)proposal(p,root+float2(k%2,k/2),grid,best);
                    // In a disoccluded tile the best motion may be just across
                    // the edge. Test both sides before falling back to one view.
                    if(best.w>.09) {
                        [loop]for(uint k=0;k<8;k++){
                            float2 offset=float2((k&3u)==0?1:((k&3u)==1?-1:0),(k&3u)==2?1:((k&3u)==3?-1:0));
                            proposal(p,floor(grid)+offset*(k<4?2.:4.),grid,best);
                        }
                    }
                }
                picked=best.xy;
                if(any(best.xy!=0.)) {
                    float2 d=best.xy/dimensions;
                    qa=ray(p-d*phase,toA);
                    qb=ray(p+d*(1.-phase),toB);
                    a=old(qa);b=next(qb);
                    if(parallax>.10) {ta=visibleMask(qa,true);tb=visibleMask(qb,false);}
                }
            }
        }
        float confidence=delta(a,b);
        float blend=phase;
        if (confidence>.055) {
            float errA=delta(a,old(qa,1)),errB=delta(b,next(qb,1));
            float penalty=(ta-tb)*1.8+(phase-.5)*.85-.055;
            float nearer=step(0.,penalty+(errB-errA)*.06);
            blend=lerp(phase,nearer,smoothstep(.055,.17,confidence));
        }
        if (parallax>.1 && confidence>.053 && max(ta,tb)<.27) {
            float2 covered=displaced(p,picked);
            float w=covered.x-covered.y;
            blend=lerp(blend,step(0.,w),smoothstep(.15,.65,abs(w))*smoothstep(.053,.123,confidence));
        }
        if (abs(ta-tb)>.18 && max(ta,tb)>.28)blend=step(tb,ta);
        result=lerp(a,b,blend);
        if (min(ta,tb)>.50 && mask(p)<.14)
            result=ta<tb?uncover(qa,true):uncover(qb,false);
    }
    float stable=smoothstep(.21,.65,mask(p));
    float3 fixedA=old(p),fixedB=next(p);
    float raw=delta(fixedA,fixedB);
    float choice=phase;
    float2 broad=region.SampleLevel(linearEdge,p,4.).rg;
    float2 near=max(broad,0.);
    float2 surrounding=broad;
    [unroll]for(int j=0;j<8;j++) {
        float2 offset=float2((j&3)==0?1:((j&3)==1?-1:0),(j&3)==2?1:((j&3)==3?-1:0));
        float2 neighbor=region.SampleLevel(linearEdge,p+offset*(j<4?13.:27.)/dimensions,4.).rg;
        near=max(near,neighbor);
        surrounding+=neighbor;
    }
    surrounding/=9.;
    float panel=smoothstep(.095,.25,surrounding.r)*smoothstep(.56,.81,surrounding.g);
    float layer=max(panel,smoothstep(.26,.56,near.r)*smoothstep(.55,.87,near.g));
    if(parallax>.10) {
        panel*=smoothstep(.48,.78,surrounding.g);
        layer*=smoothstep(.45,.8,near.g)*smoothstep(.19,.49,near.r);
    }
    if(parallax>.10) {
        float2 anchored=overlay.SampleLevel(linearEdge,p,0).ba;
        layer=max(layer,smoothstep(.23,.70,max(anchored.x,anchored.y)));
    }
    if(layer>.03) {
        float2 base=fieldAt(p).xy;
        float2 pos=v.p.xy/tileSize+base*(.5-phase)/tileSize;
        float2 first=floor(pos-.5);
        float4 best=float4(lerp(fixedA,fixedB,phase),raw+.012);
        float2 correspondence=0.;
        [unroll]for(int k=0;k<4;k++){
            float2 cell=first+float2(k%2,k/2)+.5;
            float4 f=fieldAt(cell*tileSize/dimensions);
            float2 d=f.xy/dimensions;
            float3 x=old(p-d*phase),y=next(p+d*(1.-phase));
            float e=delta(x,y);
            float cost=e+.16*f.z+.013*length(pos-cell);
            if(cost<best.w) {
                float amount=lerp(phase,step(.501,phase),smoothstep(.14,.35,e));
                best=float4(lerp(x,y,amount),cost);
                correspondence=d;
            }
        }
        float interior=smoothstep(.08,.38,broad.r)*smoothstep(.2,.62,broad.g);
        float2 l=p-correspondence*phase,h=p+correspondence*(1.-phase);
        float2 ev=float2(visibleMask(l,true),visibleMask(h,false));
        float2 mismatch=float2(delta(old(l),next(ray(l,forwardRays))),delta(next(h),old(ray(h,backRays))));
        float fitted=smoothstep(.058,.19,min(mismatch.x,mismatch.y))*(1.-smoothstep(.018,.07,best.w));
        float support=max(interior,max(smoothstep(.17,.67,max(ev.x,ev.y)),fitted));
        float confidence=layer*support*max(interior,1.-smoothstep(.065,.14,best.w));
        float4 tile=fieldAt(p);
        float moving=smoothstep(.003,.025,tile.w-tile.z)*(1.-smoothstep(.016,.058,tile.z));
        float linked=smoothstep(.12,.48,max(ev.x,ev.y));
        confidence*=max(linked,moving);
        // Strongly matched small displacements at the edge of a moving
        // panel can reach beyond its fully stationary interior.
        float layerMove=layer*moving*(1.-smoothstep(.035,.097,best.w));
        confidence=max(confidence,max(panel,layerMove*smoothstep(.045,.17,max(mismatch.x,mismatch.y))));
        // A stationary UI patch may border moving scenery of a similar
        // colour. Check temporal consistency along this local trajectory
        // before extending the patch into an adjacent tile.
        if(confidence>.05) {
            float continuity=1.;
            if(hasOlder>.5) {
                float2 at=l-correspondence;
                float3 past=olderFrame.SampleLevel(linearEdge,at,0).rgb;
                continuity*=1.-smoothstep(.084,.21,delta(past,old(l)));
            }
            if(hasNewer>.5) {
                float2 at=h+correspondence;
                float3 future=newerFrame.SampleLevel(linearEdge,at,0).rgb;
                continuity*=1.-smoothstep(.084,.21,delta(future,next(h)));
            }
            confidence*=max(continuity,max(moving*.93,linked*layer));
        }
        if(raw<.03 && stable>.9)confidence=0.;
        if(raw>.18 && best.w>.16)best.rgb=phase<=.5?fixedA:fixedB;
        result=lerp(result,best.rgb,confidence);
        stable*=1.-confidence;
    }
    return float4(lerp(result,lerp(fixedA,fixedB,choice),stable),1.);
}

