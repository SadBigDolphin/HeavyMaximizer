#pragma once
#include "Parameters.h"
#include <atomic>
#include <memory>
#include <vector>
namespace heavy {
struct Point {
    std::atomic<float> input{}, output{}, clip{}, reduction{};
};
struct Display {
    std::atomic<float> shortIn{-100}, shortOut{-100}, integratedIn{-100}, integratedOut{-100};
    std::atomic<float> maxTP{-100}, maxGR{}, currentGR{};
    static constexpr int size=480;
    Point history[size];
    std::atomic<int> head{};
    std::atomic<bool> clear{};
};
enum class Listen { master, match, dry, delta, bypass };
struct Capture {
    enum Stage { idle, arm, recording, finish, ready, analysing, done, failed };
    std::atomic<int> stage{idle}, progress{};
    std::atomic<float> seconds{};
    std::vector<float> audio[2];
    int length{}, channels{};
    double rate{};
    Settings used;
    float suggested{}, predicted{}, reduction{}, efficiency{};
    void prepare(double sampleRate);
    void push(float* const* data, int nch, int frames, const Settings& s);
    void analyse(const std::atomic<bool>& cancel);
};
class Engine {
public:
    Engine();
    ~Engine();
    void prepare(double rate);
    void reset();
    void process(float* const* data, int channels, int frames, const Settings&, Listen = Listen::master);
    int latencySamples() const;
    double tailSeconds() const;
    Display display;
private:
    struct State;
    std::unique_ptr<State> state;
};
}
