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
    float2 gridSize; float doLocal; float tilt;
    RayTransform pastRays, futureRays;
    float hasOlder,hasNewer;float2 pad;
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
    if(trust<.02)return 0.;
    float2 best=0.;
    [loop]for(int k=0;k<5;k++){
        float2 offset=float2(k==0?1:(k==1?-1:0),k==2?1:(k==3?-1:0));
        float4 f=fieldAt(p+offset*tileSize*1.8/dimensions);
        float magnitude=length(f.xy);
        if(f.z>.093 || magnitude<.85 || magnitude>.7*speed || f.w<.004)continue;
        float2 d=f.xy/dimensions;
        float confidence=(1.-smoothstep(.024,.082,f.z))*smoothstep(.002,.026,f.w-f.z);
        float2 screen=float2(delta(a,next(p+d)),delta(b,old(p-d)));
        float2 patch=float2(delta(old(p,1.),next(p+d,1.)),delta(next(p,1.),old(p-d,1.)));
        float2 prior=float2(trust,trust);
        float2 value=confidence*(1.-smoothstep(.035,.12,screen+.4*patch));
        best=max(best,value*prior);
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
    return disagreement(a,b,scale*2.65,scale*2.65,.34);
}
void candidate(inout float3 best,float2 center,float2 d,float2 scale,float2 guide) {
    float cost=measured(center,d,scale)+.00095*length(d)+.0017*min(4.,length(d-guide));
    if(cost<best.z)best=float3(d,cost);
}
float4 residual(V v):SV_TARGET {
    float2 scale=exp2(octave)/dimensions;
    float2 center=min(v.p.xy*tileSize*scale,1.-.5*scale);
    float base=measured(center,0.,scale);
    if(base<.008||base>.54)return float4(0.,0.,base,base);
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
    if(best.z>.007) {
        [loop] for(uint r=useGrid>.5?2u:4u;r>0u;r>>=1) {
            float2 here=best.xy;
            [loop] for(uint n=0;n<9;n++) {
                if(n==4) continue;
                candidate(best,center,here+r*(float2(n%3u,n/3u)-1.),scale,guide);
            }
        }
    }
    return float4(best,base);
}
void proposal(float2 p,float2 cell,float2 grid,inout float4 best) {
    float4 data=aux.SampleLevel(linearEdge,(cell+.5)/previousGrid,0);
    if(data.z>.93*data.w || dot(data.xy,data.xy)<.4)return;
    float2 d=data.xy/dimensions;
    float2 a=ray(p-d*phase,toA),b=ray(p+d*(1.-phase),toB);
    if(!inside(a)||!inside(b)) return;
    float m=delta(old(a),next(b));
    float e=delta(old(a,1.5),next(b,1.5));
    float value=m+.86*e+.36*data.z+.007*length(grid-cell-.5)+.0007*length(data.xy);
    if(value<best.w && max(visibleMask(a,true),visibleMask(b,false))<.24)
        best=float4(data.xy,m,value);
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
        float ta=visibleMask(qa,true),tb=visibleMask(qb,false);
        if(doLocal>.5 && max(ta,tb)<.27 && mask(p)<.31) {
            float mismatch=delta(a,b)+.77*delta(old(qa,1.5),next(qb,1.5));
            if(mismatch>.043) {
                float2 grid=v.p.xy/tileSize;
                float2 lead=aux.SampleLevel(linearEdge,grid/previousGrid,0).xy;
                grid+=lead*(.5-phase)/tileSize;
                float2 root=floor(grid-.5);
                float4 best=float4(0.,0.,0.,mismatch-.012);
                [unroll]for(int k=0;k<4;k++)proposal(p,root+float2(k%2,k/2),grid,best);
                // In a disoccluded tile the best motion may be just across
                // the edge. Test both sides before falling back to one view.
                if(best.w>.09) {
                    [loop]for(uint k=0;k<8;k++){
                        float2 offset=float2((k&3u)==0?1:((k&3u)==1?-1:0),(k&3u)==2?1:((k&3u)==3?-1:0));
                        proposal(p,floor(grid)+offset*(k<4?2.:4.),grid,best);
                    }
                }
                if(any(best.xy!=0.)) {
                    float2 d=best.xy/dimensions;
                    qa=ray(p-d*phase,toA);
                    qb=ray(p+d*(1.-phase),toB);
                    a=old(qa);b=next(qb);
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

