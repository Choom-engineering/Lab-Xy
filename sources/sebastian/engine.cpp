// Sebastian on the OP-XY: the plugin's binaural hybrid voice in fixed point.
//
// Per voice, two ears (left, right), each one "engine" of the plugin:
//   DDS1  16 band-limited waves (the plugin's own spectra), morphing to the next
//         wave, with Super: two copies detuned either side
//   DDS2  saw, square, triangle or noise, tuned -24..+24 semitones, mixed in,
//         ring-modulated with DDS1 and cross-modulating its phase
//   VCF   a 24 dB ladder with resonance and drive, swept by its own AD envelope
//         and the keyboard
//   Drift a slow random walk on each ear's pitch, plus a fixed offset
// The ears are detuned (Binaural, up to 12 cents each way) and their filters set
// apart. The OP-XY's own amp envelope, filter, LFOs and effects follow.
#include "core.h"
#include <opxy/q31.hpp>
#include "tables.h"

namespace sebastian {
namespace {

using opxy::q31::multiply;
using opxy::q31::shift_left;

const u32 SAMPLE_RATE = 44100;
const i32 SUSTAIN = 0x33333333;          // filter envelope sustain, 0.4
const i32 LOG2_C4 = 1612374;             // log2 of middle C's phase increment, Q16
const i32 CUTOFF_OCTAVES = 643149;       // log2(18000 / 20) in Q16: the Cutoff control's span
const i32 SUPER_CENTS_Q8 = 30 * 256;     // Super: copies up to 30 cents either side
const i32 CENT_Q31 = 1240795;            // 2^(1/1200) - 1

inline u32 clz(u32 v) { return v ? static_cast<u32>(__builtin_clz(v)) : 32; }

// A control's enum choice, as stock quantizes it.
inline u32 choice(i32 word, u32 count) {
    const u32 c = ((static_cast<u32>(word < 0 ? 0 : word) >> 16) * count) >> 15;
    return c < count ? c : count - 1;
}

// log2 of a phase increment, Q16.
inline i32 log2_inc(u32 inc) {
    if (!inc) return 0;
    const u32 e = 31 - clz(inc);
    const u32 m = e >= 6 ? (inc >> (e - 6)) & 63 : (inc << (6 - e)) & 63;
    return static_cast<i32>(e << 16) + seb_log2[m];
}

// 2^(x) - 1 for x in [0, 1) given as Q16: Q31.
inline i32 exp2_fraction(i32 frac_q16) {
    const u32 i = static_cast<u32>(frac_q16) >> 10;
    const i32 f = (frac_q16 & 1023) << 21;
    const i32 a = seb_exp2[i], b = seb_exp2[i + 1];
    return a + multiply(b - a, f);
}

// An increment shifted by a few cents (Q8), linear in cents: exact enough within +-60.
inline u32 detune(u32 inc, i32 cents_q8) {
    const i32 f = (cents_q8 * (CENT_Q31 >> 8));
    return inc + static_cast<u32>(multiply(static_cast<i32>(inc >> 1), f) << 1);
}

// An increment transposed by whole semitones, -24..+24.
inline u32 transpose(u32 inc, i32 semis) {
    i32 oct = 0;
    while (semis < 0) { semis += 12; --oct; }
    while (semis >= 12) { semis -= 12; ++oct; }
    u32 out = inc;
    if (semis) out = inc + static_cast<u32>(multiply(static_cast<i32>(inc >> 1),
                                            exp2_fraction((semis << 16) / 12)) << 1);
    if (oct > 0) { const u32 lim = 0x70000000u >> oct; out = (out > lim ? lim : out) << oct; }
    else if (oct < 0) out >>= -oct;
    return out;
}

// The band-limited table that keeps a wave under Nyquist at this increment.
inline const opxy::i16* table(u32 wave, u32 inc) {
    const u32 v = inc >> 23;                          // 256 harmonics * inc / 2^31
    u32 mip = v ? 32 - clz(v) : 0;
    if (mip >= SEB_WAVE_MIPS) mip = SEB_WAVE_MIPS - 1;
    return seb_waves + (wave * SEB_WAVE_MIPS + mip) * (SEB_WAVE_SIZE + 1);
}

// One linearly interpolated read, Q15.
inline i32 read(const opxy::i16* t, u32 phase) {
    const u32 i = phase >> 23;
    const i32 f = static_cast<i32>((phase >> 8) & 0x7fff);
    const i32 a = t[i], b = t[i + 1];
    return a + (((b - a) * f) >> 15);
}

inline u32 xorshift(u32& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }

// A gentle limiter for the ladder's input: straight to 0.1875, then a quarter slope to 0.25.
// Every pole then stays within +-0.25, so no difference inside the ladder can overflow.
inline i32 soft(i32 x) {
    const i32 knee = 0x18000000, top = 0x20000000;
    if (x > knee) { x = knee + ((x - knee) >> 2); return x > top ? top : x; }
    if (x < -knee) { x = -knee + ((x + knee) >> 2); return x < -top ? -top : x; }
    return x;
}

// Everything one ear needs for a block, worked out once.
struct Block {
    const opxy::i16 *a, *b, *side_a, *side_b, *osc2;
    u32 inc1, inc_up, inc_down, inc2;
    i32 morph;          // Q15
    i32 super_on;
    u32 shape2;
    i32 level2;         // Q15
    i32 ring;           // Q15
    i32 xmod;           // Q31, already squared
    i32 drive;          // Q12 gain - 1, up to 3
    i32 g;              // ladder coefficient, Q31
    i32 k;              // resonance feedback / 4, Q31
};

// The ear renders in passes over the block, each a plain loop with no
// per-sample branching: DDS2, DDS1 (with its cross-modulation), the morph, the
// Super copies, then the mix and the ladder.
__attribute__((noinline))
void pass_osc2(i32* d2, const opxy::i16* t, u32& phase, u32 inc) {
    u32 p = phase;
    for (unsigned i = 0; i != opxy::block_frames; ++i) { d2[i] = read(t, p); p += inc; }
    phase = p;
}
__attribute__((noinline))
void pass_noise(i32* d2, u32& noise) {
    u32 s = noise;
    for (unsigned i = 0; i != opxy::block_frames; ++i) d2[i] = static_cast<i32>(xorshift(s)) >> 17;
    noise = s;
}
// DDS1, its phase bent by DDS2's previous sample; pm[] keeps the bends for the copies.
__attribute__((noinline))
void pass_osc1(i32* d1, u32* pm, const i32* d2, i32 last2, const opxy::i16* t, u32& phase, u32 inc, i32 xmod) {
    u32 p = phase;
    i32 prev = last2;
    for (unsigned i = 0; i != opxy::block_frames; ++i) {
        const u32 bend = static_cast<u32>(multiply(prev << 16, xmod));
        pm[i] = bend;
        d1[i] = read(t, p + bend);
        prev = d2[i];
        p += inc;
    }
    phase = p;
}
__attribute__((noinline))
void pass_morph(i32* d1, const u32* pm, const opxy::i16* t, u32 phase, u32 inc, i32 morph) {
    u32 p = phase;
    for (unsigned i = 0; i != opxy::block_frames; ++i) {
        const i32 b = read(t, p + pm[i]);
        d1[i] += ((b - d1[i]) * morph) >> 15;
        p += inc;
    }
}
// The two Super copies: nearest-sample reads, the detuned pair hides it.
__attribute__((noinline))
void pass_super(i32* d1, const u32* pm, const opxy::i16* t, u32& up, u32& down, u32 inc_up, u32 inc_down) {
    u32 pu = up, pd = down;
    for (unsigned i = 0; i != opxy::block_frames; ++i) {
        const i32 side = t[(pu + pm[i]) >> 23] + t[(pd + pm[i]) >> 23];
        d1[i] = ((d1[i] + ((side * 23) >> 5)) * 13) >> 5;
        pu += inc_up; pd += inc_down;
    }
    up = pu; down = pd;
}
__attribute__((noinline))
void pass_ladder(Ear& e, const i32* d1, const i32* d2, const Block& B, opxy::Output out) {
    i32 s0 = e.stage[0], s1 = e.stage[1], s2 = e.stage[2], s3 = e.stage[3];
    const i32 g = B.g, k = B.k, level2 = B.level2, ring = B.ring, drive = B.drive;
    for (unsigned i = 0; i != opxy::block_frames; ++i) {
        const i32 a = d1[i], b = d2[i];
        i32 mix = ((a * 26214) >> 15) + ((b * level2) >> 15) + ((((a * b) >> 15) * ring) >> 15);
        mix += (mix * drive) >> 12;
        if (__builtin_expect(mix > 131071, 0)) mix = 131071;
        if (__builtin_expect(mix < -131071, 0)) mix = -131071;
        // the input minus the resonance, limited, then four poles
        const i32 x = soft(opxy::q31::subtract(mix << 13, shift_left(multiply(s3, k), 2)));
        s0 += multiply(g, x - s0);
        s1 += multiply(g, s0 - s1);
        s2 += multiply(g, s1 - s2);
        s3 += multiply(g, s2 - s3);
        out[2 * i] = s3 >> 1;
    }
    e.stage[0] = s0; e.stage[1] = s1; e.stage[2] = s2; e.stage[3] = s3;
}

void render_ear(Ear& e, const Block& B, u32& noise, opxy::Output out) {
    i32 d1[opxy::block_frames], d2[opxy::block_frames];
    u32 pm[opxy::block_frames];
    if (B.shape2 == 3) pass_noise(d2, noise);
    else pass_osc2(d2, B.osc2, e.phase2, B.inc2);
    const u32 start = e.phase1;
    pass_osc1(d1, pm, d2, e.last2, B.a, e.phase1, B.inc1, B.xmod);
    e.last2 = d2[opxy::block_frames - 1];
    if (B.morph) pass_morph(d1, pm, B.b, start, B.inc1, B.morph);
    if (B.super_on) pass_super(d1, pm, B.side_a, e.side_up, e.side_down, B.inc_up, B.inc_down);
    else { e.side_up += B.inc_up << 6; e.side_down += B.inc_down << 6; }
    pass_ladder(e, d1, d2, B, out);
}

// Blocks a stage of this control's time lasts: 1 ms .. 10 s, exponential.
inline u32 stage_blocks(i32 word) {
    const i32 x = multiply(word < 0 ? 0 : word, 870817);        // log2(10000) in Q16 times the control
    const i32 n = x >> 16;
    const i32 f = exp2_fraction(x & 0xffff);
    // 44.1 samples per ms, so 44.1 * 2^x samples; in 64-sample blocks
    u32 samples = (44u << n) + (static_cast<u32>(multiply(44 << 8, f)) << n >> 8);
    const u32 blocks = samples >> 6;
    return blocks ? blocks : 1;
}

} // namespace

inline void start(Voice& voice, Shared&, u32 owner) {
    voice.noise = 0x9E3779B9u ^ (owner * 2654435761u);
    if (!voice.noise) voice.noise = 1;
    for (u32 n = 0; n < 2; ++n) {
        Ear& e = voice.ear[n];
        e.phase1 = xorshift(voice.noise); e.side_up = xorshift(voice.noise);
        e.side_down = xorshift(voice.noise); e.phase2 = xorshift(voice.noise);
        e.last2 = 0;
        e.stage[0] = e.stage[1] = e.stage[2] = e.stage[3] = 0;
        e.drift = 0;
        e.drift_offset = static_cast<i32>(xorshift(voice.noise));   // +-1 in Q31: +-3 cents below
    }
    voice.env = 0; voice.env_stage = 0; voice.started = 1;
}
inline void initialize(Voice& voice, Shared& shared, u32 owner) { start(voice, shared, owner); }
inline void destroy(Voice&, Shared&, u32) {}

inline void render(Voice& voice, Shared&, u32, opxy::Output output,
                   opxy::Parameters p, opxy::Pitch pitch) {
    const u32 inc = pitch[opxy::block_frames / 2];
    const u32 wave = choice(p[0], SEB_WAVES);
    const i32 morph = p[1] >> 16;
    const i32 detune_q8 = multiply(p[4], 12 * 256);            // cents each way
    const i32 drift_amt = p[5];
    const i32 env_amt = p[6] - 0x40000000;                     // -0.5..0.5 of full scale
    const i32 super_amt = p[8];
    const u32 shape2 = choice(p[9], 4);
    const i32 tune2 = static_cast<i32>(choice(p[10], 49)) - 24;

    // filter envelope, once a block
    if (voice.env_stage == 0) {
        voice.env += static_cast<i32>(0x7fffffffu / stage_blocks(p[13]));
        if (voice.env < 0 || voice.env >= 0x7f000000) { voice.env = 0x7fffffff; voice.env_stage = 1; }
    } else {
        const u32 blocks = stage_blocks(p[14]);
        voice.env += multiply(SUSTAIN - voice.env, static_cast<i32>(0x7fffffffu / blocks));
    }

    // the cutoff in octaves above 20 Hz, Q16: control, envelope (7 octaves), half key tracking
    i32 oct = multiply(p[2], CUTOFF_OCTAVES)
            + multiply(multiply(voice.env, env_amt), 7 << 17)
            + ((log2_inc(inc) - LOG2_C4) >> 1);
    const i32 k = multiply(p[3], 0x7c000000);                   // up to 3.9 / 4
    const i32 drive = multiply(p[15], 3 << 12);

    // Binaural at 0 is the plugin's single engine: one ear, heard in both.
    const u32 ears = p[4] > 0x00800000 ? 2 : 1;
    for (u32 n = 0; n < ears; ++n) {
        Ear& e = voice.ear[n];
        const i32 sign = ears == 1 ? 0 : n ? 1 : -1;
        // drift: a slow walk toward a new random target, scaled by Drift
        const i32 target = static_cast<i32>(xorshift(voice.noise));
        e.drift += multiply((target >> 1) - (e.drift >> 1), 0x00a00000) << 1;
        const i32 wander = multiply((e.drift >> 1) + (e.drift_offset >> 3), 20 * 256);   // cents Q8
        const i32 scale = 0x26666666 + multiply(drift_amt, 0x59999999);                // 0.3 .. 1.0
        const i32 cents = multiply(wander, scale) + sign * detune_q8;
        Block B;
        B.inc1 = detune(inc, cents);
        B.a = table(wave, B.inc1);
        B.b = table((wave + 1) % SEB_WAVES, B.inc1);
        B.morph = morph;
        B.super_on = super_amt > 0x01000000;
        const i32 side = multiply(super_amt, SUPER_CENTS_Q8);
        B.inc_up = detune(B.inc1, side);
        B.inc_down = detune(B.inc1, -side);
        B.side_a = B.a; B.side_b = B.b;
        B.shape2 = shape2;
        B.inc2 = transpose(B.inc1, tune2);
        static const u32 shapes[3] = {2, 3, 1};                // saw, square, triangle from the bank
        B.osc2 = table(shape2 < 3 ? shapes[shape2] : 2, B.inc2);
        B.level2 = p[7] >> 16;
        B.ring = p[11] >> 16;
        B.xmod = multiply(p[12], p[12]) >> 2;
        B.drive = drive;
        // the ears' filters sit apart by a quarter octave at full Binaural
        i32 o = oct + sign * multiply(p[4], 1 << 14);
        if (o < 0) o = 0;
        const i32 top = (16 * 11) << 12;
        if (o >= top) o = top - 1;
        const u32 idx = static_cast<u32>(o) >> 12;
        const i32 frac = (o & 0xfff) << 19;
        const i32 g0 = seb_cutoff[idx], g1 = seb_cutoff[idx + 1];
        B.g = g0 + multiply(g1 - g0, frac);
        B.k = k;
        render_ear(e, B, voice.noise, output + n);
    }
    if (ears == 1)
        for (unsigned i = 0; i != opxy::block_frames; ++i) output[2 * i + 1] = output[2 * i];
}

} // namespace sebastian
