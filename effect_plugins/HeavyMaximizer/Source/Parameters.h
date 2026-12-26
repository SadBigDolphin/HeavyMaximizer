#pragma once
#include <array>
namespace heavy {
struct Spec { const char *id, *name; float low, high, step, initial; const char* unit; };
enum Index { gain, character, ceiling, autoRelease, release, lookahead, link, oversampling, target, oversamplingEnabled, count };
inline constexpr std::array<Spec, count> specs {{
    { "gain", "Gain", -12, 30, 0.10f, 0, "dB" },
    { "character", "Character", 0, 100, 1.00f, 0, "%" },
    { "ceiling", "Ceiling", -12, 0, 0.01f, -1, "dBTP" },
    { "autoRelease", "Auto Release", 0, 1, 1.00f, 1, "" },
    { "release", "Release", 10, 1000, 1.00f, 150, "ms" },
    { "lookahead", "Lookahead", 1, 20, 0.10f, 5, "ms" },
    { "link", "Stereo Link", 0, 100, 1.00f, 100, "%" },
    { "oversampling", "Oversampling", 0, 2, 1.00f, 1, "" },
    { "target", "Target LUFS", -24, -5, 0.10f, -12, "LUFS" },
    { "oversamplingEnabled", "Oversampling Enabled", 0, 1, 1.00f, 0, "" },
}};
struct Settings {
    std::array<float,count> values {};
    Settings() { for (int i=0; i<count; ++i) values[i]=specs[i].initial; }
    float& operator[](int i) { return values[i]; }
    float operator[](int i) const { return values[i]; }
};
}
