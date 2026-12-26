#include "Processor.h"

namespace heavy {
static Tree::ParameterLayout makeLayout() {
    Tree::ParameterLayout result;
    for(int i=0;i<count;++i) {
        auto p=specs[i];
        juce::ParameterID id(p.id,1);
        if(i==autoRelease || i==oversamplingEnabled)
            result.add(std::make_unique<juce::AudioParameterBool>(id,p.name,p.initial!=0));
        else if(i==oversampling)
            result.add(std::make_unique<juce::AudioParameterChoice>(id,p.name,juce::StringArray{"4x","8x","16x"},int(p.initial)));
        else
            result.add(std::make_unique<juce::AudioParameterFloat>(id,p.name,
                juce::NormalisableRange<float>(p.low,p.high,p.step),p.initial,
                juce::AudioParameterFloatAttributes().withLabel(p.unit)));
    }
    return result;
}
Processor::Processor():AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true)
     .withOutput("Output",juce::AudioChannelSet::stereo(),true)),tree(*this,nullptr,"HeavyMaximizer",makeLayout()) {
    for(int i=0;i<count;++i) params[i]=tree.getRawParameterValue(specs[i].id);
}
bool Processor::isBusesLayoutSupported(const BusesLayout& l) const {
    auto in=l.getMainInputChannelSet();
    return in==l.getMainOutputChannelSet() && (in==juce::AudioChannelSet::mono() || in==juce::AudioChannelSet::stereo());
}
void Processor::stopWorker() {
    stop=true;
    if(worker.joinable()) worker.join();
}
Processor::~Processor() { stopWorker(); }
void Processor::releaseResources() { stopWorker(); }
void Processor::prepareToPlay(double rate,int) {
    stopWorker();
    engine.prepare(rate);
    setLatencySamples(engine.latencySamples());
    services.listen=Listen::master;
    services.capture.prepare(rate);
    stop=false;
    worker=std::thread([this] {
        juce::ScopedNoDenormals noDenormals;
        while(!stop.load()) {
            int expected=Capture::ready;
            auto& c=services.capture;
            if(c.stage.compare_exchange_strong(expected,Capture::analysing)) {
                c.progress=0;
                c.analyse(stop);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
    });
}
void Processor::processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    Settings s;
    for(int i=0;i<count;++i) s[i]=params[i]->load();
    auto p=b.getArrayOfWritePointers();
    if(!isNonRealtime()) services.capture.push(p,b.getNumChannels(),b.getNumSamples(),s);
    engine.process(p,b.getNumChannels(),b.getNumSamples(),s,isNonRealtime()?Listen::master:services.listen.load());
}
void Processor::processBlockBypassed(juce::AudioBuffer<float>& b,juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    Settings s;
    for(int i=0;i<count;++i) s[i]=params[i]->load();
    engine.process(b.getArrayOfWritePointers(),b.getNumChannels(),b.getNumSamples(),s,Listen::bypass);
}
void Processor::getStateInformation(juce::MemoryBlock& dest) {
    if(auto xml=tree.copyState().createXml()) copyXmlToBinary(*xml,dest);
}
void Processor::setStateInformation(const void* data,int bytes) {
    if(auto xml=getXmlFromBinary(data,bytes); xml && xml->hasTagName("HeavyMaximizer")) {
        auto restored=juce::ValueTree::fromXml(*xml);
        for(auto current:tree.copyState()) {
            auto id=current.getProperty("id").toString();
            if(!restored.getChildWithProperty("id",id).isValid()) {
                auto copy=current.createCopy();
                copy.setProperty("value",id==specs[oversamplingEnabled].id ? 1.f : tree.getParameterRange(id).convertFrom0to1(tree.getParameter(id)->getDefaultValue()),nullptr);
                restored.appendChild(copy,nullptr);
            }
        }
        tree.replaceState(restored);
        services.listen=Listen::master;
    }
}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new heavy::Processor; }
