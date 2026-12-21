#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace heavy {
inline float db(float amplitude) { return 20.f*std::log10(std::max(1.e-5f,amplitude)); }
inline float linear(float dB) { return std::pow(10.f, dB*.05f); }

// K weighting, stereo channel weights 1.0. Every 100 ms contributes to
// a 400 ms gating block and a rolling 3 s short-term measurement.
class Loudness {
    struct Biquad {
        double b0{},b1{},b2{},a1{},a2{},s1{},s2{};
        double filter(double x) {
            auto y=b0*x+s1;
            s1=b1*x-a1*y+s2;
            s2=b2*x-a2*y;
            return y;
        }
    } shelf[2], high[2];
    struct Bin { double energy{}; double count{}; };
    std::array<Bin,1201> bins{};
    std::array<double,30> blocks{};
    int hop{}, pos{}, ticks{}, samples{};
    double energy{};
    static float lu(double e) { return e>1.e-10 ? float(-.691+10*std::log10(e)) : -100.f; }
    void update() {
        blocks[pos]=energy/hop;
        energy=0;
        pos=(pos+1)%30;
        ticks=std::min(ticks+1,30);
        double sum=0, recent=0;
        for(int i=0;i<ticks;++i) {
            sum+=blocks[(pos+29-i)%30];
            if(i==3) recent=sum*.25;
        }
        shortTerm=lu(sum/ticks);
        if(ticks<4 || lu(recent)<-70) return;
        // Keep energy sums, only quantise the relative gate to 0.1 LU.
        auto& bin=bins[std::clamp(int((lu(recent)+70)*10+.5),0,1200)];
        bin.energy+=recent;
        ++bin.count;
        Bin total;
        for(auto& b:bins) { total.energy+=b.energy; total.count+=b.count; }
        int start=std::clamp(int(std::ceil((lu(total.energy/total.count)+60)*10)),0,1200);
        for(int i=0;i<start;++i) { total.energy-=bins[i].energy; total.count-=bins[i].count; }
        if(total.count>0) integrated=lu(total.energy/total.count);
    }
public:
    float shortTerm=-100, integrated=-100;
    void prepare(double rate) {
        *this=Loudness{};
        hop=int(std::round(rate*.1));
        auto k=std::tan(std::numbers::pi*1681.974450955533/rate);
        auto q=.7071752369554196, vh=std::pow(10.,3.999843853973347/20.), vb=std::pow(vh,.4996667741545416);
        auto d=1+k/q+k*k;
        shelf[0]=shelf[1]={(vh+vb*k/q+k*k)/d,2*(k*k-vh)/d,(vh-vb*k/q+k*k)/d,2*(k*k-1)/d,(1-k/q+k*k)/d};
        k=std::tan(std::numbers::pi*38.13547087602444/rate);
        q=.5003270373238773;
        d=1+k/q+k*k;
        high[0]=high[1]={1,-2,1,2*(k*k-1)/d,(1-k/q+k*k)/d};
    }
    void push(const float* x,int channels) {
        for(int c=0;c<channels;++c) {
            auto v=high[c].filter(shelf[c].filter(x[c]));
            energy+=v*v;
        }
        if(++samples==hop) { samples=0; update(); }
    }
};
}
