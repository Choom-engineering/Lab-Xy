#pragma once
#include <opxy/page_header.hpp>
#include <opxy/synth_shift.hpp>
#include "tree.h"

namespace sebastian {
// Matches resources.display in definition.json: paths, points, nodes, texts, palette.
using Frame = opxy::draw::Frame<0, 0, SEB_NODES, 16, 16>;
struct DisplayState {
    opxy::draw::PageHeader header;
    opxy::draw::NoteTracker notes;
    opxy::i32 clock;     // Q10 seconds since the page opened: the engraving's progress
    opxy::i32 time;      // Q10 seconds, wrapping: wind and the light's passage
    opxy::i32 glow;      // Q10 0..1: follows held notes, fast up, slow down
    opxy::i32 light;     // Q10: where the band of light climbing the tree is
};
}
