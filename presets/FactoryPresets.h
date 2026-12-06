#pragma once
#include <JuceHeader.h>
#include <array>

struct FactoryPreset {
    const char* name;
    float depth, mix, attack, release, q, output;
    float thresholds[6], ratios[6], priorities[6];
};

static constexpr std::array<FactoryPreset, 7> FACTORY_PRESETS = {{
    {"Kick vs Bass",      -18.0f, 100.0f,  1.0f,  50.0f, 6.0f, 0.0f,
     {-12,-18,-24,-30,-30,-30}, {4,3,2,1,1,1}, {90,80,60,40,20,10}},
    {"Vocal Clarity",     -12.0f, 100.0f,  5.0f,  80.0f, 4.0f, 0.0f,
     {-18,-12,-12,-15,-18,-24}, {3,4,4,3,2,2}, {40,70,90,80,60,30}},
    {"Mastering",          -6.0f, 100.0f, 10.0f, 200.0f, 2.0f, 0.0f,
     {-24,-18,-18,-18,-18,-18}, {2,2,2,2,2,2}, {60,60,70,70,60,60}},
    {"EDM Punch",         -24.0f, 100.0f,  0.5f,  30.0f, 8.0f, 0.0f,
     {-12,-18,-24,-30,-30,-30}, {5,4,3,2,1,1}, {95,85,65,40,20,10}},
    {"Guitar Separation", -15.0f, 100.0f,  8.0f, 100.0f, 5.0f, 0.0f,
     {-24,-18,-12,-12,-15,-18}, {2,3,4,4,3,2}, {30,50,80,90,70,40}},
    {"Vocal Podcast",     -10.0f,  80.0f, 15.0f, 150.0f, 3.0f, 2.0f,
     {-20,-15,-12,-12,-15,-20}, {2,3,4,3,2,2}, {20,40,90,85,50,30}},
    {"Cymbal Separation", -12.0f, 100.0f, 20.0f, 300.0f, 3.0f, 0.0f,
     {-30,-30,-24,-18,-12,-10}, {1,1,2,3,4,5}, {10,10,30,60,85,95}}
}};
