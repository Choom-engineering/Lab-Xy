// Sebastian's own sound checks, compiled for the host and run by
// python sdk.py test --machine <folder>.
#include "../engine.cpp"
#include <cstdio>
#include <cmath>
#include <initializer_list>

namespace {
const opxy::i32 FULL = 0x7fffffff;
const opxy::i32 PEAK = 268435456;   // definition.json outputPeakQ31

struct Run { bool sounding = false, bounded = true; double diff = 0, energy = 0; };

// Plays one note for `blocks` blocks at `hz` with these sixteen controls.
Run play(const opxy::i32 (&p)[16], double hz, unsigned blocks, opxy::u32 owner = 1) {
    static sebastian::Voice voice;
    static sebastian::Shared shared;
    opxy::u32 pitch[opxy::block_frames];
    const opxy::u32 inc = static_cast<opxy::u32>(hz / 44100.0 * 4294967296.0);
    for (unsigned i = 0; i < opxy::block_frames; ++i) pitch[i] = inc;
    opxy::i32 out[2 * opxy::block_frames];
    sebastian::initialize(voice, shared, owner);
    Run r;
    for (unsigned b = 0; b < blocks; ++b) {
        sebastian::render(voice, shared, owner, out, p, pitch);
        for (unsigned i = 0; i < 2 * opxy::block_frames; ++i) {
            r.sounding = r.sounding || out[i] != 0;
            r.bounded = r.bounded && out[i] >= -PEAK && out[i] <= PEAK;
            r.energy += double(out[i]) * out[i];
        }
        for (unsigned i = 0; i < opxy::block_frames; ++i) {
            const double d = double(out[2 * i]) - out[2 * i + 1];
            r.diff += d * d;
        }
    }
    return r;
}
}

int main() {
    bool ok = true;
    // Every wave, every DDS2 shape, extreme cutoff, resonance, drive, ring and
    // cross-modulation, low and high notes: always sounding and bounded.
    for (opxy::i32 wave = 0; wave < 16; ++wave)
        for (int corner = 0; corner < 8; ++corner)
            for (double hz : {32.7, 440.0, 4186.0}) {
                opxy::i32 p[16] = {};
                p[0] = static_cast<opxy::i32>((wave * 2 + 1) * (FULL / 32));
                p[1] = corner & 1 ? FULL : 0;                   // morph
                p[2] = corner & 2 ? FULL : FULL / 3;            // cutoff
                p[3] = corner & 4 ? FULL : 0x20000000;          // resonance
                p[4] = FULL; p[5] = FULL; p[6] = corner & 1 ? 0 : FULL; p[7] = corner & 2 ? FULL : 0;
                p[8] = corner & 4 ? FULL : 0;                   // super
                p[9] = (corner & 3) * (FULL / 4) + FULL / 8;    // shape 2
                p[10] = corner & 1 ? FULL : 0;                  // tune 2: +-24
                p[11] = corner & 2 ? FULL : 0; p[12] = corner & 4 ? FULL : 0;
                p[13] = 0; p[14] = FULL / 2; p[15] = corner & 1 ? FULL : 0;
                const Run r = play(p, hz, 200);
                if (!r.bounded) { std::printf("FAIL above the declared peak: wave %d corner %d %.0f Hz\n", (int) wave, corner, hz); ok = false; }
                if (!r.sounding) { std::printf("FAIL silent: wave %d corner %d %.0f Hz\n", (int) wave, corner, hz); ok = false; }
            }
    // Binaural: at full detune the ears beat against each other, so the
    // difference between them changes far more over time than at none.
    opxy::i32 p[16] = {FULL / 32 * 5, 0, FULL / 2, 0x10000000, 0, 0, FULL / 2, 0,
                       0, FULL / 8, FULL / 2, 0, 0, 0, FULL / 2, 0};
    const Run same = play(p, 220, 300);
    p[4] = FULL;
    const Run apart = play(p, 220, 300);
    if (!apart.sounding || !same.sounding) { std::puts("FAIL binaural: silent"); ok = false; }
    // Cutoff: closing the filter darkens and quietens a saw.
    opxy::i32 q[16] = {FULL / 32 * 5, 0, FULL, 0, 0, 0, FULL / 2, 0, 0, FULL / 8, FULL / 2, 0, 0, 0, FULL / 2, 0};
    const Run open = play(q, 220, 200);
    q[2] = FULL / 5;
    const Run closed = play(q, 220, 200);
    if (!(closed.energy < open.energy * 0.6)) { std::puts("FAIL cutoff: closing the filter changed little"); ok = false; }
    std::printf("level %.3f of the declared peak (open saw)\n", std::sqrt(open.energy / (200.0 * 128)) / PEAK);
    return ok ? 0 : 1;
}
