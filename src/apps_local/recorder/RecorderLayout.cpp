#include "RecorderLayout.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace recorder {
namespace {

constexpr int kClefWidth = 22;
constexpr int kKeyAccAdvance = 8;
constexpr int kMeterWidth = 18;
constexpr int kDiagramMinSlotW = 28;
constexpr int kDiagramHeight = 38;  // 4 holes * 8px + 3*1px gaps + 3px marked-box top margin
constexpr int kChordInkHeight = 13; // toybox::kTileFontId cap height
constexpr int kRefRowHeight = 60;

int keySigWidth(const KeySig& ks) {
  const int count = std::abs(static_cast<int>(ks.fifths));
  return count > 0 ? count * kKeyAccAdvance + 4 : 0;
}

int leadingHeaderWidth(const KeySig& ks, const bool showMeter) {
  return 6 + kClefWidth + keySigWidth(ks) + (showMeter ? kMeterWidth : 0) + 8;
}

int baseItemWidth(const Item& it, const bool hasDiagram) {
  switch (it.kind) {
    case ItemKind::Bar:
      switch (it.barKind) {
        case BarKind::RepeatBoth:
          return 18;
        case BarKind::RepeatStart:
        case BarKind::RepeatEnd:
          return 15;
        case BarKind::Double:
        case BarKind::End:
        case BarKind::Start:
          return 12;
        case BarKind::Single:
          return 10;
      }
      return 10;
    case ItemKind::KeyChange:
      return std::max(14, keySigWidth(it.keyChange) + 8);
    case ItemKind::MeterChange:
      return kMeterWidth + 4;
    case ItemKind::Rest:
      if (it.multiBarRest > 0) return 36;
      if (it.noteType == NoteType::Whole || it.noteType == NoteType::Half) return 26;
      return 20;
    case ItemKind::Note: {
      int w = 20;
      switch (it.noteType) {
        case NoteType::Whole:
          w = 38;
          break;
        case NoteType::Half:
          w = 32;
          break;
        case NoteType::Quarter:
          w = 26;
          break;
        case NoteType::Eighth:
          w = 21;
          break;
        case NoteType::Sixteenth:
          w = 18;
          break;
        case NoteType::ThirtySecond:
          w = 16;
          break;
      }
      if (it.dots > 0) w += 5 * it.dots;
      if (it.displayedAcc != Accidental::None) w += 10;
      if (hasDiagram && w < kDiagramMinSlotW) w = kDiagramMinSlotW;
      return w;
    }
  }
  return 16;
}

}  // namespace

bool isNoteMarked(const std::vector<int16_t>& markedNotes, const int16_t noteIndex) {
  if (noteIndex < 0) return false;
  return std::find(markedNotes.begin(), markedNotes.end(), noteIndex) != markedNotes.end();
}

ScoreLayout computeScoreLayout(const Tune& tune, const int16_t contentX, const int16_t contentY, const int16_t contentW,
                               const int16_t contentH, const RenderOptions& opts,
                               const std::vector<int16_t>& markedNotes) {
  ScoreLayout layout{};
  const int n = static_cast<int>(tune.items.size());
  layout.showDiagram.assign(n, 0);
  layout.isDiffNote.assign(n, 0);
  layout.isMarkedNote.assign(n, 0);

  if (n == 0 || contentW < 120 || contentH < 80) {
    layout.pageCount = 1;
    return layout;
  }

  // Step 1: Determine diagram visibility, Baroque<->German diff hints, and user marks.
  const bool diffActive = opts.diffHints && opts.system != FingeringSystem::DiziD;
  bool seenDiffMidi[128] = {};

  for (int i = 0; i < n; ++i) {
    const Item& it = tune.items[i];
    if (it.kind != ItemKind::Note) continue;

    const bool marked = isNoteMarked(markedNotes, it.noteIndex);
    layout.isMarkedNote[i] = marked ? 1 : 0;

    if (it.tiedFromPrev) continue;  // Tied continuation never repeats a fingering diagram.

    Fingering dummy{};
    const bool hasFingering = lookupFingering(opts.system, it.midiPitch, dummy);
    if (!hasFingering) continue;

    const bool isDiff = diffActive && differsBaroqueGerman(it.midiPitch);
    layout.isDiffNote[i] = isDiff ? 1 : 0;

    bool isFirstDiff = false;
    if (isDiff && it.midiPitch >= 0 && !seenDiffMidi[static_cast<unsigned>(it.midiPitch)]) {
      seenDiffMidi[static_cast<unsigned>(it.midiPitch)] = true;
      isFirstDiff = true;
    }

    bool show = false;
    switch (opts.fingeringMode) {
      case FingeringMode::Off:
        show = isFirstDiff;
        break;
      case FingeringMode::Marked:
        show = marked || isFirstDiff;
        break;
      case FingeringMode::Full:
        show = true;
        break;
    }
    layout.showDiagram[i] = show ? 1 : 0;
  }

  // Step 2: Partition items into indivisible bar groups for clean line breaking.
  struct MeasureSpan {
    int start = 0;
    int end = 0;
    int minWidth = 0;
  };
  std::vector<MeasureSpan> measures;
  {
    int mStart = 0;
    for (int i = 0; i < n; ++i) {
      if (tune.items[i].kind == ItemKind::Bar) {
        // Attach leading repeat/start bar at index 0 to the first measure instead of making a 1-barline stub.
        if (i == mStart && (tune.items[i].barKind == BarKind::RepeatStart || tune.items[i].barKind == BarKind::Start)) {
          continue;
        }
        MeasureSpan ms;
        ms.start = mStart;
        ms.end = i + 1;
        for (int k = ms.start; k < ms.end; ++k) {
          ms.minWidth += baseItemWidth(tune.items[k], layout.showDiagram[k] != 0);
        }
        measures.push_back(ms);
        mStart = i + 1;
      }
    }
    if (mStart < n) {
      MeasureSpan ms;
      ms.start = mStart;
      ms.end = n;
      for (int k = ms.start; k < ms.end; ++k) {
        ms.minWidth += baseItemWidth(tune.items[k], layout.showDiagram[k] != 0);
      }
      measures.push_back(ms);
    }
  }

  // Step 3: Pack measures onto horizontal staff lines.
  const int16_t staffLeftX = static_cast<int16_t>(contentX + 8);
  const int16_t staffRightX = static_cast<int16_t>(contentX + contentW - 8);
  const int totalStaffW = staffRightX - staffLeftX;

  KeySig runningKey = tune.key;
  Meter runningMeter = tune.meter;

  auto advanceRunningState = [&](const int fromIdx, const int toIdx) {
    for (int i = fromIdx; i < toIdx; ++i) {
      if (tune.items[i].kind == ItemKind::KeyChange) runningKey = tune.items[i].keyChange;
      else if (tune.items[i].kind == ItemKind::MeterChange) runningMeter = tune.items[i].meterChange;
    }
  };

  size_t mIdx = 0;
  while (mIdx < measures.size()) {
    StaffLine sl{};
    sl.leftX = staffLeftX;
    sl.rightX = staffRightX;
    sl.leadingKey = runningKey;
    sl.leadingMeter = runningMeter;
    sl.showMeter = layout.staves.empty();

    const int headerW = leadingHeaderWidth(sl.leadingKey, sl.showMeter);
    const int availW = std::max(80, totalStaffW - headerW - 6);

    sl.startItem = measures[mIdx].start;
    int usedW = 0;
    int endItem = sl.startItem;

    // If a single measure exceeds availW (e.g. free-meter tune without barlines), split at item granularity.
    if (measures[mIdx].minWidth > availW) {
      int k = measures[mIdx].start;
      int w = 0;
      while (k < measures[mIdx].end) {
        const int iw = baseItemWidth(tune.items[k], layout.showDiagram[k] != 0);
        if (k > measures[mIdx].start && w + iw > availW) break;
        w += iw;
        ++k;
      }
      endItem = k;
      usedW = w;
      if (k < measures[mIdx].end) {
        measures[mIdx].start = k;
        measures[mIdx].minWidth = 0;
        for (int j = k; j < measures[mIdx].end; ++j) {
          measures[mIdx].minWidth += baseItemWidth(tune.items[j], layout.showDiagram[j] != 0);
        }
      } else {
        ++mIdx;
      }
    } else {
      while (mIdx < measures.size()) {
        const int mw = measures[mIdx].minWidth;
        if (endItem > sl.startItem && usedW + mw > availW) break;
        usedW += mw;
        endItem = measures[mIdx].end;
        ++mIdx;
      }
    }

    sl.endItem = endItem;
    advanceRunningState(sl.startItem, sl.endItem);

    // Compute per-item X coordinates, justifying full lines cleanly.
    const int count = sl.endItem - sl.startItem;
    sl.itemX.resize(count);
    const bool isLastStaff = (mIdx >= measures.size());
    const bool justify = !isLastStaff || (usedW * 100 >= availW * 62);
    const float scale = (justify && usedW > 0) ? static_cast<float>(availW) / static_cast<float>(usedW) : 1.0f;

    float cursorX = static_cast<float>(sl.leftX + headerW);
    for (int i = 0; i < count; ++i) {
      const int idx = sl.startItem + i;
      const Item& it = tune.items[idx];
      const int bw = baseItemWidth(it, layout.showDiagram[idx] != 0);
      const float slotW = static_cast<float>(bw) * scale;

      if (it.kind == ItemKind::Bar) {
        // Place barline near the right edge of its slot so the final bar hits rightX.
        sl.itemX[i] = static_cast<int16_t>(std::lround(cursorX + slotW * 0.65f));
      } else {
        const float accShift = (it.kind == ItemKind::Note && it.displayedAcc != Accidental::None) ? 8.0f : 0.0f;
        sl.itemX[i] = static_cast<int16_t>(std::lround(cursorX + accShift + (slotW - accShift) * 0.36f));
      }

      if (layout.showDiagram[idx]) sl.hasDiagrams = true;
      if (opts.showChords && it.chord[0] != '\0') sl.hasChords = true;
      cursorX += slotW;
    }

    // Clamp final barline neatly to rightX on justified lines.
    if (justify && count > 0 && tune.items[sl.endItem - 1].kind == ItemKind::Bar) {
      sl.itemX[count - 1] = static_cast<int16_t>(sl.rightX - 2);
    }

    layout.staves.push_back(std::move(sl));
  }

  // Step 4: Vertical stacking & pagination.
  int16_t topStartY = contentY;
  if (opts.showRefRow) {
    layout.refRowTopY = contentY;
    layout.refRowHeight = kRefRowHeight;
    topStartY = static_cast<int16_t>(contentY + kRefRowHeight + 4);
  }
  const int16_t pageBottomY = static_cast<int16_t>(contentY + contentH - 4);

  int currentPage = 0;
  int16_t cursorY = topStartY;

  for (StaffLine& sl : layout.staves) {
    // Compute vertical extents needed above & below this specific staff.
    int maxStep = 8;  // top staff line F5
    int minStep = 0;  // bottom staff line E4
    bool hasVolta = false;
    bool hasFermata = false;
    for (int idx = sl.startItem; idx < sl.endItem; ++idx) {
      const Item& it = tune.items[idx];
      if (it.kind == ItemKind::Note) {
        if (it.diatonicStep > maxStep) maxStep = it.diatonicStep;
        if (it.diatonicStep < minStep) minStep = it.diatonicStep;
        if (it.fermata) hasFermata = true;
      } else if (it.kind == ItemKind::Bar && it.volta > 0) {
        hasVolta = true;
      }
    }

    const int highLedgerPx = std::max(0, (maxStep - 8) * kStaffSpace / 2);
    const int lowLedgerPx = std::max(0, (0 - minStep) * kStaffSpace / 2);

    // Clear upward stems/beams (notes around B4..D5 with stems up reach ~14px above staffTopY)
    // as well as high ledger lines, volta brackets, and fermatas.
    int stemClearance = std::max(15, highLedgerPx + 9);
    if (hasVolta) stemClearance = std::max(stemClearance, highLedgerPx + 19);
    if (hasFermata) stemClearance += 6;

    // Stack vertical bands cleanly bottom-up above staffTopY (zero overlap):
    // [chords 13+5] [diagrams 38+3] [stemClearance] [staff 28] [bottomReserve]
    int topReserve = stemClearance + 3;
    const int diagGapAboveStaff = stemClearance + 1;
    if (sl.hasDiagrams) {
      topReserve = diagGapAboveStaff + kDiagramHeight + 3;
    }
    if (sl.hasChords) {
      topReserve += kChordInkHeight + 5;
    }

    const int bottomReserve = std::max(14, 10 + lowLedgerPx);
    const int bandHeight = topReserve + kStaffHeight + bottomReserve;

    if (cursorY > topStartY && cursorY + bandHeight > pageBottomY) {
      ++currentPage;
      cursorY = topStartY;
    }

    sl.pageIndex = currentPage;
    sl.staffTopY = static_cast<int16_t>(cursorY + topReserve);
    sl.diagramBottomY = static_cast<int16_t>(sl.staffTopY - diagGapAboveStaff);
    // Exact ink baseline for chord symbols (never bleeds into diagrams or staff!).
    if (sl.hasDiagrams) {
      sl.chordBaselineY = static_cast<int16_t>(sl.diagramBottomY - kDiagramHeight - 5);
    } else {
      sl.chordBaselineY = static_cast<int16_t>(sl.staffTopY - stemClearance - 4);
    }

    // Emit touch hitboxes for every playable note on this staff.
    const int count = sl.endItem - sl.startItem;
    for (int i = 0; i < count; ++i) {
      const int idx = sl.startItem + i;
      const Item& it = tune.items[idx];
      if (it.kind != ItemKind::Note) continue;

      NoteHit hit{};
      hit.pageIndex = currentPage;
      hit.itemIndex = idx;
      hit.noteIndex = it.noteIndex;
      hit.midiPitch = it.midiPitch;
      hit.cx = sl.itemX[i];
      hit.cy = stepToY(sl.staffTopY, it.diatonicStep);

      const int16_t prevX = (i > 0) ? sl.itemX[i - 1] : static_cast<int16_t>(sl.leftX + 16);
      const int16_t nextX = (i + 1 < count) ? sl.itemX[i + 1] : sl.rightX;
      const int16_t leftBound = static_cast<int16_t>(std::max<int>(hit.cx - 18, (hit.cx + prevX) / 2));
      const int16_t rightBound = static_cast<int16_t>(std::min<int>(hit.cx + 18, (hit.cx + nextX) / 2));
      hit.hitX = leftBound;
      hit.hitW = static_cast<int16_t>(std::max<int>(14, rightBound - leftBound));
      hit.hitY = static_cast<int16_t>(sl.hasDiagrams ? sl.diagramBottomY - kDiagramHeight - 2 : sl.staffTopY - 16);
      const int16_t hitBottom = static_cast<int16_t>(sl.staffTopY + kStaffHeight + bottomReserve - 2);
      hit.hitH = static_cast<int16_t>(std::max<int>(28, hitBottom - hit.hitY));

      layout.hits.push_back(hit);
    }

    cursorY = static_cast<int16_t>(cursorY + bandHeight + 4);
  }

  layout.pageCount = currentPage + 1;
  return layout;
}

int hitTestNote(const ScoreLayout& layout, const int pageIndex, const int tx, const int ty) {
  int bestIdx = -1;
  int bestDistSq = 999999;
  for (int i = 0; i < static_cast<int>(layout.hits.size()); ++i) {
    const NoteHit& h = layout.hits[i];
    if (h.pageIndex != pageIndex) continue;
    if (tx >= h.hitX && tx < h.hitX + h.hitW && ty >= h.hitY && ty < h.hitY + h.hitH) {
      const int dx = tx - h.cx;
      const int dy = ty - h.cy;
      const int d2 = dx * dx + dy * dy;
      if (d2 < bestDistSq) {
        bestDistSq = d2;
        bestIdx = i;
      }
    }
  }
  return bestIdx;
}

}  // namespace recorder
