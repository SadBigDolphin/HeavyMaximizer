#include "Processor.h"
#include "Meter.h"
#include <iostream>
#include <random>
#include <set>

using namespace heavy;
using juce::String;
using juce::AudioBuffer;
constexpr double pi=std::numbers::pi;
static void check(bool ok,String msg) {
    if(!ok) throw std::runtime_error(msg.toStdString());
}
static void set(Processor& p,int index,float v) {
    auto* par=p.tree.getParameter(specs[index].id);
    par->setValueNotifyingHost(par->convertTo0to1(v));
}
static void parameters(juce::File file) {
    Processor a,b;
    auto doc=juce::JSON::parse(file);
    auto* list=doc["parameters"].getArray();
    check(list && list->size()==count && a.getParameters().size()==count && doc["plugin"]==a.getName(),"manifest");
    std::set<String> seen;
    for(int i=0;i<count;++i) {
        auto& j=list->getReference(i);
        auto* p=a.tree.getParameter(j["id"].toString());
        check(p && p==a.getParameters()[i] && j["name"]==p->getName(64) && seen.insert(p->getName(64)).second,"identity");
        auto r=p->getNormalisableRange();
        check(std::abs(p->convertFrom0to1(p->getDefaultValue())-float(j["default"]))<.001f,"default "+p->getName(64));
        if(i==oversampling) {
            auto* c=dynamic_cast<juce::AudioParameterChoice*>(p);
            check(c && j["type"]=="choice" && c->choices.size()==j["choices"].size(),"choice");
            for(int n=0;n<c->choices.size();++n) check(c->choices[n]==j["choices"][n].toString(),"choice order");
        } else if(i==autoRelease || i==oversamplingEnabled) check(j["type"]=="bool" && dynamic_cast<juce::AudioParameterBool*>(p),"switch");
        else check(j["type"]=="float" && float(j["min"])==r.start && float(j["max"])==r.end &&
                   float(j["step"])==r.interval && float(j["skew"])==r.skew && j["unit"]==p->getLabel(),"range");
        for(float x:{0.f,.5f,1.f}) {
            auto y=p->convertFrom0to1(x);
            check(std::abs(p->convertFrom0to1(p->convertTo0to1(y))-y)<.001f,"normalisation");
        }
        set(a,i,specs[i].initial==specs[i].high?specs[i].low:specs[i].high);
    }
    juce::MemoryBlock state;
    a.getStateInformation(state);
    for(int i=0;i<count;++i) set(a,i,specs[i].initial);
    a.setStateInformation(state.getData(),int(state.getSize()));
    for(int i=0;i<count;++i)
        check(a.getParameters()[i]->getValue()!=b.getParameters()[i]->getValue(),"state / instance");
    std::cout<<"Manifest, automation and state OK\n";
}

static void oversamplingMenu() {
    Processor p;
    auto* ratio=p.tree.getParameter("oversampling");
    auto* enabled=p.tree.getParameter("oversamplingEnabled");
    auto old=p.tree.copyState();
    old.removeChild(old.getChildWithProperty("id","oversamplingEnabled"),nullptr);
    juce::MemoryBlock legacy;
    juce::AudioProcessor::copyXmlToBinary(*old.createXml(),legacy);
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    auto* panel=editor->getChildComponent(0);
    juce::ComboBox* menu=nullptr;
    for(auto* child:panel->getChildren())
        if(auto* box=dynamic_cast<juce::ComboBox*>(child)) menu=box;
    check(menu && menu->getNumItems()==4 && menu->getText()=="Off" && enabled->getValue()==0,"default menu");
    menu->setSelectedItemIndex(2,juce::sendNotificationSync);
    menu->setSelectedItemIndex(0,juce::sendNotificationSync);
    check(menu->getText()=="Off" && enabled->getValue()==0 && ratio->getValue()==.5f,"disable oversampling");
    p.setStateInformation(legacy.getData(),int(legacy.getSize()));
    check(enabled->getValue()==1 && menu->getText()=="8x","legacy recall");
    for(int i=0;i<3;++i) {
        menu->setSelectedItemIndex(0,juce::sendNotificationSync);
        menu->setSelectedItemIndex(i+1,juce::sendNotificationSync);
        check(enabled->getValue()==1 && ratio->getValue()==i*.5f && menu->getSelectedItemIndex()==i+1,"menu ratio");
    }
    set(p,oversamplingEnabled,0);
    set(p,oversampling,0);
    check(menu->getText()=="Off","automation while disabled");
    set(p,oversamplingEnabled,1);
    check(menu->getText()=="4x","restore selected factor");
    std::cout<<"Off menu and legacy mapping OK\n";
}

// Independent 16x, 128-tap Hann interpolation, including both edges.
static double reference(const AudioBuffer<float>& audio) {
    static double kernel[16][128]{};
    for(int p=0;p<16;++p) {
        double sum=0;
        for(int k=0;k<128;++k) {
            double t=pi*(k-63-p/16.);
            sum+=kernel[p][k]=(t==0?1:std::sin(t)/t)*(.5+.5*std::cos(t/64));
        }
        for(double& x:kernel[p]) x/=sum;
    }
    double max=0;
    for(int c=0;c<audio.getNumChannels();++c) {
        std::vector<double> line(audio.getNumSamples()+256);
        std::copy_n(audio.getReadPointer(c),audio.getNumSamples(),line.begin()+128);
        for(int i=0;i<audio.getNumSamples()+128;++i) {
            for(auto& phase:kernel) {
                double a=0,b=0,d=0,e=0;
                for(int j=0;j<128;j+=4) {
                    a+=line[i+j]*phase[j]; b+=line[i+j+1]*phase[j+1];
                    d+=line[i+j+2]*phase[j+2]; e+=line[i+j+3]*phase[j+3];
                }
                max=std::max(max,std::abs(a+b+d+e));
            }
        }
    }
    return 20*std::log10(max);
}
static void safety() {
    double worst=-100;
    for(int sr:{44100,48000,88200,96000,176400,192000}) {
        Engine engine; engine.prepare(sr);
        int delay=engine.latencySamples();
        for(int mode=0;mode<4;++mode) {
            engine.reset();
            Settings s;
            s[gain]=mode==2?24:9; s[character]=std::min(100.f,mode*50.f);
            s[oversamplingEnabled]=mode==3 ? 0.f : 1.f;
            if(mode!=3) s[oversampling]=float(mode);
            s[ceiling]=mode==2?-6.f:mode==1?-1.f:0.f;
            s[lookahead]=mode==2?1:5; s[heavy::link]=mode==1?0:100;
            int channels=mode==0?1:2;
            AudioBuffer<float> b(channels,delay+13000);
            b.clear();
            std::mt19937 rng(772);
            for(int c=0;c<channels;++c) for(int i=0;i<12600;++i) {
                float x=i==0||i==12599?1.f:0.f;
                if(i>300 && i<2600) x=float(std::sin(pi*.5*i+pi*.25));
                if(i>=2600 && i<4800) x=float(std::sin(pi*.90*i+.31));
                if(i>=4800 && i<8000) x=float(.88*std::sin(2*pi*60*i/sr)+(i%901==0&&c==0?.9:0));
                if(i>=8000 && i<11900) x=std::uniform_real_distribution<float>(-1,1)(rng);
                b.setSample(c,i,x);
            }
            for(int off=0;off<b.getNumSamples();) {
                int n=std::min((off%2==0?257:32),b.getNumSamples()-off);
                auto data=b.getArrayOfWritePointers();
                float* p[]{data[0]+off,channels==2?data[1]+off:nullptr};
                engine.process(p,channels,n,s);
                off+=n;
            }
            double peak=reference(b);
            std::cout<<sr<<" mode "<<mode<<" measured "<<engine.display.maxTP.load()<<" reference "<<peak<<" ceiling "<<s[ceiling]<<"\n";
            check(std::isfinite(peak) && peak>s[ceiling]-2,"level");
            worst=std::max(worst,peak-s[ceiling]);
        }
    }
    std::cout<<"Worst dBTP relative to ceiling "<<worst<<"\n";
    check(worst<=0,"true peak overshoot");
}
static void automation() {
    Engine a,b;
    a.prepare(48000); b.prepare(48000);
    Settings s;
    const int latency=a.latencySamples();
    AudioBuffer<float> impulse(1,latency+32);
    impulse.clear(); impulse.setSample(0,0,.1f);
    a.process(impulse.getArrayOfWritePointers(),1,impulse.getNumSamples(),s);
    check(impulse.getSample(0,latency)==.1f && impulse.getMagnitude(0,latency)==0,"clean latency");
    a.reset();
    std::mt19937 rng(9031);
    AudioBuffer<float> test(2,48000);
    test.clear();
    for(int i=0;i<44000;++i) {
        double f=double(i)/44000;
        float x=float(std::sin(pi*(.8+.099*f)*i));
        test.setSample(0,i,x);
        test.setSample(1,i,std::uniform_real_distribution<float>(-1,1)(rng));
    }
    s[gain]=16;
    for(int off=0;off<test.getNumSamples();off+=512) {
        int n=std::min(512,test.getNumSamples()-off);
        s[lookahead]=(off/512)%2 ? 1:20;
        s[character]=(off/512)%2 ? 0:100;
        s[oversampling]=float((off/512)%3);
        s[oversamplingEnabled]=(off/4096)%2 ? 1.f:0.f;
        s[ceiling]=off<16384?-1.f:-9.f;
        float* p[]{test.getWritePointer(0,off),test.getWritePointer(1,off)};
        AudioBuffer<float> compare(2,n);
        for(int c=0;c<2;++c) compare.copyFrom(c,0,p[c],n);
        a.process(p,2,n,s);
        for(int i=0;i<n;i+=17) {
            float* q[]{compare.getWritePointer(0,i),compare.getWritePointer(1,i)};
            b.process(q,2,std::min(n-i,17),s);
        }
        for(int c=0;c<2;++c) for(int j=0;j<n;++j)
            check(std::isfinite(p[c][j]) && p[c][j]==compare.getSample(c,j),"block invariance");
    }
    auto start=16384+latency;
    AudioBuffer<float> tail(test.getArrayOfWritePointers(),2,start,test.getNumSamples()-start);
    auto tp=reference(test), after=reference(tail);
    std::cout<<"Automation: "<<tp<<" -> "<<after<<" dBTP\n";
    check(tp<=-1 && after<=-9,"automation TP");
}
static void music(juce::File source,juce::File dir) {
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader(wav.createReaderFor(source.createInputStream().release(),true));
    check(reader && reader->numChannels==2,"stereo wav");
    Engine e; e.prepare(reader->sampleRate);
    auto n=int(reader->lengthInSamples);
    AudioBuffer<float> data(2,n+e.latencySamples()+256);
    data.clear();
    reader->read(&data,0,n,0,true,true);
    Settings s; s[gain]=12; s[character]=55;
    auto start=juce::Time::getMillisecondCounterHiRes();
    e.process(data.getArrayOfWritePointers(),2,data.getNumSamples(),s);
    std::cout<<"Music: "<<e.display.integratedIn.load()<<" -> "<<e.display.integratedOut.load()
             <<" LUFS, max TP "<<e.display.maxTP.load()<<" dBTP, max GR "<<e.display.maxGR.load()
             <<" dB; render time "<<(juce::Time::getMillisecondCounterHiRes()-start)/1000<<" seconds\n";
    std::unique_ptr<juce::OutputStream> file=dir.getChildFile("HeavyMaster.wav").createOutputStream();
    check(file!=nullptr,"wav output");
    file->setPosition(0);
    static_cast<juce::FileOutputStream*>(file.get())->truncate();
    auto options=juce::AudioFormatWriterOptions().withSampleRate(reader->sampleRate).withNumChannels(2).withBitsPerSample(24);
    auto writer=wav.createWriterFor(file,options);
    check(writer && writer->writeFromAudioSampleBuffer(data,e.latencySamples(),n),"wav write");
}
static void learnTest() {
    Capture c;
    c.prepare(44100);
    Settings s; s[target]=-12.f;
    float wave[512]; float* data[]{wave};
    c.stage=Capture::arm;
    for(int i=0;i<110;++i) {
        for(int j=0;j<512;++j) wave[j]=.1f*float(std::sin(2*pi*1000*(i*512+j)/44100));
        c.push(data,1,512,s);
    }
    c.stage=Capture::finish; c.push(data,1,0,s);
    check(c.stage==Capture::ready,"learn capture");
    std::atomic<bool> cancel{};
    c.analyse(cancel);
    std::cout<<"Learn "<<c.suggested<<" dB -> "<<c.predicted<<" LUFS\n";
    check(c.stage==Capture::done && std::abs(c.suggested-11)<.25f,"learn result");
}
static void monitor() {
    Processor a;
    a.prepareToPlay(48000,256);
    set(a,gain,18);
    juce::MidiBuffer midi;
    auto delay=a.getLatencySamples();
    AudioBuffer<float> buf(2,delay+256);
    buf.clear(); buf.setSample(0,0,.7f);
    a.processBlockBypassed(buf,midi);
    check(buf.getSample(0,delay)==.7f && buf.getMagnitude(0,delay)==0,"bypass delay");
    a.reset();
    auto render=[&](Listen listen) {
        a.services.listen=listen;
        buf.clear(); buf.setSample(0,0,.7f);
        a.processBlock(buf,midi);
        return buf.getSample(0,delay);
    };
    auto normal=render(Listen::master);
    for(auto l:{Listen::match,Listen::dry,Listen::delta}) {
        a.reset(); a.setNonRealtime(true);
        check(render(l)==normal,"offline monitoring");
    }
    a.setNonRealtime(false);
    a.reset();
    check(std::abs(render(Listen::dry)-normal)>.02f,"live monitor");
    juce::MemoryBlock saved;
    a.getStateInformation(saved);
    a.setStateInformation(saved.getData(),int(saved.getSize()));
    check(a.services.listen==Listen::master,"monitor state");
}
static void preview(juce::File dir) {
    Processor a,b;
    a.prepareToPlay(48000,256); b.prepareToPlay(48000,256);
    set(a,gain,8.5f); set(a,character,65);
    juce::MidiBuffer midi;
    AudioBuffer<float> buf(2,256);
    std::mt19937 rng(23);
    for(int i=0;i<1200;++i) {
        for(int j=0;j<256;++j) {
            double t=(i*256+j)/48000.;
            double beat=std::fmod(t,.46);
            double level=.63+.29*std::sin(2*pi*t*.6);
            double v=.64*std::exp(-18*beat)*std::sin(2*pi*(58*beat-1.4*std::exp(-beat*60)))
                    +level*(.18*std::sin(2*pi*110*t)+.10*std::sin(2*pi*329*t)+.09*std::sin(2*pi*440*t));
            for(int c=0;c<2;++c) buf.setSample(c,j,float(v+.24*std::exp(-22*std::fmod(t,.23))*std::uniform_real_distribution<float>(-1,1)(rng)));
        }
        a.processBlock(buf,midi);
        if(i==700) b.reset();
    }
    auto& d=a.services.display;
    std::cout<<"Example "<<d.integratedIn.load()<<" to "<<d.integratedOut.load()<<" LUFS, "<<d.maxTP.load()<<" dBTP\n";
    check(d.integratedOut>d.integratedIn+2 && d.maxTP<=-1 && b.services.display.maxTP==-100,"loudness / isolation");
    std::unique_ptr<juce::AudioProcessorEditor> editor(a.createEditor());
    auto picture=editor->createComponentSnapshot(editor->getLocalBounds());
    juce::FileOutputStream stream(dir.getChildFile("HeavyMaximizer.png"));
    stream.setPosition(0); stream.truncate();
    check(juce::PNGImageFormat().writeImageToStream(picture,stream),"preview");
}
int main(int argc,char** argv) try {
    juce::ScopedJuceInitialiser_GUI gui;
    juce::ScopedNoDenormals denormal;
    check(argc==3 || argc==4,"Supply manifest and build directory, optionally a stereo WAV");
    auto root=juce::File::getCurrentWorkingDirectory();
    parameters(root.getChildFile(argv[1]));
    oversamplingMenu();
    monitor();
    preview(root.getChildFile(argv[2]));
    if(argc==4) music(root.getChildFile(argv[3]),root.getChildFile(argv[2]));
    learnTest();
    safety();
    automation();
    return 0;
} catch(const std::exception& e) { std::cerr<<e.what()<<"\n";return 1; }
