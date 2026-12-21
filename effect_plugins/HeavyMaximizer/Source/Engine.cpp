#include "Engine.h"
#include "Meter.h"
#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace heavy {
namespace {
// Symmetric Blackman-windowed sinc. Phase zero is centred at tap N/2.
// The same polyphase basis projects only the nonlinear residual back to
// base rate, preserving a bit-transparent path when Character is zero.
template<int N,int P>
struct Kernel {
    float tap[P][N]{};
    Kernel() {
        for(int p=0;p<P;++p) {
            double sum=0;
            for(int i=0;i<N;++i) {
                double a=std::numbers::pi*(i-N/2+double(p)/P);
                double w=.42+.5*std::cos(2*a/N)+.08*std::cos(4*a/N);
                sum+=tap[p][i]=float(w*(a==0?1:std::sin(a)/a));
            }
            for(auto& v:tap[p]) v/=float(sum);
        }
    }
    float read(const float* x,int p) const {
#if defined(_M_X64) || defined(__SSE2__)
        __m128 lo=_mm_setzero_ps(), hi=_mm_setzero_ps();
        for(int j=0;j<N;j+=8) {
            lo=_mm_add_ps(lo,_mm_mul_ps(_mm_loadu_ps(x+j),_mm_loadu_ps(tap[p]+j)));
            hi=_mm_add_ps(hi,_mm_mul_ps(_mm_loadu_ps(x+j+4),_mm_loadu_ps(tap[p]+j+4)));
        }
        float v[4];
        _mm_storeu_ps(v,_mm_add_ps(lo,hi));
        return (v[0]+v[2])+(v[1]+v[3]);
#else
        float a=0,b=0,c=0,d=0;
        for(int j=0;j<N;j+=4) {
            a+=x[j]*tap[p][j]; b+=x[j+1]*tap[p][j+1];
            c+=x[j+2]*tap[p][j+2]; d+=x[j+3]*tap[p][j+3];
        }
        return (a+c)+(b+d);
#endif
    }
};
template<int N> struct Window {
    int index{};
    float buf[2*N]{};
    const float* push(float x) {
        index=(index+N-1)%N;
        buf[index]=buf[index+N]=x;
        return buf+index;
    }
};
constexpr int half=96, clipDelay=24;
struct Reconstruct {
    Window<2*half> line[2];
    float peak(const Kernel<2*half,8>& k,const float* x,int channels) {
        float m=0;
        for(int c=0;c<channels;++c) {
            auto v=line[c].push(x[c]);
            m=std::max(m,std::abs(v[half]));
            for(int p=1;p<8;++p) m=std::max(m,std::abs(k.read(v,p)));
        }
        return m;
    }
};
struct Clip {
    Window<clipDelay> line;
    float residual[clipDelay+1]{};
    int index{};
    float tick(const Kernel<clipDelay,16>& k,float in,float limit,float depth,
               const float* weights,float osMix,float& amount) {
        auto v=line.push(in);
        if(depth>1.e-6f) {
            auto reduction=[&](float x) {
                float t=std::clamp((std::abs(x)/limit-.82f)*.68f,0.f,1.f);
                return depth*t*t*(3-2*t);
            };
            if(osMix<1.f) {
                // Direct host-rate residual, aligned with the centre of the FIR path.
                float x=v[clipDelay/2];
                float cut=reduction(x);
                amount=std::max(amount,cut);
                residual[(index+clipDelay/2)%(clipDelay+1)]-=x*cut*(1.f-osMix);
            }
            for(int p=0;osMix>0.f && p<16;++p) {
                float weight=weights[2]/16.f+(p%2==0? weights[1]/8.f:0)+(p%4==0? weights[0]/4.f:0);
                if(weight<1.e-8f) continue;
                float x=k.read(v,p);
                float cut=reduction(x);
                if(cut<=0) continue;
                amount=std::max(amount,cut);
                // Distribute each residual to the samples of the interpolation
                // window. Index 0 is the newest input, index 24 is due now.
                float r=-x*cut*weight*osMix;
                for(int j=0;j<clipDelay;++j)
                    residual[(index+clipDelay-j)%(clipDelay+1)]+=r*k.tap[p][j];
            }
        }
        float out=residual[index];
        residual[index]=0;
        index=(index+1)%(clipDelay+1);
        return out;
    }
};

// A causal minimum over D+1 detector gains, followed by a (D+1)-sample
// moving average. All terms at output time n+D include the bound at n.
struct Guard {
    struct Entry { long long time; float value; };
    std::vector<Entry> q;
    std::vector<float> history;
    int first{},last{},idx{};
    long long time{};
    double sum{};
    float envelope=1;
    void prepare(int width) {
        q.resize(width+2); history.resize(width+1); reset();
    }
    void reset() {
        first=last=idx=0; time=0; sum=history.size(); envelope=1;
        std::fill(history.begin(),history.end(),1.f);
    }
    float tick(float bound,float speed) {
        int n=int(q.size()), width=int(history.size());
        while(first!=last && q[first].time<=time-width) first=(first+1)%n;
        while(first!=last && q[(last+n-1)%n].value>=bound) last=(last+n-1)%n;
        q[last]={time++,bound}; last=(last+1)%n;
        envelope=std::min(q[first].value,envelope+(1-envelope)*speed);
        sum+=double(envelope)-history[idx]; history[idx]=envelope;
        idx=(idx+1)%width;
        return float(sum/width);
    }
};
struct Ramp {
    float g=1, slope{};
    int remaining{};
    float tick(float request,int advance,float speed) {
        if(remaining>0) { g+=slope; --remaining; }
        if(request<g+remaining*slope) {
            slope=(request-g)/advance; remaining=advance;
        } else if(remaining==0)
            g=std::min(request,g+(1-g)*speed);
        return std::clamp(g,0.f,1.f);
    }
};
struct Frame {
    float dry[2]{}, driven[2]{}, clipped[2]{}, main[2]{}, ceiling=1, cut{}, gr{};
};
float absMax(const float* x) { return std::max(std::abs(x[0]),std::abs(x[1])); }
}

struct Engine::State {
    Kernel<clipDelay,16> clipKernel;
    Kernel<2*half,8> tpKernel;
    double rate{};
    int mainDelay{}, guardDelay{}, latency{}, cursor{}, bucket{}, bucketSize{};
    std::vector<Frame> frames;
    Frame& at(int ago) { return frames[(cursor+int(frames.size())-ago)%frames.size()]; }
    Reconstruct detector,meter;
    Clip clip[2];
    Ramp main[2];
    Guard guard;
    Loudness input,output;
    float rms{}, bass{}, low[2]{}, sustained{}, weights[3]{}, smooth{}, lowK{}, rmsK{}, guardK{};
    float peakIn{},peakOut{},maxCut{},maxGr{},tp{},gr{};
    float wet=1,dry=0,delta=0, trimWet=1,trimDry=1;
    Settings now;
    bool fresh=true;
    Listen previous=Listen::master;

    void resetMeter(Display& d) {
        input.prepare(rate); output.prepare(rate);
        tp=gr=peakIn=peakOut=maxCut=maxGr=0;
        bucket=0;
        d.maxTP=d.shortIn=d.shortOut=d.integratedIn=d.integratedOut=-100.f;
        d.maxGR=d.currentGR=0;
        d.head=0;
        for(auto& p:d.history) p.input=p.output=p.clip=p.reduction=0;
    }
    void publish(Display& d) {
        d.shortIn=input.shortTerm; d.shortOut=output.shortTerm;
        d.integratedIn=input.integrated; d.integratedOut=output.integrated;
        d.maxTP=db(tp); d.maxGR=gr;
    }
};

Engine::Engine():state(std::make_unique<State>()) {}
Engine::~Engine()=default;
void Engine::prepare(double rate) {
    auto& s=*state;
    s.rate=rate;
    s.mainDelay=int(std::ceil(.020*rate));
    s.guardDelay=int(std::ceil(.002*rate));
    s.latency=clipDelay+s.mainDelay+half+s.guardDelay;
    s.frames.resize(s.latency+2);
    s.bucketSize=int(rate/80.);
    s.smooth=float(1-std::exp(-1/(rate*.004)));
    s.rmsK=float(1-std::exp(-1/(rate*.035)));
    s.lowK=float(1-std::exp(-2*std::numbers::pi*160/rate));
    s.guardK=float(1-std::exp(-1/(rate*.045)));
    s.guard.prepare(s.guardDelay);
    reset();
}
void Engine::reset() {
    auto& s=*state;
    if(s.rate<=0) return;
    std::fill(s.frames.begin(),s.frames.end(),Frame{});
    s.guard.reset();
    s.cursor=0; s.fresh=true; s.detector={}; s.meter={};
    s.bass=s.sustained=s.rms=0;
    for(int c=0;c<2;++c) { s.clip[c]={}; s.main[c]={}; s.low[c]=0; }
    s.previous=Listen::master;
    s.wet=s.trimWet=s.trimDry=1; s.dry=s.delta=0;
    s.resetMeter(display);
}
int Engine::latencySamples() const { return state->latency; }
double Engine::tailSeconds() const { return state->rate>0 ? (state->latency+clipDelay)/state->rate : 0.; }

void Engine::process(float* const* data,int channels,int frames,const Settings& param,Listen listen) {
    auto& s=*state;
    if(s.rate<=0 || channels<1 || channels>2) return;
    if(display.clear.exchange(false)) s.resetMeter(display);
    if(s.fresh) {
        s.now=param;
        for(int k=0;k<3;++k) s.weights[k]=k==int(param[oversampling])?1.f:0.f;
        s.fresh=false;
    }
    if(listen!=s.previous) {
        if(listen==Listen::master || listen==Listen::bypass) { s.wet=1; s.dry=s.delta=0; }
        if((listen==Listen::dry || listen==Listen::match) &&
           s.previous!=Listen::dry && s.previous!=Listen::match) {
            float diff=s.input.shortTerm-s.output.shortTerm;
            s.trimWet=linear(std::clamp(diff,-40.f,0.f));
            s.trimDry=linear(std::clamp(-diff,-40.f,0.f));
        }
        s.previous=listen;
    }
    for(int i=0;i<frames;++i) {
        auto& a=s.at(0);
        a=Frame{};
        for(int k=0;k<count;++k) s.now[k]+=(param[k]-s.now[k])*s.smooth;
        if(std::abs(s.now[oversamplingEnabled]-param[oversamplingEnabled])<.0001f)
            s.now[oversamplingEnabled]=param[oversamplingEnabled];
        for(int k=0;k<3;++k) {
            float w=k==int(param[oversampling])?1.f:0.f;
            s.weights[k]+=(w-s.weights[k])*s.smooth;
        }
        float drive=linear(s.now[gain]), style=s.now[character]*.01f;
        // Only upward changes can be relaxed gradually.
        s.now[ceiling]=std::min(s.now[ceiling],param[ceiling]);
        a.ceiling=linear(s.now[ceiling]);
        float lowPower=0;
        for(int c=0;c<channels;++c) {
            a.dry[c]=std::isfinite(data[c][i]) ? std::clamp(data[c][i],-64.f,64.f):0.f;
            a.driven[c]=a.dry[c]*drive;
            s.low[c]+=s.lowK*(a.driven[c]-s.low[c]);
            lowPower=std::max(lowPower,s.low[c]*s.low[c]);
        }
        float peak=absMax(a.driven);
        s.rms+=s.rmsK*(peak*peak-s.rms);
        s.bass+=s.rmsK*(lowPower-s.bass);
        float bass=std::clamp(s.bass/(s.rms+1.e-10f),0.f,1.f);
        auto& centre=s.at(clipDelay/2);
        float crest=absMax(centre.driven)/std::sqrt(s.rms+1.e-10f);
        float transient=std::clamp((crest-1.2f)*.65f,0.f,1.f);
        float budget=(2*style+std::max(0.f,2*style-1))*(.18f+.82f*transient)*(1-.7f*bass);
        float depth=1-linear(-budget);
        auto& b=s.at(clipDelay);
        for(int c=0;c<channels;++c)
            b.clipped[c]=b.driven[c]+s.clip[c].tick(s.clipKernel,a.driven[c],centre.ceiling,depth,
                                                  s.weights,s.now[oversamplingEnabled],centre.cut);

        int advance=std::clamp(int(s.now[lookahead]*.001*s.rate),1,s.mainDelay);
        int offset=clipDelay+s.mainDelay;
        auto& preview=s.at(offset-advance);
        auto& m=s.at(offset);
        float hottest=absMax(preview.clipped);
        s.sustained+=s.rmsK*((hottest>preview.ceiling?1.f:0.f)-s.sustained);
        float slow=std::clamp(3*s.sustained+.8f*bass,0.f,1.f);
        float base=float(1000./s.rate)/s.now[release];
        float adaptive=(1-slow)*(2.f+4.f*style)+slow*.65f;
        float speed=base*(1+s.now[autoRelease]*(adaptive-1));
        for(int c=0;c<channels;++c) {
            float p=std::lerp(std::abs(preview.clipped[c]),hottest,s.now[link]*.01f);
            float g=s.main[c].tick(preview.ceiling/std::max(preview.ceiling,p),advance,speed);
            m.main[c]=m.clipped[c]*g;
            m.gr=std::max(m.gr,1-g);
        }
        float detector=s.detector.peak(s.tpKernel,m.main,channels);
        float ceilingHere=s.at(offset+half).ceiling;
        float safe=ceilingHere*.9806f;
        float guard=s.guard.tick(safe/std::max(detector,safe),s.guardK);
        auto& o=s.at(s.latency);
        float result[2]{};
        for(int c=0;c<channels;++c) result[c]=o.main[c]*guard;
        s.input.push(o.dry,channels); s.output.push(result,channels);
        s.tp=std::max(s.tp,s.meter.peak(s.tpKernel,result,channels));
        s.peakIn=std::max(s.peakIn,absMax(o.driven));
        s.peakOut=std::max(s.peakOut,absMax(result));
        s.maxCut=std::max(s.maxCut,o.cut);
        s.maxGr=std::max(s.maxGr,1-guard*(1-o.gr));
        if(s.maxGr>0) s.gr=std::max(s.gr,-db(1-s.maxGr));
        if(++s.bucket>=s.bucketSize) {
            int pos=display.head.load();
            auto& h=display.history[pos];
            h.input=s.peakIn; h.output=s.peakOut; h.clip=-db(1-s.maxCut); h.reduction=-db(1-s.maxGr);
            display.currentGR=h.reduction.load();
            display.head=(pos+1)%Display::size;
            s.bucket=0; s.peakIn=s.peakOut=s.maxCut=s.maxGr=0;
        }
        s.cursor=(s.cursor+1)%int(s.frames.size());
        if(listen==Listen::bypass || listen==Listen::master) {
            for(int c=0;c<channels;++c)
                data[c][i]=listen==Listen::bypass ? o.dry[c]:result[c];
            continue;
        }
        s.wet+=s.smooth*((listen==Listen::match?s.trimWet:0.f)-s.wet);
        s.dry+=s.smooth*((listen==Listen::dry?s.trimDry:0.f)-s.dry);
        s.delta+=s.smooth*((listen==Listen::delta?1.f:0.f)-s.delta);
        for(int c=0;c<channels;++c) {
            float audition=s.wet*result[c]+s.dry*o.dry[c]+s.delta*(o.driven[c]-result[c]);
            data[c][i]=std::clamp(audition,-o.ceiling,o.ceiling);
        }
    }
    s.publish(display);
}
}
