#pragma once
#include <opxy/audio.hpp>

namespace sebastian {
using opxy::i32;
using opxy::u32;

// One ear: the plugin's "engine". A binaural voice runs two, left and right,
// detuned and filtered apart; at Binaural 0 they play the same note.
struct Ear {
    u32 phase1;        // DDS1, the wavetable oscillator
    u32 side_up;       // DDS1 Super: the two detuned copies
    u32 side_down;
    u32 phase2;        // DDS2
    i32 last2;         // DDS2's last output, for cross-modulation
    i32 stage[4];      // the ladder's four poles
    i32 drift;         // slow random walk, Q31 of +-1
    i32 drift_offset;  // a fixed "component" offset per ear
};

struct Voice {
    Ear ear[2];
    i32 env;           // filter envelope, Q31
    u32 env_stage;     // 0 attack, 1 decay/sustain
    u32 noise;         // xorshift state
    u32 started;
};

// Voices share nothing.
struct Shared {};
}
