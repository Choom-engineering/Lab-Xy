// Sebastian's page: the engraved tree, glowing like phosphor.
//
// Opening the page engraves the tree from the ground up, one scanline at a time.
// At rest it is the engraving, lit as far up as Cutoff opens the filter and swayed
// by Drift. While a note plays, a band of light climbs through it and the tree
// splits in two, as Sebastian's voice does: even lines for the left ear, odd lines
// for the right, as far apart as Binaural detunes them. They come back together
// as the note ends.
#include "display.h"
#include <opxy/q31.hpp>

namespace sebastian {
namespace {
using namespace opxy::draw;
using opxy::i32;
using opxy::u32;

const i32 ENGRAVE = 1638;               // Q10 seconds to engrave the whole tree (1.6 s)
const i32 SPAN = SEB_TREE_GROUND - SEB_TREE_TOP;

// sin of a Q10 turn (1024 = a whole turn), Q10, from a parabola: plenty for motion.
inline i32 sine(i32 turn) {
    i32 x = turn & 1023;                // 0..1023
    const i32 s = x < 512 ? 1 : -1;
    x &= 511;                           // half turn
    const i32 y = (x * (512 - x)) >> 6; // 0..1024 peak at 256
    return s * y;
}

// A small hash: the same shimmer for the same piece and moment.
inline u32 hash(u32 a, u32 b) {
    u32 h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 13;
    return h;
}

// Captions in real units.
void caption_hz(char* out, i32 word) {
    // 20 Hz * 900^x: octaves Q16 = x * 9.8136
    const i32 oct = opxy::q31::multiply(word < 0 ? 0 : word, 643149);
    const i32 n = oct >> 16, f = oct & 0xffff;
    // 2^f ~ 1 + f (0.6565 + 0.3435 f), Q16
    const i32 frac = 65536 + ((f * (43024 + ((f * 22512) >> 16))) >> 16);
    const u32 hz = (20u * static_cast<u32>(frac)) >> (16 - (n > 16 ? 16 : n));
    char b[8]; u32 at = 0;
    if (hz >= 10000) { b[at++] = char('0' + hz / 10000); b[at++] = char('0' + hz / 1000 % 10); b[at++] = 'k'; }
    else if (hz >= 1000) { b[at++] = char('0' + hz / 1000); b[at++] = '.'; b[at++] = char('0' + hz / 100 % 10); b[at++] = 'k'; }
    else { if (hz >= 100) b[at++] = char('0' + hz / 100); if (hz >= 10) b[at++] = char('0' + hz / 10 % 10); b[at++] = char('0' + hz % 10); }
    b[at] = 0; copy(out, header_capacity, b);
}
void caption_time(char* out, i32 word) {
    // 1 ms * 10000^x: log2 Q16 = x * 13.2877
    const i32 l = opxy::q31::multiply(word < 0 ? 0 : word, 870817);
    const i32 n = l >> 16, f = l & 0xffff;
    const i32 frac = 65536 + ((f * (43024 + ((f * 22512) >> 16))) >> 16);
    const u32 ms = static_cast<u32>(frac) >> (16 - (n > 16 ? 16 : n));
    char b[8]; u32 at = 0;
    if (ms >= 1000) { const u32 t = ms / 100; if (t >= 100) b[at++] = char('0' + t / 100);
        b[at++] = char('0' + t / 10 % 10); b[at++] = '.'; b[at++] = char('0' + t % 10); b[at++] = 's'; }
    else { if (ms >= 100) b[at++] = char('0' + ms / 100); if (ms >= 10) b[at++] = char('0' + ms / 10 % 10);
        b[at++] = char('0' + ms % 10); b[at++] = 'm'; b[at++] = 's'; }
    b[at] = 0; copy(out, header_capacity, b);
}
u32 pick(i32 word, u32 count) {
    const u32 c = ((static_cast<u32>(word < 0 ? 0 : word) >> 16) * count) >> 15;
    return c < count ? c : count - 1;
}
const char* const WAVES[16] = {"sine", "tri", "saw", "sqr", "p25", "p12", "dual", "organ",
                               "vow a", "vow o", "bell", "hollw", "buzz", "metal", "grain", "glass"};
const char* const SHAPES[4] = {"saw", "sqr", "tri", "noise"};
} // namespace

inline void display_reset(DisplayState& state) {
    state.header.reset(); state.notes.reset();
    state.clock = 0; state.time = 0; state.glow = 0; state.light = 0;
}

inline void display(DisplayState& state, const Input& input, Frame& frame) {
    // --- the header: both pages, and the Shift row while Shift is held ---------
    const char* const titles[8] = {"wave", "morph", "cutoff", "reso", "binaural", "drift", "env amt", "osc 2"};
    const char* const shift_titles[8] = {"super", "shape 2", "tune 2", "ring", "x-mod", "f attack", "f decay", "drive"};
    char values[8][header_capacity];
    for (u32 i = 0; i < 8; ++i) header_amount(values[i], header_capacity, input.slots[i]);
    copy(values[0], header_capacity, WAVES[pick(input.slots[0], 16)]);
    caption_hz(values[2], input.slots[2]);
    {   // env amt: -100..100
        const i32 v = ((input.slots[6] >> 15) * 200 >> 16) - 100;
        char b[8]; u32 at = 0; u32 a = static_cast<u32>(v < 0 ? -v : v);
        if (v < 0) b[at++] = '-';
        if (a >= 100) b[at++] = '1';
        if (a >= 10) b[at++] = char('0' + a / 10 % 10);
        b[at++] = char('0' + a % 10); b[at] = 0; copy(values[6], header_capacity, b);
    }
    const ShiftRow& row = shift_row(input);
    char shift_values[8][header_capacity];
    for (u32 i = 0; i < 8; ++i) header_amount(shift_values[i], header_capacity, row.values[i]);
    copy(shift_values[1], header_capacity, SHAPES[pick(row.values[1], 4)]);
    {
        const i32 s = static_cast<i32>(pick(row.values[2], 49)) - 24;
        char b[8]; u32 at = 0; const u32 a = static_cast<u32>(s < 0 ? -s : s);
        b[at++] = s < 0 ? '-' : s > 0 ? '+' : ' ';
        if (a >= 10) b[at++] = char('0' + a / 10);
        b[at++] = char('0' + a % 10); b[at] = 0;
        copy(shift_values[2], header_capacity, s ? b : "0");
    }
    caption_time(shift_values[5], row.values[5]);
    caption_time(shift_values[6], row.values[6]);
    const opxy::u8 slots[2][4] = {{0, 1, 2, 3}, {4, 5, 6, 7}};
    page_header(state.header, input, frame, titles, values, 0, slots, row, shift_titles, shift_values);

    // --- time ------------------------------------------------------------------
    const i32 dt = clamp(input.elapsed, 0, 102);
    const bool still = input.reduced_motion != 0;
    state.notes.update(input);
    const bool held = input.held_notes > 0 && input.held_notes <= 128;
    if (state.clock < ENGRAVE + 1024) state.clock += dt;
    state.time = (state.time + dt) & 0xfffff;
    // glow: up in a tenth of a second, down in about 0.7 s
    if (held) state.glow = clamp(state.glow + dt * 10, 0, unit);
    else state.glow = clamp(state.glow - (dt * 3 >> 1), 0, unit);
    if (state.glow) state.light = (state.light + dt * 9 / 10) % 1229;   // one climb every 1.2 s
    else state.light = 0;

    // --- the tree ----------------------------------------------------------------
    const i32 engraved = still ? SPAN + 2 : state.clock * (SPAN + 2) / ENGRAVE;   // rows from the ground
    const i32 cutoff = input.slots[2] >> 21;              // 0..1023
    const i32 beat = 1024 + (sine(state.time) >> 3);                 // the ears beat a little
    const i32 split = still ? 0 : ((((input.slots[4] >> 21) * 22 * state.glow) >> 10) * beat) >> 10;   // Q10 px, up to 22
    const i32 wobble = ((input.slots[5] >> 21) * 3);     // drift: Q10 px of sway at the crown, up to 3
    // the phosphor: each line shivers sideways, a new step every 62 ms, a quarter
    // pixel at rest and up to one and a quarter while a note plays; now and then the
    // whole screen dips a step, as an old tube does
    const u32 tick = static_cast<u32>(state.time) >> 6;
    const i32 shiver = still ? 0 : 256 + state.glow;                 // Q10 px
    const i32 flicker = still ? 0 : (hash(tick, 7) & 15) == 0 ? -1 : 0;
    for (u32 k = 0; k < SEB_TREE_PIECES; ++k) {
        const u32 node = SEB_TREE_FIRST_NODE + k;
        const i32 y = seb_piece_y[k];
        const i32 h = (SEB_TREE_GROUND - y) * 1024 / SPAN;   // 0 at the ground, 1024 at the crown
        if (SEB_TREE_GROUND - y > engraved) { hide(frame, node); continue; }
        const u32 group = seb_piece_group[k];
        if (group != SEB_OAK && group != SEB_HALO) {
            // the owl and the mark stay put; the owl's eyes light with the notes
            i32 tone = group == SEB_WORDS ? 12 : group == SEB_OWL ? 10 : 8 + ((7 * state.glow) >> 10);
            if (!still && engraved - (SEB_TREE_GROUND - y) < 6) tone += 2;
            place(frame, node, seb_piece_x[k] * unit, y * unit, unit, static_cast<u32>(clamp(tone, 0, 15)), fill_and_stroke);
            continue;
        }
        // brightness: lit up to the cutoff, fading above it
        i32 shade = 14;
        const i32 lit = cutoff + (cutoff >> 3) + 60;
        if (h > lit) shade = 14 - ((h - lit) >> 5);
        if (shade < 5) shade = 5;
        // the band of light climbing while a note plays
        if (state.glow && !still) {
            const i32 d = h - state.light; const i32 ad = d < 0 ? -d : d;
            if (ad < 200) shade += ((200 - ad) * 3 * state.glow) / 200 >> 10;
        }
        // the freshly engraved row flares, then settles
        const i32 age = engraved - (SEB_TREE_GROUND - y);
        if (!still && age < 6) shade += 2;
        // the halo: a dim glow between the lines, brighter while a note plays
        if (group == SEB_HALO) shade = ((shade - 6) >> 2) + ((3 * state.glow) >> 10);
        shade = clamp(shade + flicker, 0, 15);
        // the two ears: even rows left, odd rows right
        const i32 row = (y - SEB_TREE_TOP) >> 1;
        i32 dx = (row & 1) ? split : -split;
        if (!still) {
            dx += (sine((state.time >> 1) + y * 9) * wobble >> 10) * h * h >> 20;
            dx += ((static_cast<i32>(hash(k, tick) & 1023) - 512) * shiver) >> 9;
        }
        place(frame, node, seb_piece_x[k] * unit + dx, y * unit, unit, static_cast<u32>(shade), fill_and_stroke);
    }
    if (engraved > 4) place(frame, SEB_GROUND_NODE, 240 * unit, (SEB_TREE_GROUND + 1) * unit, unit, 10, fill_and_stroke);
    else hide(frame, SEB_GROUND_NODE);
}
}
