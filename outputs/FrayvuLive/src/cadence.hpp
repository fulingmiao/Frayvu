#pragma once
#include "common.hpp"

namespace live {
// One real input pair can own the display queue at any given moment.
// Older deadlines expire when a newer pair arrives. Gaps never extrapolate.
class Cadence {
    static constexpr double fallback=1./60.;
    std::array<double,9> values{};
    int count{},slot{};
    double last{},filtered=fallback,base{},step{};
    int phase{},pieces{},halfTicks{};
    double excess{},startFraction=1.,increment=1.;
public:
    double period()const{return filtered;}
    bool waiting()const{return phase<pieces;}
    double deadline()const{return waiting()?base+phase*step:std::numeric_limits<double>::infinity();}
    double fraction()const{return std::min(1.,startFraction+phase*increment);}
    bool interpolate()const{return pieces>0 && startFraction<.9999;}
    int remaining()const{return std::max(0,pieces-phase);}
    void clear(){*this=Cadence{};}
    void cancel(){phase=pieces=0;}
    // Timestamps refer to the time WGC sampled the source window.
    bool observe(double t){
        const double dt=t-last;
        if(last==0 || dt<=0 || dt>.175){
            clear();last=t;return false;
        }
        last=t;
        const double value=std::clamp(dt,1./500.,.125);
        values[slot]=value;
        slot=(slot+1)%int(values.size());
        count=std::min(count+1,int(values.size()));
        auto sorted=values;
        std::sort(sorted.begin(),sorted.begin()+count);
        double med=sorted[count/2];
        if(!(count&1))med=(med+sorted[count/2-1])*.5;
        if(count<=3 || std::abs(med-filtered)>filtered*.32)filtered=med;
        else filtered=.77*filtered+.23*(med*.6+.4*std::clamp(value,.7*med,1.3*med));
        return count>=2 && dt<=std::max(.055,2.45*filtered) && dt>=filtered*.25;
    }
    int schedule(int desired,double monitor,double stamp,bool can,double budget,double preparation=0){
        cancel();
        base=stamp;
        // Only generate if another actual scanout can fit. Carry fractional
        // capacity (e.g. 40 fps on a 60 Hz display) to later pairs.
        double cap=std::clamp(monitor*filtered,1.,double(desired));
        if(cap<1.10)cap=1.;
        if(budget>0)cap=std::min(cap,std::max(1.,.86*filtered/budget));
        const double nearest=std::round(cap);
        if(std::abs(cap-nearest)<.047)cap=nearest;
        // Restore a real endpoint every other pair on stable 3:2 / 5:2
        // schedules. Tiny capture jitter must not turn both into estimates.
        double half=std::floor(cap)+.5;
        if(std::abs(cap-half)<(halfTicks>=3?.05:.026)){
            cap=half;
            halfTicks=std::min(3,halfTicks+1);
            if(halfTicks>=3)excess=excess>=.25 && excess<.75?.5:0.;
        }else halfTicks=0;
        if(!can || cap<=1.01){
            excess=0;pieces=1;step=filtered;startFraction=increment=1.;
        }else{
            step=filtered/cap;
            increment=1./cap;
            if(cap==std::round(cap)){
                pieces=int(cap);excess=0;startFraction=increment;
                // Phase one needs optical flow, later phases reuse it.
                // Reserve a bounded amount of time for that first pass.
                base+=std::clamp(preparation,0.,.32*step);
            }else{
                // Preserve a uniform output clock across pair boundaries.
                // At 40 -> 60 Hz this yields 2/3, 1/3, 1 instead of 1, 1/2, 1.
                startFraction=(1.-excess)/cap;
                base+=std::max(0.,.86-excess)*step;
                const double n=cap+excess;
                pieces=std::clamp(int(n+1.e-6),1,desired);
                excess=std::clamp(n-pieces,0.,.999999);
            }
        }
        return pieces;
    }
    void submitted(){if (phase<pieces)++phase;}
    int catchUp(double t){
        int skipped=0;
        while(phase+1<pieces && t>=base+(phase+.8)*step){++phase;++skipped;}
        return skipped;
    }
};

// Observe several pairs before trading detail for deadline headroom. Require
// multiple clean intervals to switch back. A single slow capture or resize
// cannot repeatedly recreate the flow textures.
class LoadControl {
    int missed{},samples{},clean{};
    double work{};
public:
    bool observe(bool reduced,double busy,double period,int lost){
        ++samples;
        if(lost>0)++missed;
        work+=std::min(1.,std::max(0.,busy)/std::max(.002,period));
        const int window=std::clamp(int(.55/std::max(.002,period)),12,64);
        if(samples<window)return reduced;
        bool pressure=(missed>=3 && missed*8>=samples) || work>samples*.39;
        if(reduced && missed==0 && work<samples*.23)++clean;
        else clean=0;
        bool next=reduced?clean<5:pressure;
        if(reduced!=next)clean=0;
        work=0;samples=missed=0;
        return next;
    }
};
}
