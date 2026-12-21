#include <juce_audio_processors/juce_audio_processors.h>
#include <iostream>
using namespace juce;
int main(int argc,char** argv) {
    ScopedJuceInitialiser_GUI init;
    if(argc!=3) return 1;
    VST3PluginFormat format;
    OwnedArray<PluginDescription> types;
    auto cwd=File::getCurrentWorkingDirectory();
    format.findAllTypesForFile(types,cwd.getChildFile(argv[1]).getFullPathName());
    if(types.size()!=1 || types[0]->name!="Heavy Maximizer" || types[0]->isInstrument) return 2;
    String error;
    auto plug=format.createInstanceFromDescription(*types[0],48000,257,error);
    if(!plug) { std::cerr<<error; return 3; }
    auto manifest=JSON::parse(cwd.getChildFile(argv[2]));
    auto* params=manifest["parameters"].getArray();
    if(!params || params->size()!=10 || plug->getParameters().size()<params->size()) return 4;
    for(int i=0;i<params->size();++i) {
        auto* p=plug->getParameters()[i];
        std::cout<<p->getName(80)<<" ";
        if(p->getName(80)!=params->getReference(i)["name"].toString() || !p->isAutomatable()) return 5;
    }
    plug->setPlayConfigDetails(2,2,48000,257);
    plug->prepareToPlay(48000,257);
    auto* p=plug->getParameters()[0];
    auto* enabled=plug->getParameters()[9];
    enabled->setValueNotifyingHost(0.f);
    plug->getParameters()[1]->setValueNotifyingHost(1.f);
    p->setValueNotifyingHost(.5f);
    MemoryBlock snapshot;
    plug->getStateInformation(snapshot);
    p->setValueNotifyingHost(.1f);
    enabled->setValueNotifyingHost(1.f);
    plug->setStateInformation(snapshot.getData(),int(snapshot.getSize()));
    if(std::abs(p->getValue()-.5f)>.001f || enabled->getValue()!=0.f) return 6;
    AudioBuffer<float> b(2,257);
    MidiBuffer m;
    float maximum=0;
    for(int i=0;i<40;++i) {
        for(int c=0;c<2;++c) for(int j=0;j<257;++j) b.setSample(c,j,float(std::sin(.1*(j+257*i))));
        plug->processBlock(b,m);
        maximum=std::max(maximum,b.getMagnitude(0,257));
    }
    if(maximum<.5f || maximum>.892f || plug->getLatencySamples()<=0) return 7;
    {
        std::unique_ptr<AudioProcessorEditor> e(plug->createEditorIfNeeded());
        if(!e || !e->createComponentSnapshot(e->getLocalBounds()).isValid()) return 8;
        plug->editorBeingDeleted(e.get());
    }
    plug->releaseResources();
    std::cout<<"\nVST3 loaded, latency "<<plug->getLatencySamples()<<" samples, max "<<maximum<<"\n";
}
