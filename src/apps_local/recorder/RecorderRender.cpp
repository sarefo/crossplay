#include "RecorderRender.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "../ui/ToyboxFonts.h"
#include "RecorderGlyphs.h"

namespace recorder {
namespace {

void blitGlyph(GfxRenderer& r, const glyphs::Glyph& g, const int refX, const int refY, const bool ink = true) {
  const int x0 = refX - g.originX;
  const int y0 = refY - g.originY;
  const int rowBytes = (g.width + 7) / 8;
  for (int row = 0; row < g.height; ++row) {
    for (int col = 0; col < g.width; ++col) {
      if ((g.bits[row * rowBytes + (col >> 3)] >> (7 - (col & 7))) & 1) {
        r.drawPixel(x0 + col, y0 + row, ink);
      }
    }
  }
}

// Draws a crisp circular hole of diameter `d` centered at (cx, cy).
// state: Open = hollow ring, Half = left half solid black / right half pure white
// (matching Recorder CSS linear-gradient(to right, #000 50%, transparent 50%)),
// Closed = solid filled disc. Thumb uses the exact same high-contrast ink (no dithering)
// so Open / Half / Closed stay unmistakably distinct on 1-bit e-ink.
void drawHole(GfxRenderer& r, const int cx, const int cy, const int d, const HoleState state) {
  if (d == 8) {
    static constexpr const char* kOpen8[8] = {
        "..####..", ".#....#.", "#......#", "#......#", "#......#", "#......#", ".#....#.", "..####..",
    };
    static constexpr const char* kHalf8[8] = {
        "..####..", ".###..#.", "####...#", "####...#", "####...#", "####...#", ".###..#.", "..####..",
    };
    static constexpr const char* kClosed8[8] = {
        "..####..", ".######.", "########", "########", "########", "########", ".######.", "..####..",
    };
    const char* const* bmp = (state == HoleState::Open) ? kOpen8 : (state == HoleState::Half ? kHalf8 : kClosed8);
    const int x0 = cx - 4;
    const int y0 = cy - 4;
    for (int row = 0; row < 8; ++row) {
      for (int col = 0; col < 8; ++col) {
        if (bmp[row][col] == '#') {
          r.drawPixel(x0 + col, y0 + row, true);
        } else if (col > 0 && col < 7 && row > 0 && row < 7) {
          // Clear interior pixels cleanly so open/half holes never pick up background artifacts.
          const int dx = col * 2 - 7;
          const int dy = row * 2 - 7;
          if (dx * dx + dy * dy < 49) {
            r.drawPixel(x0 + col, y0 + row, false);
          }
        }
      }
    }
    return;
  }

  const float rad = (static_cast<float>(d) - 0.5f) * 0.5f;
  const float r2 = rad * rad;
  const float innerR = std::max(0.0f, rad - 1.2f);
  const float innerR2 = innerR * innerR;
  const int half = d / 2 + 1;

  for (int dy = -half; dy <= half; ++dy) {
    for (int dx = -half; dx <= half; ++dx) {
      const float dist2 = static_cast<float>(dx * dx + dy * dy);
      if (dist2 > r2) continue;

      const int px = cx + dx;
      const int py = cy + dy;

      // Crisp 1px black border around the hole.
      if (dist2 >= innerR2) {
        r.drawPixel(px, py, true);
        continue;
      }

      if (state == HoleState::Open) {
        r.drawPixel(px, py, false);
      } else if (state == HoleState::Closed) {
        r.drawPixel(px, py, true);
      } else {
        // Vertical 50/50 split: left half solid black, right half pure white.
        r.drawPixel(px, py, dx <= 0);
      }
    }
  }
}

void drawNotehead(GfxRenderer& r, const int cx, const int cy, const NoteType type) {
  if (type == NoteType::Whole) {
    // 11x7 hollow oval with thick left/right sides.
    static constexpr const char* kWhole[7] = {
        "...#####...", "..###.###..", ".###...###.", ".###...###.", ".###...###.", "..###.###..", "...#####...",
    };
    for (int row = 0; row < 7; ++row) {
      for (int col = 0; col < 11; ++col) {
        if (kWhole[row][col] == '#') r.drawPixel(cx - 5 + col, cy - 3 + row, true);
      }
    }
    return;
  }

  if (type == NoteType::Half) {
    // 9x7 tilted hollow notehead with thick top-right/bottom-left rim.
    static constexpr const char* kHalf[7] = {
        "...####..", ".######..", "###..###.", "##....##.", ".###..###", "..######.", "..####...",
    };
    for (int row = 0; row < 7; ++row) {
      for (int col = 0; col < 9; ++col) {
        if (kHalf[row][col] == '#') r.drawPixel(cx - 4 + col, cy - 3 + row, true);
      }
    }
    return;
  }

  // Filled tilted 9x7 notehead for quarter, eighth, 16th, 32nd.
  static constexpr const char* kFilled[7] = {
      "...####..", ".#######.", "#########", "#########", "#########", ".#######.", "..####...",
  };
  for (int row = 0; row < 7; ++row) {
    for (int col = 0; col < 9; ++col) {
      if (kFilled[row][col] == '#') r.drawPixel(cx - 4 + col, cy - 3 + row, true);
    }
  }
}

void drawAccidental(GfxRenderer& r, const Accidental acc, const int x, const int y) {
  switch (acc) {
    case Accidental::Sharp:
      blitGlyph(r, glyphs::kSharp, x, y);
      break;
    case Accidental::Flat:
      blitGlyph(r, glyphs::kFlat, x, y);
      break;
    case Accidental::Natural:
      blitGlyph(r, glyphs::kNatural, x, y);
      break;
    case Accidental::DoubleSharp:
      blitGlyph(r, glyphs::kSharp, x - 3, y);
      blitGlyph(r, glyphs::kSharp, x + 3, y);
      break;
    case Accidental::DoubleFlat:
      blitGlyph(r, glyphs::kFlat, x - 3, y);
      blitGlyph(r, glyphs::kFlat, x + 3, y);
      break;
    case Accidental::None:
      break;
  }
}

void drawKeySignature(GfxRenderer& r, const KeySig& ks, const int startX, const int16_t staffTopY) {
  // Standard treble-clef accidental placements (staff steps where E4=0, F5=8).
  static constexpr int kSharpSteps[7] = {8, 5, 9, 6, 3, 7, 4};  // F5 C5 G5 D5 A4 E5 B4
  static constexpr int kFlatSteps[7] = {4, 7, 3, 6, 2, 5, 1};   // B4 E5 A4 D5 G4 C5 F4

  int x = startX;
  if (ks.fifths > 0) {
    const int n = std::min<int>(ks.fifths, 7);
    for (int i = 0; i < n; ++i) {
      blitGlyph(r, glyphs::kSharp, x, stepToY(staffTopY, kSharpSteps[i]));
      x += 8;
    }
  } else if (ks.fifths < 0) {
    const int n = std::min<int>(-ks.fifths, 7);
    for (int i = 0; i < n; ++i) {
      blitGlyph(r, glyphs::kFlat, x, stepToY(staffTopY, kFlatSteps[i]));
      x += 8;
    }
  }
}

void drawTextBaseline(GfxRenderer& r, const int fontId, const int x, const int baselineY, const char* text,
                      const bool black = true) {
  const toybox::FontMetrics fm = toybox::metricsFor(fontId);
  r.drawText(fontId, x, baselineY - fm.ascender, text, black);
}

void drawTimeSignature(GfxRenderer& r, const Meter& m, const int cx, const int16_t staffTopY) {
  if (m.freeMeter) return;
  const int font = toybox::kTileFontId;
  if (m.commonTime || m.cutTime) {
    const int tw = r.getTextWidth(font, "C");
    toybox::drawCapsCentered(r, font, cx - tw / 2, staffTopY, kStaffHeight, "C", true);
    if (m.cutTime) {
      r.drawLine(cx, staffTopY + 3, cx, staffTopY + kStaffHeight - 3, true);
    }
    return;
  }
  char numBuf[8];
  char denBuf[8];
  std::snprintf(numBuf, sizeof(numBuf), "%u", static_cast<unsigned>(m.num));
  std::snprintf(denBuf, sizeof(denBuf), "%u", static_cast<unsigned>(m.den));
  const int nw = r.getTextWidth(font, numBuf);
  const int dw = r.getTextWidth(font, denBuf);
  toybox::drawCapsCentered(r, font, cx - nw / 2, staffTopY, kStaffHeight / 2, numBuf, true);
  toybox::drawCapsCentered(r, font, cx - dw / 2, staffTopY + kStaffHeight / 2, kStaffHeight / 2, denBuf, true);
}

void drawLedgerLines(GfxRenderer& r, const int cx, const int16_t staffTopY, const int diatonicStep) {
  if (diatonicStep >= 10) {
    for (int s = 10; s <= diatonicStep; s += 2) {
      const int y = stepToY(staffTopY, s);
      r.drawLine(cx - 7, y, cx + 7, y, true);
    }
  } else if (diatonicStep <= -2) {
    for (int s = -2; s >= diatonicStep; s -= 2) {
      const int y = stepToY(staffTopY, s);
      r.drawLine(cx - 7, y, cx + 7, y, true);
    }
  }
}

void drawBarline(GfxRenderer& r, const BarKind kind, const int x, const int16_t staffTopY, const uint8_t volta) {
  const int y0 = staffTopY;
  const int y1 = staffTopY + kStaffHeight;
  const int dot1Y = staffTopY + kStaffSpace + kStaffSpace / 2;
  const int dot2Y = staffTopY + 2 * kStaffSpace + kStaffSpace / 2;

  switch (kind) {
    case BarKind::Single:
      r.drawLine(x, y0, x, y1, true);
      break;
    case BarKind::Double:
      r.drawLine(x - 2, y0, x - 2, y1, true);
      r.drawLine(x + 1, y0, x + 1, y1, true);
      break;
    case BarKind::End:
      r.drawLine(x - 4, y0, x - 4, y1, true);
      r.fillRect(x - 1, y0, 3, kStaffHeight + 1, true);
      break;
    case BarKind::Start:
      r.fillRect(x - 2, y0, 3, kStaffHeight + 1, true);
      r.drawLine(x + 3, y0, x + 3, y1, true);
      break;
    case BarKind::RepeatStart:
      r.fillRect(x - 4, y0, 3, kStaffHeight + 1, true);
      r.drawLine(x + 1, y0, x + 1, y1, true);
      r.fillRect(x + 4, dot1Y - 1, 3, 3, true);
      r.fillRect(x + 4, dot2Y - 1, 3, 3, true);
      break;
    case BarKind::RepeatEnd:
      r.fillRect(x - 6, dot1Y - 1, 3, 3, true);
      r.fillRect(x - 6, dot2Y - 1, 3, 3, true);
      r.drawLine(x - 2, y0, x - 2, y1, true);
      r.fillRect(x + 1, y0, 3, kStaffHeight + 1, true);
      break;
    case BarKind::RepeatBoth:
      r.fillRect(x - 6, dot1Y - 1, 3, 3, true);
      r.fillRect(x - 6, dot2Y - 1, 3, 3, true);
      r.fillRect(x - 2, y0, 3, kStaffHeight + 1, true);
      r.fillRect(x + 3, dot1Y - 1, 3, 3, true);
      r.fillRect(x + 3, dot2Y - 1, 3, 3, true);
      break;
  }

  if (volta > 0) {
    const int vy = staffTopY - 17;
    r.drawLine(x, vy, x, vy + 10, true);
    r.drawLine(x, vy, x + 36, vy, true);
    char vbuf[4];
    std::snprintf(vbuf, sizeof(vbuf), "%u.", static_cast<unsigned>(volta));
    drawTextBaseline(r, toybox::kTileFontId, x + 4, vy + 14, vbuf, true);
  }
}

void drawRest(GfxRenderer& r, const Item& it, const int x, const int16_t staffTopY) {
  if (it.invisibleRest) return;
  if (it.multiBarRest > 0) {
    const int y = staffTopY + kStaffSpace;
    r.fillRect(x - 10, y + 4, 20, 6, true);
    r.drawLine(x - 10, y, x - 10, y + 14, true);
    r.drawLine(x + 10, y, x + 10, y + 14, true);
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%u", static_cast<unsigned>(it.multiBarRest));
    const int tw = r.getTextWidth(toybox::kTileFontId, buf);
    drawTextBaseline(r, toybox::kTileFontId, x - tw / 2, staffTopY - 4, buf, true);
    return;
  }

  switch (it.noteType) {
    case NoteType::Whole:
      // Hangs from 2nd line from top (D5).
      r.fillRect(x - 5, staffTopY + kStaffSpace, 10, 4, true);
      break;
    case NoteType::Half:
      // Sits on middle line (B4).
      r.fillRect(x - 5, staffTopY + 2 * kStaffSpace - 4, 10, 4, true);
      break;
    case NoteType::Quarter:
      blitGlyph(r, glyphs::kQuarterRest, x, staffTopY + 2 * kStaffSpace);
      break;
    case NoteType::Eighth:
      blitGlyph(r, glyphs::kEighthRest, x, staffTopY + 2 * kStaffSpace);
      break;
    case NoteType::Sixteenth:
    case NoteType::ThirtySecond:
      blitGlyph(r, glyphs::kSixteenthRest, x, staffTopY + 2 * kStaffSpace);
      break;
  }

  for (uint8_t d = 0; d < it.dots; ++d) {
    r.fillRect(x + 6 + d * 4, staffTopY + kStaffSpace + 2, 2, 2, true);
  }
}

// Draws a crisp curved tie or slur arc between (x1, y1) and (x2, y2).
// `curveDir` = -1 arches up, +1 arches down.
void drawArcCurve(GfxRenderer& r, const int x1, const int y1, const int x2, const int y2, const int curveDir,
                  const int heightPx) {
  if (x2 <= x1 + 2) return;
  const int span = x2 - x1;
  const int steps = std::min(64, std::max(8, span / 2));
  int prevX = x1;
  int prevY = y1;
  for (int i = 1; i <= steps; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(steps);
    const float arch = 4.0f * t * (1.0f - t);  // 0 at ends, 1 at midpoint
    const int px = x1 + static_cast<int>(std::lround(t * span));
    const int py = static_cast<int>(std::lround(y1 + (y2 - y1) * t + curveDir * heightPx * arch));
    r.drawLine(prevX, prevY, px, py, true);
    if (arch > 0.45f) {
      r.drawLine(prevX, prevY + curveDir, px, py + curveDir, true);
    }
    prevX = px;
    prevY = py;
  }
}

void drawThickBeam(GfxRenderer& r, const int x1, const int y1, const int x2, const int y2, const int thickness) {
  for (int t = 0; t < thickness; ++t) {
    r.drawLine(x1, y1 + t, x2, y2 + t, true);
  }
}

bool isBeamable(const Item& it) {
  return it.kind == ItemKind::Note &&
         (it.noteType == NoteType::Eighth || it.noteType == NoteType::Sixteenth || it.noteType == NoteType::ThirtySecond);
}

int beamLevels(const NoteType t) {
  if (t == NoteType::ThirtySecond) return 3;
  if (t == NoteType::Sixteenth) return 2;
  if (t == NoteType::Eighth) return 1;
  return 0;
}

void drawReferenceRow(GfxRenderer& r, const Tune& tune, const ScoreLayout& layout, const RenderOptions& opts,
                      const int contentX, const int contentW) {
  const std::vector<int> pitches = uniquePitchesSorted(tune);
  if (pitches.empty()) return;

  const int topY = layout.refRowTopY;
  const int h = layout.refRowHeight;
  r.fillRect(contentX + 4, topY, contentW - 8, h, false);
  r.drawLine(contentX + 6, topY + h - 1, contentX + contentW - 6, topY + h - 1, true);

  const int cellW = 42;
  const int maxCells = std::max(1, (contentW - 16) / cellW);
  const int count = std::min(static_cast<int>(pitches.size()), maxCells);
  const int totalW = count * cellW;
  const int startX = contentX + (contentW - totalW) / 2;
  const bool preferFlats = tune.key.fifths < 0;

  for (int i = 0; i < count; ++i) {
    const int midi = pitches[i];
    const int cx = startX + i * cellW + cellW / 2;
    char label[8];
    formatPitchName(midi, label, sizeof(label), preferFlats);
    const int tw = r.getTextWidth(toybox::kTileFontId, label);
    // Label cap ink sits cleanly in [topY+2, topY+15]; 8px-hole diagram (35px) sits below in [topY+20, topY+55].
    drawTextBaseline(r, toybox::kTileFontId, cx - tw / 2, topY + 15, label, true);

    Fingering f{};
    if (lookupFingering(opts.system, midi, f)) {
      const bool isDiff = opts.diffHints && opts.system != FingeringSystem::DiziD && differsBaroqueGerman(midi);
      drawFingeringDiagram(r, cx, topY + h - 5, f, 8, false, isDiff);
    }
  }
}

void drawSelectedNoteCard(GfxRenderer& r, const Tune& tune, const ScoreLayout& layout, const RenderState& state,
                          const int contentX, const int contentY, const int contentW, const int contentH) {
  if (state.selectedHitIndex < 0 || state.selectedHitIndex >= static_cast<int>(layout.hits.size())) return;
  const NoteHit& hit = layout.hits[state.selectedHitIndex];
  if (hit.pageIndex != state.pageIndex) return;

  Fingering f{};
  const bool hasFingering = lookupFingering(state.options.system, hit.midiPitch, f);
  const int cardW = 126;
  const int cardH = 128;
  // Place in bottom-right corner unless the tapped note itself is in the bottom-right quadrant.
  const bool placeLeft = (hit.cx > contentX + contentW - cardW - 24 && hit.cy > contentY + contentH - cardH - 24);
  const int cardX = placeLeft ? (contentX + 10) : (contentX + contentW - cardW - 10);
  const int cardY = contentY + contentH - cardH - 8;

  // Crisp framed white card with subtle shadow.
  r.fillRect(cardX + 3, cardY + 3, cardW, cardH, true);
  r.fillRect(cardX, cardY, cardW, cardH, false);
  r.drawRect(cardX, cardY, cardW, cardH, 2, true);

  char pitchBuf[12];
  formatPitchName(hit.midiPitch, pitchBuf, sizeof(pitchBuf), tune.key.fifths < 0);
  const bool isMarked = hit.itemIndex >= 0 && hit.itemIndex < static_cast<int>(layout.isMarkedNote.size()) &&
                        layout.isMarkedNote[hit.itemIndex] != 0;
  const bool isDiff = state.options.system != FingeringSystem::DiziD && differsBaroqueGerman(hit.midiPitch);

  char headerBuf[24];
  std::snprintf(headerBuf, sizeof(headerBuf), "%s %s", pitchBuf, systemShortName(state.options.system));
  const int hw = r.getTextWidth(toybox::kTileFontId, headerBuf);
  toybox::drawCapsCentered(r, toybox::kTileFontId, cardX + (cardW - hw) / 2, cardY + 4, 20, headerBuf, true);

  if (hasFingering) {
    drawFingeringDiagram(r, cardX + cardW / 2, cardY + 94, f, 11, false, false);
  } else {
    const char* msg = "OUT OF RANGE";
    const int mw = r.getTextWidth(toybox::kTileFontId, msg);
    toybox::drawCapsCentered(r, toybox::kTileFontId, cardX + (cardW - mw) / 2, cardY + 46, 24, msg, true);
  }

  const char* foot = isMarked ? "MARKED" : (isDiff ? "BAR!=GER" : "TAP TO MARK");
  const int fw = r.getTextWidth(toybox::kTileFontId, foot);
  toybox::drawCapsCentered(r, toybox::kTileFontId, cardX + (cardW - fw) / 2, cardY + cardH - 22, 18, foot, true);
}

}  // namespace

void drawFingeringDiagram(GfxRenderer& r, const int cx, const int bottomY, const Fingering& f, const int holeSize,
                          const bool boxed, const bool diffAccent) {
  const int vGap = (holeSize >= 10) ? 3 : 1;
  const int colGap = (holeSize >= 10) ? 8 : 4;
  const int rows = f.holesPerHand;
  const int totalH = rows * holeSize + (rows - 1) * vGap;
  const int totalW = 2 * holeSize + colGap;

  const int topY = bottomY - totalH;
  const int leftCx = cx - colGap / 2 - holeSize / 2;
  const int rightCx = cx + colGap / 2 + holeSize / 2;

  if (boxed) {
    r.fillRect(cx - totalW / 2 - 3, topY - 3, totalW + 6, totalH + 6, false);
    r.drawRect(cx - totalW / 2 - 3, topY - 3, totalW + 6, totalH + 6, 1, true);
  } else if (diffAccent) {
    // Subtle corner brackets indicate Baroque != German difference without visual clutter.
    const int bx = cx - totalW / 2 - 2;
    const int by = topY - 2;
    const int bw = totalW + 4;
    const int bh = totalH + 4;
    r.drawLine(bx, by, bx + 3, by, true);
    r.drawLine(bx, by, bx, by + 3, true);
    r.drawLine(bx + bw - 4, by, bx + bw - 1, by, true);
    r.drawLine(bx + bw - 1, by, bx + bw - 1, by + 3, true);
    r.drawLine(bx, by + bh - 1, bx + 3, by + bh - 1, true);
    r.drawLine(bx, by + bh - 4, bx, by + bh - 1, true);
    r.drawLine(bx + bw - 4, by + bh - 1, bx + bw - 1, by + bh - 1, true);
    r.drawLine(bx + bw - 1, by + bh - 4, bx + bw - 1, by + bh - 1, true);
  }

  for (int i = 0; i < rows; ++i) {
    const int cy = topY + i * (holeSize + vGap) + holeSize / 2;
    drawHole(r, leftCx, cy, holeSize, f.left[i]);
    drawHole(r, rightCx, cy, holeSize, f.right[i]);
  }
}

void renderScorePage(GfxRenderer& r, const Tune& tune, const ScoreLayout& layout, const RenderState& state,
                     const int contentX, const int contentY, const int contentW, const int contentH) {
  if (state.options.showRefRow) {
    drawReferenceRow(r, tune, layout, state.options, contentX, contentW);
  }

  const int selectedItemIdx =
      (state.selectedHitIndex >= 0 && state.selectedHitIndex < static_cast<int>(layout.hits.size()) &&
       layout.hits[state.selectedHitIndex].pageIndex == state.pageIndex)
          ? layout.hits[state.selectedHitIndex].itemIndex
          : -1;

  for (const StaffLine& sl : layout.staves) {
    if (sl.pageIndex != state.pageIndex) continue;

    // 1. Draw the 5 staff lines and left closing edge.
    for (int l = 0; l < 5; ++l) {
      const int y = sl.staffTopY + l * kStaffSpace;
      r.drawLine(sl.leftX, y, sl.rightX, y, true);
    }
    r.drawLine(sl.leftX, sl.staffTopY, sl.leftX, sl.staffTopY + kStaffHeight, true);

    // 2. Leading treble clef, key signature, and (on first staff) time signature.
    blitGlyph(r, glyphs::kTrebleClef, sl.leftX + 14, sl.staffTopY + 3 * kStaffSpace);
    const int keyX = sl.leftX + 30;
    drawKeySignature(r, sl.leadingKey, keyX, sl.staffTopY);
    if (sl.showMeter) {
      const int keyW = std::abs(static_cast<int>(sl.leadingKey.fifths)) * 8;
      drawTimeSignature(r, sl.leadingMeter, keyX + keyW + 10, sl.staffTopY);
    }

    const int count = sl.endItem - sl.startItem;
    // Track stem directions per item on this staff for ties & beams.
    std::vector<int8_t> stemDir(count, 0);  // +1 = up, -1 = down

    // 3. Identify beam groups and draw stems + beams (or flags for standalone short notes).
    int i = 0;
    while (i < count) {
      const int idx = sl.startItem + i;
      const Item& it = tune.items[idx];
      if (it.kind != ItemKind::Note) {
        ++i;
        continue;
      }

      if (isBeamable(it) && !it.beamBreakAfter) {
        // Gather contiguous beamable run on this staff.
        int gEnd = i;
        while (gEnd + 1 < count) {
          const Item& cur = tune.items[sl.startItem + gEnd];
          const Item& nxt = tune.items[sl.startItem + gEnd + 1];
          if (cur.beamBreakAfter || !isBeamable(nxt)) break;
          ++gEnd;
        }

        if (gEnd > i) {
          // Compute average step to decide unified stem direction.
          int sumStep = 0;
          for (int k = i; k <= gEnd; ++k) sumStep += tune.items[sl.startItem + k].diatonicStep;
          const bool stemsUp = (sumStep < 4 * (gEnd - i + 1));
          const int dir = stemsUp ? 1 : -1;

          const int xFirst = sl.itemX[i] + (stemsUp ? 4 : -4);
          const int xLast = sl.itemX[gEnd] + (stemsUp ? 4 : -4);
          const int yFirstHead = stepToY(sl.staffTopY, tune.items[sl.startItem + i].diatonicStep);
          const int yLastHead = stepToY(sl.staffTopY, tune.items[sl.startItem + gEnd].diatonicStep);

          const int stemLen = 23;
          int yBeamA = yFirstHead - dir * stemLen;
          int yBeamB = yLastHead - dir * stemLen;
          // Clamp beam slope gently so it stays crisp on e-ink.
          const int maxDelta = std::max(4, (xLast - xFirst) * 28 / 100);
          if (yBeamB - yBeamA > maxDelta) yBeamB = yBeamA + maxDelta;
          if (yBeamA - yBeamB > maxDelta) yBeamB = yBeamA - maxDelta;

          // Ensure every note in the group has at least 17px stem length.
          int shift = 0;
          for (int k = i; k <= gEnd; ++k) {
            const int xk = sl.itemX[k] + (stemsUp ? 4 : -4);
            const float t = (xLast > xFirst) ? static_cast<float>(xk - xFirst) / static_cast<float>(xLast - xFirst) : 0.0f;
            const int yb = static_cast<int>(std::lround(yBeamA + (yBeamB - yBeamA) * t));
            const int yh = stepToY(sl.staffTopY, tune.items[sl.startItem + k].diatonicStep);
            if (stemsUp) {
              const int need = (yh - 17) - yb;
              if (need < shift) shift = need;
            } else {
              const int need = (yh + 17) - yb;
              if (need > shift) shift = need;
            }
          }
          yBeamA += shift;
          yBeamB += shift;

          // Draw stems up/down to beam line.
          for (int k = i; k <= gEnd; ++k) {
            stemDir[k] = static_cast<int8_t>(dir);
            const int xk = sl.itemX[k] + (stemsUp ? 4 : -4);
            const float t = (xLast > xFirst) ? static_cast<float>(xk - xFirst) / static_cast<float>(xLast - xFirst) : 0.0f;
            const int yb = static_cast<int>(std::lround(yBeamA + (yBeamB - yBeamA) * t));
            const int yh = stepToY(sl.staffTopY, tune.items[sl.startItem + k].diatonicStep);
            r.drawLine(xk, yh, xk, yb, true);
            r.drawLine(xk + (stemsUp ? -1 : 1), yh, xk + (stemsUp ? -1 : 1), yb, true);
          }

          // Primary beam (3px thick).
          drawThickBeam(r, xFirst, yBeamA - (stemsUp ? 0 : 2), xLast, yBeamB - (stemsUp ? 0 : 2), 3);

          // Secondary beams for 16th/32nd notes.
          for (int lvl = 2; lvl <= 3; ++lvl) {
            const int offset = (lvl - 1) * 5 * dir;  // inward toward noteheads
            int k = i;
            while (k <= gEnd) {
              if (beamLevels(tune.items[sl.startItem + k].noteType) < lvl) {
                ++k;
                continue;
              }
              int runEnd = k;
              while (runEnd + 1 <= gEnd && beamLevels(tune.items[sl.startItem + runEnd + 1].noteType) >= lvl) {
                ++runEnd;
              }
              int sx1 = sl.itemX[k] + (stemsUp ? 4 : -4);
              int sx2 = sl.itemX[runEnd] + (stemsUp ? 4 : -4);
              if (runEnd == k) {
                // Single 16th inside a mixed beam: draw a 7px stub inward.
                if (k == gEnd) {
                  sx1 = sx2 - 7;
                } else {
                  sx2 = sx1 + 7;
                }
              }
              const float t1 = (xLast > xFirst) ? static_cast<float>(sx1 - xFirst) / static_cast<float>(xLast - xFirst) : 0.0f;
              const float t2 = (xLast > xFirst) ? static_cast<float>(sx2 - xFirst) / static_cast<float>(xLast - xFirst) : 0.0f;
              const int sy1 = static_cast<int>(std::lround(yBeamA + (yBeamB - yBeamA) * t1)) + offset;
              const int sy2 = static_cast<int>(std::lround(yBeamA + (yBeamB - yBeamA) * t2)) + offset;
              drawThickBeam(r, sx1, sy1, sx2, sy2, 2);
              k = runEnd + 1;
            }
          }

          i = gEnd + 1;
          continue;
        }
      }

      // Single (unbeamed) note stem & flag.
      if (it.noteType != NoteType::Whole) {
        const bool stemsUp = (it.diatonicStep < 4);
        stemDir[i] = stemsUp ? 1 : -1;
        const int sx = sl.itemX[i] + (stemsUp ? 4 : -4);
        const int yh = stepToY(sl.staffTopY, it.diatonicStep);
        const int yEnd = stemsUp ? (yh - 23) : (yh + 23);
        r.drawLine(sx, yh, sx, yEnd, true);
        r.drawLine(sx + (stemsUp ? -1 : 1), yh, sx + (stemsUp ? -1 : 1), yEnd, true);

        const int fl = beamLevels(it.noteType);
        for (int f = 0; f < fl; ++f) {
          if (stemsUp) {
            blitGlyph(r, glyphs::kFlagUp, sx, yEnd + f * 5);
          } else {
            blitGlyph(r, glyphs::kFlagDown, sx, yEnd - f * 5);
          }
        }
      }
      ++i;
    }

    // 4. Draw noteheads, chord extras, ledger lines, accidentals, dots, articulations,
    //    rests, barlines, inline changes, chord symbols, and fingering diagrams.
    int lastChordEndX = -1000;
    for (int k = 0; k < count; ++k) {
      const int idx = sl.startItem + k;
      const Item& it = tune.items[idx];
      const int x = sl.itemX[k];

      // Chord symbol above staff (compact 1-bit font with exact baseline so it never collides).
      if (state.options.showChords && it.chord[0] != '\0') {
        const int cw = r.getTextWidth(toybox::kTileFontId, it.chord);
        int cx = x - 4;
        if (cx < lastChordEndX + 5) cx = lastChordEndX + 5;
        if (cx + cw <= sl.rightX + 4) {
          drawTextBaseline(r, toybox::kTileFontId, cx, sl.chordBaselineY, it.chord, true);
          lastChordEndX = cx + cw;
        }
      }

      if (it.kind == ItemKind::Bar) {
        drawBarline(r, it.barKind, x, sl.staffTopY, it.volta);
        continue;
      }

      if (it.kind == ItemKind::KeyChange) {
        drawKeySignature(r, it.keyChange, x - 4, sl.staffTopY);
        continue;
      }

      if (it.kind == ItemKind::MeterChange) {
        drawTimeSignature(r, it.meterChange, x, sl.staffTopY);
        continue;
      }

      if (it.kind == ItemKind::Rest) {
        drawRest(r, it, x, sl.staffTopY);
        continue;
      }

      // Notehead(s) & ledger lines.
      const int cy = stepToY(sl.staffTopY, it.diatonicStep);
      drawLedgerLines(r, x, sl.staffTopY, it.diatonicStep);
      drawNotehead(r, x, cy, it.noteType);
      for (uint8_t e = 0; e < it.chordExtraCount; ++e) {
        const int ey = stepToY(sl.staffTopY, it.chordExtraSteps[e]);
        drawLedgerLines(r, x, sl.staffTopY, it.chordExtraSteps[e]);
        drawNotehead(r, x, ey, it.noteType);
      }

      if (it.displayedAcc != Accidental::None) {
        drawAccidental(r, it.displayedAcc, x - 10, cy);
      }

      // Augmentation dots.
      if (it.dots > 0) {
        const int dotY = ((it.diatonicStep & 1) == 0) ? (cy - 2) : cy;
        for (uint8_t d = 0; d < it.dots; ++d) {
          r.fillRect(x + 7 + d * 4, dotY - 1, 3, 3, true);
        }
      }

      // Staccato dot & fermata.
      if (it.staccato) {
        const int sy = (stemDir[k] >= 0) ? (cy + 7) : (cy - 7);
        r.fillRect(x - 1, sy - 1, 3, 3, true);
      }
      if (it.fermata) {
        const int fy = std::min<int>(sl.staffTopY - 4, cy - 10);
        blitGlyph(r, glyphs::kFermata, x, fy);
      }

      // Tuplet numeral over group.
      if (it.tupletNum > 0) {
        int endK = k;
        int seen = 1;
        while (endK + 1 < count && seen < it.tupletGroupLen) {
          ++endK;
          if (tune.items[sl.startItem + endK].kind == ItemKind::Note) ++seen;
        }
        const int midX = (x + sl.itemX[endK]) / 2;
        char tbuf[4];
        std::snprintf(tbuf, sizeof(tbuf), "%u", static_cast<unsigned>(it.tupletNum));
        const int tw = r.getTextWidth(toybox::kTileFontId, tbuf);
        drawTextBaseline(r, toybox::kTileFontId, midX - tw / 2, sl.staffTopY - 4, tbuf, true);
      }

      // Ties.
      if (it.tiedToNext) {
        int nextK = -1;
        for (int j = k + 1; j < count; ++j) {
          if (tune.items[sl.startItem + j].kind == ItemKind::Note) {
            nextK = j;
            break;
          }
        }
        const int dir = (stemDir[k] >= 0) ? 1 : -1;  // Tie curves opposite the stem.
        if (nextK >= 0) {
          const int y2 = stepToY(sl.staffTopY, tune.items[sl.startItem + nextK].diatonicStep);
          drawArcCurve(r, x + 4, cy + dir * 4, sl.itemX[nextK] - 4, y2 + dir * 4, dir, 6);
        } else {
          // Tie crosses onto next staff line.
          drawArcCurve(r, x + 4, cy + dir * 4, std::min<int>(sl.rightX, x + 22), cy + dir * 4, dir, 5);
        }
      }

      // Slurs (when starting on this note and ending on a subsequent note on the same staff).
      if (it.slurStart) {
        int endK = -1;
        for (int j = k + 1; j < count; ++j) {
          const Item& cand = tune.items[sl.startItem + j];
          if (cand.kind == ItemKind::Note && cand.slurEnd) {
            endK = j;
            break;
          }
        }
        if (endK > k) {
          const int dir = (stemDir[k] >= 0) ? 1 : -1;
          const int y2 = stepToY(sl.staffTopY, tune.items[sl.startItem + endK].diatonicStep);
          const int arch = std::min(12, 6 + (endK - k));
          drawArcCurve(r, x, cy + dir * 6, sl.itemX[endK], y2 + dir * 6, dir, arch);
        }
      }

      // Selection highlight ring around currently tapped note.
      if (idx == selectedItemIdx) {
        r.drawRect(x - 7, cy - 6, 15, 13, 1, true);
      }

      // Marked note marker underneath staff when diagram isn't showing (or as crisp reminder).
      const bool marked = layout.isMarkedNote[idx] != 0;
      if (marked && !layout.showDiagram[idx]) {
        const int my = std::max<int>(sl.staffTopY + kStaffHeight + 6, cy + 9);
        r.fillRect(x - 3, my, 7, 3, true);
      }

      // Inline fingering diagram above staff!
      if (layout.showDiagram[idx]) {
        Fingering f{};
        if (lookupFingering(state.options.system, it.midiPitch, f)) {
          drawFingeringDiagram(r, x, sl.diagramBottomY, f, 8, marked, layout.isDiffNote[idx] != 0);
        }
      }
    }
  }

  // Enlarged selected-note popup card (when user taps a note).
  drawSelectedNoteCard(r, tune, layout, state, contentX, contentY, contentW, contentH);
}

}  // namespace recorder
