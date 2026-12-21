#pragma once

#include <GfxRenderer.h>

#include <cstdint>
#include <vector>

#include "RecorderAbc.h"
#include "RecorderFingering.h"
#include "RecorderLayout.h"

namespace recorder {

struct RenderState {
  int pageIndex = 0;
  int selectedHitIndex = -1;  // Index into layout.hits for enlarged corner card (-1 = none)
  RenderOptions options{};
};

// Draws a 2-column recorder/dizi fingering diagram centered horizontally at `cx`,
// with its bottom edge at `bottomY`.
void drawFingeringDiagram(GfxRenderer& renderer, int cx, int bottomY, const Fingering& f, int holeSize, bool boxed,
                          bool diffAccent);

// Draws the full sheet music page (optional reference row, all staves on `state.pageIndex`,
// ties, beams, chord symbols, inline fingerings, and optional selected-note enlarged card).
void renderScorePage(GfxRenderer& renderer, const Tune& tune, const ScoreLayout& layout, const RenderState& state,
                     int contentX, int contentY, int contentW, int contentH);

}  // namespace recorder
