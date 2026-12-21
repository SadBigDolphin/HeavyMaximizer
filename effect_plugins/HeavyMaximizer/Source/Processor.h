#pragma once
#include "Engine.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <thread>

namespace heavy {
using Tree=juce::AudioProcessorValueTreeState;
struct Services {
    Display& display;
    Capture capture;
    std::atomic<Listen> listen{Listen::master};
    explicit Services(Display& d):display(d){}
};
class Processor final: public juce::AudioProcessor {
    std::array<std::atomic<float>*,count> params{};
    Engine engine;
    std::thread worker;
    std::atomic<bool> stop{};
    void stopWorker();
public:
    Tree tree;
    Services services{engine.display};
    Processor();
    ~Processor() override;
    const juce::String getName() const override { return "Heavy Maximizer"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return engine.tailSeconds(); }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int,const juce::String&) override {}
    void prepareToPlay(double,int) override;
    void releaseResources() override;
    void reset() override { engine.reset(); }
    void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&,juce::MidiBuffer&) override;
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*,int) override;
};
}
