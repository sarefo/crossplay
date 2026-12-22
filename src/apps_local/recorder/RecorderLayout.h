#pragma once

#include <cstdint>
#include <vector>

#include "RecorderAbc.h"
#include "RecorderFingering.h"

namespace recorder {

constexpr int kStaffSpace = 7;                  // 7px between adjacent staff lines
constexpr int kStaffHeight = kStaffSpace * 4;   // 28px from F5 (top) to E4 (bottom)

struct RenderOptions {
  FingeringSystem system = FingeringSystem::German;
  FingeringMode fingeringMode = FingeringMode::Marked;
  bool diffHints = true;
  bool showChords = true;
  bool showRefRow = false;
};

struct StaffLine {
  int startItem = 0;
  int endItem = 0;
  int pageIndex = 0;
  int16_t leftX = 0;
  int16_t rightX = 0;
  int16_t staffTopY = 0;     // Y of top line (F5, diatonicStep = 8)
  int16_t diagramBottomY = 0;
  int16_t chordBaselineY = 0;
  bool hasDiagrams = false;
  bool hasChords = false;
  bool showMeter = false;
  KeySig leadingKey{};
  Meter leadingMeter{};
  std::vector<int16_t> itemX;
};

struct NoteHit {
  int pageIndex = 0;
  int itemIndex = 0;
  int16_t noteIndex = -1;
  int8_t midiPitch = 60;
  int16_t cx = 0;
  int16_t cy = 0;
  int16_t hitX = 0;
  int16_t hitY = 0;
  int16_t hitW = 0;
  int16_t hitH = 0;
};

struct ScoreLayout {
  int pageCount = 1;
  int16_t refRowTopY = 0;
  int16_t refRowHeight = 0;
  std::vector<StaffLine> staves;
  std::vector<NoteHit> hits;
  // Per-item flag: true when a fingering diagram should be drawn for this item.
  std::vector<uint8_t> showDiagram;
  // Per-item flag: true when this item is a Baroque<->German differing pitch.
  std::vector<uint8_t> isDiffNote;
  // Per-item flag: true when this item is explicitly marked by the user.
  std::vector<uint8_t> isMarkedNote;
};

// Y coordinate of a notehead on a staff whose top line (F5, step=8) is at `staffTopY`.
// Every diatonic step is half a staff space (3.5px).
inline int16_t stepToY(const int16_t staffTopY, const int diatonicStep) {
  return static_cast<int16_t>(staffTopY + ((8 - diatonicStep) * kStaffSpace) / 2);
}

// Checks whether note ordinal `noteIndex` is present in sorted/unsorted `markedNotes`.
bool isNoteMarked(const std::vector<int16_t>& markedNotes, int16_t noteIndex);

// Computes complete multi-page staff layout, x-positions, diagram visibility,
// and exact touch hitboxes for `tune` inside `[contentX, contentX+contentW) x [contentY, contentY+contentH)`.
ScoreLayout computeScoreLayout(const Tune& tune, int16_t contentX, int16_t contentY, int16_t contentW, int16_t contentH,
                               const RenderOptions& opts, const std::vector<int16_t>& markedNotes);

// Returns index into `layout.hits` for a touch at (tx, ty) on `pageIndex`, or -1 if none.
int hitTestNote(const ScoreLayout& layout, int pageIndex, int tx, int ty);

}  // namespace recorder
