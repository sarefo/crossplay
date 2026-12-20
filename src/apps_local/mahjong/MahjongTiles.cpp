#include "MahjongTiles.h"

namespace mahjongui {

namespace {

using namespace mahjong;

// Draws a small concentric Mahjong dot (outer ring + tiny center pip when big enough).
void drawDotPip(toybox::Screen& screen, const int16_t cx, const int16_t cy, const int16_t r, const fui::Color fg,
                const fui::Color bg, const bool solid) {
  if (r <= 2) {
    toybox::disc(screen, cx, cy, r, fg);
    return;
  }
  if (solid) {
    toybox::disc(screen, cx, cy, r, fg);
    if (r >= 4) toybox::disc(screen, cx, cy, 1, bg);
  } else {
    const int16_t w = static_cast<int16_t>(r >= 6 ? 2 : 1);
    toybox::ring(screen, cx, cy, r, w, fg, bg);
    if (r >= 5) toybox::disc(screen, cx, cy, static_cast<int16_t>(r >= 8 ? 2 : 1), fg);
  }
}

void drawDots(toybox::Screen& screen, const fui::Rect& in, const int rank, const fui::Color fg, const fui::Color bg) {
  const int16_t cx = static_cast<int16_t>(in.x + in.width / 2);
  const int16_t cy = static_cast<int16_t>(in.y + in.height / 2);
  const int16_t minDim = in.width < in.height ? in.width : in.height;

  if (rank == 1) {
    // Classic 1-Dot medallion: double ring + center disc + 4 cardinal pips.
    const int16_t outerR = static_cast<int16_t>((minDim * 42) / 100);
    const int16_t midR = static_cast<int16_t>((outerR * 60) / 100);
    toybox::ring(screen, cx, cy, outerR, 2, fg, bg);
    if (midR >= 5) toybox::ring(screen, cx, cy, midR, 2, fg, bg);
    toybox::disc(screen, cx, cy, static_cast<int16_t>(outerR >= 14 ? 3 : 2), fg);
    if (outerR >= 12) {
      const int16_t pr = static_cast<int16_t>((outerR + midR) / 2);
      toybox::disc(screen, cx, static_cast<int16_t>(cy - pr), 1, fg);
      toybox::disc(screen, cx, static_cast<int16_t>(cy + pr), 1, fg);
      toybox::disc(screen, static_cast<int16_t>(cx - pr), cy, 1, fg);
      toybox::disc(screen, static_cast<int16_t>(cx + pr), cy, 1, fg);
    }
    return;
  }

  auto ptX = [&](const int num, const int den) -> int16_t {
    return static_cast<int16_t>(in.x + (in.width * num) / den);
  };
  auto ptY = [&](const int num, const int den) -> int16_t {
    return static_cast<int16_t>(in.y + (in.height * num) / den);
  };

  if (rank == 2) {
    const int16_t r = static_cast<int16_t>(minDim / 5);
    drawDotPip(screen, cx, ptY(28, 100), r, fg, bg, false);
    drawDotPip(screen, cx, ptY(72, 100), r, fg, bg, true);
    return;
  }
  if (rank == 3) {
    const int16_t r = static_cast<int16_t>(minDim / 6);
    drawDotPip(screen, ptX(26, 100), ptY(22, 100), r, fg, bg, false);
    drawDotPip(screen, cx, cy, r, fg, bg, true);
    drawDotPip(screen, ptX(74, 100), ptY(78, 100), r, fg, bg, false);
    return;
  }
  if (rank == 4) {
    const int16_t r = static_cast<int16_t>(minDim / 6);
    drawDotPip(screen, ptX(30, 100), ptY(28, 100), r, fg, bg, false);
    drawDotPip(screen, ptX(70, 100), ptY(28, 100), r, fg, bg, true);
    drawDotPip(screen, ptX(30, 100), ptY(72, 100), r, fg, bg, true);
    drawDotPip(screen, ptX(70, 100), ptY(72, 100), r, fg, bg, false);
    return;
  }
  if (rank == 5) {
    const int16_t r = static_cast<int16_t>(minDim / 7);
    drawDotPip(screen, ptX(26, 100), ptY(22, 100), r, fg, bg, false);
    drawDotPip(screen, ptX(74, 100), ptY(22, 100), r, fg, bg, false);
    drawDotPip(screen, cx, cy, r, fg, bg, true);
    drawDotPip(screen, ptX(26, 100), ptY(78, 100), r, fg, bg, false);
    drawDotPip(screen, ptX(74, 100), ptY(78, 100), r, fg, bg, false);
    return;
  }
  if (rank == 6) {
    const int16_t r = static_cast<int16_t>(minDim / 7);
    // Classic 6-dot: 2 spaced above, 2x2 close below.
    drawDotPip(screen, ptX(30, 100), ptY(20, 100), r, fg, bg, false);
    drawDotPip(screen, ptX(70, 100), ptY(20, 100), r, fg, bg, false);
    drawDotPip(screen, ptX(30, 100), ptY(58, 100), r, fg, bg, true);
    drawDotPip(screen, ptX(70, 100), ptY(58, 100), r, fg, bg, true);
    drawDotPip(screen, ptX(30, 100), ptY(82, 100), r, fg, bg, true);
    drawDotPip(screen, ptX(70, 100), ptY(82, 100), r, fg, bg, true);
    return;
  }
  if (rank == 7) {
    const int16_t r = static_cast<int16_t>((minDim * 12) / 100);
    // Classic 7-dot: 3 slanted above + 2x2 block below.
    drawDotPip(screen, ptX(22, 100), ptY(16, 100), r, fg, bg, false);
    drawDotPip(screen, cx, ptY(24, 100), r, fg, bg, false);
    drawDotPip(screen, ptX(78, 100), ptY(32, 100), r, fg, bg, false);
    drawDotPip(screen, ptX(30, 100), ptY(60, 100), r, fg, bg, true);
    drawDotPip(screen, ptX(70, 100), ptY(60, 100), r, fg, bg, true);
    drawDotPip(screen, ptX(30, 100), ptY(84, 100), r, fg, bg, true);
    drawDotPip(screen, ptX(70, 100), ptY(84, 100), r, fg, bg, true);
    return;
  }
  if (rank == 8) {
    const int16_t r = static_cast<int16_t>((minDim * 12) / 100);
    // 2 columns x 4 rows.
    for (int row = 0; row < 4; ++row) {
      const int16_t py = ptY(15 + row * 23, 100);
      drawDotPip(screen, ptX(30, 100), py, r, fg, bg, row % 2 == 1);
      drawDotPip(screen, ptX(70, 100), py, r, fg, bg, row % 2 == 1);
    }
    return;
  }
  // 9-Dot: 3x3 grid.
  const int16_t r = static_cast<int16_t>((minDim * 12) / 100);
  for (int row = 0; row < 3; ++row) {
    const int16_t py = ptY(20 + row * 30, 100);
    for (int col = 0; col < 3; ++col) {
      const int16_t px = ptX(20 + col * 30, 100);
      drawDotPip(screen, px, py, r, fg, bg, row == 1);
    }
  }
}

// Draws one vertical bamboo stalk centered at (cx, cy) with height `h` and width `w`.
void drawStick(toybox::Screen& screen, const int16_t cx, const int16_t cy, const int16_t w, const int16_t h,
               const fui::Color fg, const fui::Color bg) {
  auto& t = screen.target();
  const fui::Paint pFg = fui::Paint::solid(fg);
  const fui::Paint pBg = fui::Paint::solid(bg);
  const int16_t x = static_cast<int16_t>(cx - w / 2);
  const int16_t y = static_cast<int16_t>(cy - h / 2);
  // Stalk body + slightly wider end caps + center node notch.
  t.fill(fui::makeRect(x, y, w, h), pFg);
  t.fill(fui::makeRect(static_cast<int16_t>(x - 1), y, static_cast<int16_t>(w + 2), 2), pFg);
  t.fill(fui::makeRect(static_cast<int16_t>(x - 1), static_cast<int16_t>(y + h - 2), static_cast<int16_t>(w + 2), 2),
         pFg);
  if (h >= 8) {
    t.fill(fui::makeRect(x, cy, w, 1), pBg);
  }
}

void drawBamboo(toybox::Screen& screen, const fui::Rect& in, const int rank, const fui::Color fg, const fui::Color bg) {
  auto& t = screen.target();
  const fui::Paint pFg = fui::Paint::solid(fg);
  const int16_t cx = static_cast<int16_t>(in.x + in.width / 2);
  const int16_t cy = static_cast<int16_t>(in.y + in.height / 2);

  if (rank == 1) {
    // Classic 1-Bamboo stylized bird silhouette: crested head, round body,
    // fanned tail, and perch bar. Unmistakable at 34x38px and up.
    const int16_t headR = static_cast<int16_t>(in.width >= 44 ? 5 : 4);
    const int16_t bodyR = static_cast<int16_t>(in.width >= 44 ? 8 : 6);
    const int16_t hx = static_cast<int16_t>(cx - bodyR / 2);
    const int16_t hy = static_cast<int16_t>(in.y + (in.height * 26) / 100);
    const int16_t bx = static_cast<int16_t>(cx + 1);
    const int16_t by = static_cast<int16_t>(in.y + (in.height * 54) / 100);

    toybox::disc(screen, hx, hy, headR, fg);
    toybox::disc(screen, static_cast<int16_t>(hx - 1), static_cast<int16_t>(hy - 1), 1, bg);  // eye
    // Beak pointing left.
    t.line(fui::Point{static_cast<int16_t>(hx - headR), hy},
           fui::Point{static_cast<int16_t>(hx - headR - 4), static_cast<int16_t>(hy + 1)}, 2, pFg);
    // Neck + body with wing arc.
    t.line(fui::Point{hx, static_cast<int16_t>(hy + headR - 1)}, fui::Point{bx, by}, 4, pFg);
    toybox::disc(screen, bx, by, bodyR, fg);
    if (bodyR >= 6) {
      toybox::disc(screen, static_cast<int16_t>(bx + 1), by, static_cast<int16_t>(bodyR - 3), bg);
      toybox::disc(screen, static_cast<int16_t>(bx + 1), by, 2, fg);
    }
    // Tail feathers fanning down-right.
    const int16_t tailY = static_cast<int16_t>(in.y + (in.height * 86) / 100);
    t.line(fui::Point{static_cast<int16_t>(bx + 2), static_cast<int16_t>(by + 2)},
           fui::Point{static_cast<int16_t>(cx + in.width / 3), tailY}, 2, pFg);
    t.line(fui::Point{bx, static_cast<int16_t>(by + bodyR - 1)},
           fui::Point{static_cast<int16_t>(cx + in.width / 6), tailY}, 2, pFg);
    // Perch bar under feet.
    t.fill(fui::makeRect(static_cast<int16_t>(in.x + 5), static_cast<int16_t>(in.y + in.height - 5),
                         static_cast<int16_t>(in.width - 10), 2),
           pFg);
    return;
  }

  auto ptX = [&](const int num, const int den) -> int16_t {
    return static_cast<int16_t>(in.x + (in.width * num) / den);
  };
  auto ptY = [&](const int num, const int den) -> int16_t {
    return static_cast<int16_t>(in.y + (in.height * num) / den);
  };

  const int16_t w = static_cast<int16_t>(in.width >= 44 ? 4 : 3);
  const int16_t h2 = static_cast<int16_t>((in.height * 38) / 100);
  const int16_t h3 = static_cast<int16_t>((in.height * 26) / 100);

  if (rank == 2) {
    drawStick(screen, cx, ptY(28, 100), w, h2, fg, bg);
    drawStick(screen, cx, ptY(72, 100), w, h2, fg, bg);
    return;
  }
  if (rank == 3) {
    drawStick(screen, cx, ptY(28, 100), w, h2, fg, bg);
    drawStick(screen, ptX(30, 100), ptY(72, 100), w, h2, fg, bg);
    drawStick(screen, ptX(70, 100), ptY(72, 100), w, h2, fg, bg);
    return;
  }
  if (rank == 4) {
    drawStick(screen, ptX(30, 100), ptY(28, 100), w, h2, fg, bg);
    drawStick(screen, ptX(70, 100), ptY(28, 100), w, h2, fg, bg);
    drawStick(screen, ptX(30, 100), ptY(72, 100), w, h2, fg, bg);
    drawStick(screen, ptX(70, 100), ptY(72, 100), w, h2, fg, bg);
    return;
  }
  if (rank == 5) {
    drawStick(screen, ptX(22, 100), ptY(28, 100), w, h2, fg, bg);
    drawStick(screen, ptX(78, 100), ptY(28, 100), w, h2, fg, bg);
    drawStick(screen, cx, cy, w, h2, fg, bg);
    drawStick(screen, ptX(22, 100), ptY(72, 100), w, h2, fg, bg);
    drawStick(screen, ptX(78, 100), ptY(72, 100), w, h2, fg, bg);
    return;
  }
  if (rank == 6) {
    for (int col = 0; col < 3; ++col) {
      const int16_t px = ptX(22 + col * 28, 100);
      drawStick(screen, px, ptY(28, 100), w, h2, fg, bg);
      drawStick(screen, px, ptY(72, 100), w, h2, fg, bg);
    }
    return;
  }
  if (rank == 7) {
    drawStick(screen, cx, ptY(18, 100), w, h3, fg, bg);
    for (int col = 0; col < 3; ++col) {
      const int16_t px = ptX(22 + col * 28, 100);
      drawStick(screen, px, ptY(50, 100), w, h3, fg, bg);
      drawStick(screen, px, ptY(82, 100), w, h3, fg, bg);
    }
    return;
  }
  if (rank == 8) {
    // Authentic 8-Bamboo: outer 4 vertical sticks + inner M/W diagonals.
    drawStick(screen, ptX(20, 100), ptY(28, 100), w, h2, fg, bg);
    drawStick(screen, ptX(80, 100), ptY(28, 100), w, h2, fg, bg);
    drawStick(screen, ptX(20, 100), ptY(72, 100), w, h2, fg, bg);
    drawStick(screen, ptX(80, 100), ptY(72, 100), w, h2, fg, bg);
    // Top V
    t.line(fui::Point{ptX(34, 100), ptY(14, 100)}, fui::Point{cx, ptY(44, 100)}, 3, pFg);
    t.line(fui::Point{ptX(66, 100), ptY(14, 100)}, fui::Point{cx, ptY(44, 100)}, 3, pFg);
    // Bottom ^
    t.line(fui::Point{ptX(34, 100), ptY(86, 100)}, fui::Point{cx, ptY(56, 100)}, 3, pFg);
    t.line(fui::Point{ptX(66, 100), ptY(86, 100)}, fui::Point{cx, ptY(56, 100)}, 3, pFg);
    return;
  }
  // 9-Bamboo: 3 rows x 3 cols.
  for (int row = 0; row < 3; ++row) {
    const int16_t py = ptY(18 + row * 32, 100);
    for (int col = 0; col < 3; ++col) {
      drawStick(screen, ptX(22 + col * 28, 100), py, w, h3, fg, bg);
    }
  }
}

void drawCharacters(toybox::Screen& screen, const fui::Rect& in, const int rank, const fui::Color fg) {
  auto& t = screen.target();
  const fui::Paint pFg = fui::Paint::solid(fg);

  // Crisp numeral 1..9 in the upper half.
  char num[2] = {static_cast<char>('0' + rank), '\0'};
  fui::TextStyle style;
  const bool big = in.height >= 48;
  style.font = big ? toybox::kUiFont : toybox::kTileFont;
  style.color = fg;
  style.align = fui::TextAlign::Center;
  const toybox::CutMetrics& cut = big ? toybox::kUiCut : toybox::kTileCut;
  const fui::Rect numBox = fui::makeRect(in.x, in.y, in.width, static_cast<int16_t>((in.height * 54) / 100));
  t.text(toybox::inkCentred(numBox, cut), num, style);

  // Stylized Wan (萬) emblem in the lower half: crown bar with twin ticks over a
  // crisp divided square seal, unmistakably separating Characters from Dots & Bamboo.
  const int16_t wy = static_cast<int16_t>(in.y + (in.height * 58) / 100);
  const int16_t wh = static_cast<int16_t>(in.height - (in.height * 58) / 100 - 2);
  const int16_t ww = static_cast<int16_t>((in.width * 68) / 100);
  const int16_t wx = static_cast<int16_t>(in.x + (in.width - ww) / 2);
  if (wh < 8 || ww < 12) return;

  // Top grass-radical bar + two vertical ticks.
  t.fill(fui::makeRect(wx, static_cast<int16_t>(wy + 2), ww, 2), pFg);
  t.fill(fui::makeRect(static_cast<int16_t>(wx + ww / 4), wy, 2, 5), pFg);
  t.fill(fui::makeRect(static_cast<int16_t>(wx + (ww * 3) / 4 - 1), wy, 2, 5), pFg);

  // Lower divided seal box.
  const int16_t boxY = static_cast<int16_t>(wy + 6);
  const int16_t boxH = static_cast<int16_t>(wh - 6);
  if (boxH >= 5) {
    const int16_t boxW = static_cast<int16_t>(ww - 4);
    const int16_t boxX = static_cast<int16_t>(wx + 2);
    t.stroke(fui::makeRect(boxX, boxY, boxW, boxH), pFg, 2);
    t.fill(fui::makeRect(static_cast<int16_t>(boxX + boxW / 2 - 1), boxY, 2, boxH), pFg);
  }
}

void drawWind(toybox::Screen& screen, const fui::Rect& in, const int rank, const fui::Color fg, const fui::Color bg) {
  auto& t = screen.target();
  const fui::Paint pFg = fui::Paint::solid(fg);
  const int16_t cx = static_cast<int16_t>(in.x + in.width / 2);
  const int16_t cy = static_cast<int16_t>(in.y + in.height / 2);
  const int16_t minDim = in.width < in.height ? in.width : in.height;
  const int16_t r = static_cast<int16_t>((minDim * 42) / 100);

  // Compass ring + bold cardinal pointer notch pointing East/South/West/North.
  toybox::ring(screen, cx, cy, r, 2, fg, bg);
  const int16_t notch = 3;
  if (rank == 0) {  // East (right)
    toybox::disc(screen, static_cast<int16_t>(cx + r), cy, notch, fg);
  } else if (rank == 1) {  // South (down)
    toybox::disc(screen, cx, static_cast<int16_t>(cy + r), notch, fg);
  } else if (rank == 2) {  // West (left)
    toybox::disc(screen, static_cast<int16_t>(cx - r), cy, notch, fg);
  } else {  // North (up)
    toybox::disc(screen, cx, static_cast<int16_t>(cy - r), notch, fg);
  }

  static constexpr const char* kLetters[4] = {"E", "S", "W", "N"};
  fui::TextStyle style;
  const bool big = in.width >= 48;
  style.font = big ? toybox::kUiFont : toybox::kTileFont;
  style.color = fg;
  style.align = fui::TextAlign::Center;
  const toybox::CutMetrics& cut = big ? toybox::kUiCut : toybox::kTileCut;
  t.text(toybox::inkCentred(in, cut), kLetters[rank & 3], style);
  (void)pFg;
}

void drawDragon(toybox::Screen& screen, const fui::Rect& in, const int rank, const fui::Color fg) {
  auto& t = screen.target();
  const fui::Paint pFg = fui::Paint::solid(fg);
  const int16_t cx = static_cast<int16_t>(in.x + in.width / 2);
  const int16_t cy = static_cast<int16_t>(in.y + in.height / 2);

  if (rank == 0) {
    // Red Dragon (中): iconic rectangular frame pierced vertically through center.
    const int16_t bw = static_cast<int16_t>((in.width * 72) / 100);
    const int16_t bh = static_cast<int16_t>((in.height * 38) / 100);
    const int16_t bx = static_cast<int16_t>(cx - bw / 2);
    const int16_t by = static_cast<int16_t>(cy - bh / 2);
    const int16_t strokeW = static_cast<int16_t>(in.width >= 46 ? 3 : 2);
    t.stroke(fui::makeRect(bx, by, bw, bh), pFg, strokeW);
    t.fill(fui::makeRect(static_cast<int16_t>(cx - strokeW / 2), static_cast<int16_t>(in.y + 3), strokeW,
                         static_cast<int16_t>(in.height - 6)),
           pFg);
    return;
  }

  if (rank == 1) {
    // Green Dragon (發): bold stylized crown chevron + twin horizontal bars +
    // splayed legs -- distinct silhouette from both 中 and White Dragon.
    const int16_t w = static_cast<int16_t>((in.width * 72) / 100);
    const int16_t lx = static_cast<int16_t>(cx - w / 2);
    const int16_t rx = static_cast<int16_t>(cx + w / 2);
    const int16_t topY = static_cast<int16_t>(in.y + 5);
    const int16_t midY = static_cast<int16_t>(in.y + (in.height * 46) / 100);
    const int16_t botY = static_cast<int16_t>(in.y + in.height - 5);
    const uint8_t sw = static_cast<uint8_t>(in.width >= 46 ? 3 : 2);

    // Crown chevron
    t.line(fui::Point{cx, topY}, fui::Point{lx, midY}, sw, pFg);
    t.line(fui::Point{cx, topY}, fui::Point{rx, midY}, sw, pFg);
    // Double crossbars
    t.fill(fui::makeRect(static_cast<int16_t>(lx + 3), midY, static_cast<int16_t>(w - 6), sw), pFg);
    t.fill(fui::makeRect(lx, static_cast<int16_t>(midY + 7), w, sw), pFg);
    // Twin vertical pillars below
    const int16_t legTop = static_cast<int16_t>(midY + 7);
    t.fill(fui::makeRect(static_cast<int16_t>(cx - w / 4), legTop, sw, static_cast<int16_t>(botY - legTop)), pFg);
    t.fill(fui::makeRect(static_cast<int16_t>(cx + w / 4 - sw + 1), legTop, sw, static_cast<int16_t>(botY - legTop)),
           pFg);
    return;
  }

  // White Dragon (白): iconic ornamental double rectangular frame ("soap" tile).
  const int16_t outerPad = 3;
  const fui::Rect outer = fui::makeRect(static_cast<int16_t>(in.x + outerPad), static_cast<int16_t>(in.y + outerPad),
                                        static_cast<int16_t>(in.width - outerPad * 2),
                                        static_cast<int16_t>(in.height - outerPad * 2));
  t.stroke(outer, pFg, 2);
  const int16_t innerPad = static_cast<int16_t>(in.width >= 46 ? 8 : 7);
  if (in.width > innerPad * 2 + 4 && in.height > innerPad * 2 + 4) {
    const fui::Rect inner =
        fui::makeRect(static_cast<int16_t>(in.x + innerPad), static_cast<int16_t>(in.y + innerPad),
                      static_cast<int16_t>(in.width - innerPad * 2), static_cast<int16_t>(in.height - innerPad * 2));
    t.stroke(inner, pFg, 2);
    // Corner studs between the two frames.
    t.fill(fui::makeRect(static_cast<int16_t>(outer.x + 2), static_cast<int16_t>(outer.y + 2), 2, 2), pFg);
    t.fill(fui::makeRect(static_cast<int16_t>(outer.right() - 4), static_cast<int16_t>(outer.y + 2), 2, 2), pFg);
    t.fill(fui::makeRect(static_cast<int16_t>(outer.x + 2), static_cast<int16_t>(outer.bottom() - 4), 2, 2), pFg);
    t.fill(fui::makeRect(static_cast<int16_t>(outer.right() - 4), static_cast<int16_t>(outer.bottom() - 4), 2, 2), pFg);
  }
}

void drawBadge(toybox::Screen& screen, const fui::Rect& in, const char* letter, const bool filled, const fui::Color fg,
               const fui::Color bg) {
  auto& t = screen.target();
  const int16_t bw = 13;
  const int16_t bh = 14;
  const fui::Rect box = fui::makeRect(in.x, in.y, bw, bh);
  if (filled) {
    t.fill(box, fui::Paint::solid(fg), 2);
  } else {
    t.fill(box, fui::Paint::solid(bg), 2);
    t.stroke(box, fui::Paint::solid(fg), 1, 2);
  }
  fui::TextStyle st;
  st.font = toybox::kTileFont;
  st.color = filled ? bg : fg;
  st.align = fui::TextAlign::Center;
  t.text(toybox::inkCentred(box, toybox::kTileCut), letter, st);
}

void drawFlower(toybox::Screen& screen, const fui::Rect& in, const int rank, const fui::Color fg, const fui::Color bg) {
  auto& t = screen.target();
  const fui::Paint pFg = fui::Paint::solid(fg);

  // Solid F badge says "any Flower matches any Flower".
  drawBadge(screen, in, "F", true, fg, bg);

  const int16_t cx = static_cast<int16_t>(in.x + in.width / 2 + 2);
  const int16_t cy = static_cast<int16_t>(in.y + (in.height * 60) / 100);
  const int16_t r = static_cast<int16_t>((in.width * 24) / 100);

  if (rank == 0) {
    // Plum: 5-petal blossom.
    const int16_t pr = static_cast<int16_t>(r / 2 + 1);
    toybox::disc(screen, cx, static_cast<int16_t>(cy - r + 1), pr, fg);
    toybox::disc(screen, static_cast<int16_t>(cx + r - 1), static_cast<int16_t>(cy - r / 3), pr, fg);
    toybox::disc(screen, static_cast<int16_t>(cx - r + 1), static_cast<int16_t>(cy - r / 3), pr, fg);
    toybox::disc(screen, static_cast<int16_t>(cx + (r * 2) / 3), static_cast<int16_t>(cy + r - 1), pr, fg);
    toybox::disc(screen, static_cast<int16_t>(cx - (r * 2) / 3), static_cast<int16_t>(cy + r - 1), pr, fg);
    toybox::disc(screen, cx, cy, static_cast<int16_t>(pr > 2 ? pr - 1 : 2), bg);
  } else if (rank == 1) {
    // Orchid: 4-petal cross blossom + stem.
    const int16_t pr = static_cast<int16_t>(r / 2 + 1);
    toybox::disc(screen, cx, static_cast<int16_t>(cy - r), pr, fg);
    toybox::disc(screen, cx, static_cast<int16_t>(cy + r), pr, fg);
    toybox::disc(screen, static_cast<int16_t>(cx - r), cy, pr, fg);
    toybox::disc(screen, static_cast<int16_t>(cx + r), cy, pr, fg);
    toybox::disc(screen, cx, cy, 2, bg);
  } else if (rank == 2) {
    // Chrysanthemum: radiating starburst + center ring.
    t.line(fui::Point{static_cast<int16_t>(cx - r - 2), cy}, fui::Point{static_cast<int16_t>(cx + r + 2), cy}, 2, pFg);
    t.line(fui::Point{cx, static_cast<int16_t>(cy - r - 2)}, fui::Point{cx, static_cast<int16_t>(cy + r + 2)}, 2, pFg);
    t.line(fui::Point{static_cast<int16_t>(cx - r), static_cast<int16_t>(cy - r)},
           fui::Point{static_cast<int16_t>(cx + r), static_cast<int16_t>(cy + r)}, 2, pFg);
    t.line(fui::Point{static_cast<int16_t>(cx + r), static_cast<int16_t>(cy - r)},
           fui::Point{static_cast<int16_t>(cx - r), static_cast<int16_t>(cy + r)}, 2, pFg);
    toybox::ring(screen, cx, cy, static_cast<int16_t>(r / 2 + 1), 2, fg, bg);
  } else {
    // Lotus: 3-petal tulip cup + stem.
    t.line(fui::Point{cx, static_cast<int16_t>(cy + r + 2)}, fui::Point{cx, static_cast<int16_t>(cy - r - 1)}, 2, pFg);
    t.line(fui::Point{cx, static_cast<int16_t>(cy + 3)},
           fui::Point{static_cast<int16_t>(cx - r), static_cast<int16_t>(cy - r)}, 3, pFg);
    t.line(fui::Point{cx, static_cast<int16_t>(cy + 3)},
           fui::Point{static_cast<int16_t>(cx + r), static_cast<int16_t>(cy - r)}, 3, pFg);
    toybox::disc(screen, cx, static_cast<int16_t>(cy - 2), static_cast<int16_t>(r / 2 + 1), fg);
  }
}

void drawSeason(toybox::Screen& screen, const fui::Rect& in, const int rank, const fui::Color fg, const fui::Color bg) {
  auto& t = screen.target();
  const fui::Paint pFg = fui::Paint::solid(fg);

  // Outlined S badge says "any Season matches any Season" (distinct from filled F).
  drawBadge(screen, in, "S", false, fg, bg);

  const int16_t cx = static_cast<int16_t>(in.x + in.width / 2 + 2);
  const int16_t cy = static_cast<int16_t>(in.y + (in.height * 60) / 100);
  const int16_t r = static_cast<int16_t>((in.width * 24) / 100);

  if (rank == 0) {
    // Spring: sprouting stem with twin leaves.
    t.line(fui::Point{cx, static_cast<int16_t>(cy + r + 2)}, fui::Point{cx, static_cast<int16_t>(cy - r)}, 2, pFg);
    t.line(fui::Point{cx, static_cast<int16_t>(cy + 2)},
           fui::Point{static_cast<int16_t>(cx - r), static_cast<int16_t>(cy - r / 2)}, 3, pFg);
    t.line(fui::Point{cx, static_cast<int16_t>(cy - 1)},
           fui::Point{static_cast<int16_t>(cx + r), static_cast<int16_t>(cy - r)}, 3, pFg);
  } else if (rank == 1) {
    // Summer: sun disc with rays.
    toybox::ring(screen, cx, cy, static_cast<int16_t>(r / 2 + 2), 2, fg, bg);
    const int16_t d = static_cast<int16_t>(r + 2);
    t.line(fui::Point{cx, static_cast<int16_t>(cy - d)}, fui::Point{cx, static_cast<int16_t>(cy - r / 2 - 3)}, 2, pFg);
    t.line(fui::Point{cx, static_cast<int16_t>(cy + r / 2 + 3)}, fui::Point{cx, static_cast<int16_t>(cy + d)}, 2, pFg);
    t.line(fui::Point{static_cast<int16_t>(cx - d), cy}, fui::Point{static_cast<int16_t>(cx - r / 2 - 3), cy}, 2, pFg);
    t.line(fui::Point{static_cast<int16_t>(cx + r / 2 + 3), cy}, fui::Point{static_cast<int16_t>(cx + d), cy}, 2, pFg);
  } else if (rank == 2) {
    // Autumn: crisp diamond leaf + vein + stem.
    t.line(fui::Point{cx, static_cast<int16_t>(cy - r - 1)}, fui::Point{static_cast<int16_t>(cx + r), cy}, 2, pFg);
    t.line(fui::Point{static_cast<int16_t>(cx + r), cy}, fui::Point{cx, static_cast<int16_t>(cy + r)}, 2, pFg);
    t.line(fui::Point{cx, static_cast<int16_t>(cy + r)}, fui::Point{static_cast<int16_t>(cx - r), cy}, 2, pFg);
    t.line(fui::Point{static_cast<int16_t>(cx - r), cy}, fui::Point{cx, static_cast<int16_t>(cy - r - 1)}, 2, pFg);
    t.line(fui::Point{cx, static_cast<int16_t>(cy - r + 1)}, fui::Point{cx, static_cast<int16_t>(cy + r + 3)}, 2, pFg);
  } else {
    // Winter: 6-point snowflake crystal.
    t.line(fui::Point{cx, static_cast<int16_t>(cy - r - 1)}, fui::Point{cx, static_cast<int16_t>(cy + r + 1)}, 2, pFg);
    t.line(fui::Point{static_cast<int16_t>(cx - r), static_cast<int16_t>(cy - r / 2)},
           fui::Point{static_cast<int16_t>(cx + r), static_cast<int16_t>(cy + r / 2)}, 2, pFg);
    t.line(fui::Point{static_cast<int16_t>(cx - r), static_cast<int16_t>(cy + r / 2)},
           fui::Point{static_cast<int16_t>(cx + r), static_cast<int16_t>(cy - r / 2)}, 2, pFg);
    toybox::disc(screen, cx, cy, 2, fg);
  }
}

}  // namespace

void drawTile(toybox::Screen& screen, const fui::Rect& face, const int16_t depth, const uint8_t tile,
              const TileState state) {
  auto& t = screen.target();
  const fui::Paint black = fui::Paint::solid(fui::Color::Black);
  const fui::Paint white = fui::Paint::solid(fui::Color::White);

  // 1. Oblique 3D bottom-right tile walls.
  // A crisp 1px white gleam right under the face separates stacked ivory edges
  // so 4-5 layers read cleanly instead of merging into a solid black block.
  if (depth > 0) {
    t.fill(fui::makeRect(static_cast<int16_t>(face.x + depth), static_cast<int16_t>(face.y + face.height), face.width,
                         depth),
           black);
    t.fill(fui::makeRect(static_cast<int16_t>(face.x + face.width), static_cast<int16_t>(face.y + depth), depth,
                         face.height),
           black);
    // Connecting corner square at bottom-right.
    t.fill(fui::makeRect(static_cast<int16_t>(face.x + face.width), static_cast<int16_t>(face.y + face.height), depth,
                         depth),
           black);
    if (depth >= 3) {
      t.fill(fui::makeRect(static_cast<int16_t>(face.x + depth), face.bottom(), static_cast<int16_t>(face.width - 1),
                           1),
             white);
      t.fill(fui::makeRect(face.right(), static_cast<int16_t>(face.y + depth), 1,
                           static_cast<int16_t>(face.height - 1)),
             white);
    }
  }

  // 2. Tile front face background & border.
  const bool inverted = (state == TileState::Selected);
  const fui::Color fg = inverted ? fui::Color::White : fui::Color::Black;
  const fui::Color bg = inverted ? fui::Color::Black : fui::Color::White;

  fui::Paint faceBg = white;
  if (inverted) {
    faceBg = black;
  } else if (state == TileState::Blocked) {
    // CardArt's exact e-ink dimming idiom: light dither stays legible and
    // cuts ghosting across large changing regions.
    faceBg = fui::Paint::dither(fui::Color::LightGray);
  }
  t.fill(face, faceBg, 3);
  t.stroke(face, black, state == TileState::Hinted ? 3 : 2, 3);
  if (inverted && face.width >= 16 && face.height >= 16) {
    t.stroke(fui::makeRect(static_cast<int16_t>(face.x + 2), static_cast<int16_t>(face.y + 2),
                           static_cast<int16_t>(face.width - 4), static_cast<int16_t>(face.height - 4)),
             white, 1, 2);
  }
  if (state == TileState::Hinted) {
    const fui::Rect hintBox = fui::makeRect(static_cast<int16_t>(face.x + 3), static_cast<int16_t>(face.y + 3),
                                            static_cast<int16_t>(face.width - 6),
                                            static_cast<int16_t>(face.height - 6));
    toybox::bracket(screen, hintBox, 8, 2);
  }

  // 3. Tile face artwork.
  const int16_t pad = 4;
  if (face.width <= pad * 2 + 8 || face.height <= pad * 2 + 8) return;
  const fui::Rect in = fui::makeRect(static_cast<int16_t>(face.x + pad), static_cast<int16_t>(face.y + pad),
                                     static_cast<int16_t>(face.width - pad * 2),
                                     static_cast<int16_t>(face.height - pad * 2));

  const Suit s = suitOf(tile);
  const int r = rankOf(tile);
  switch (s) {
    case Suit::Dots:
      drawDots(screen, in, r, fg, bg);
      break;
    case Suit::Bamboo:
      drawBamboo(screen, in, r, fg, bg);
      break;
    case Suit::Characters:
      drawCharacters(screen, in, r, fg);
      break;
    case Suit::Wind:
      drawWind(screen, in, r, fg, bg);
      break;
    case Suit::Dragon:
      drawDragon(screen, in, r, fg);
      break;
    case Suit::Flower:
      drawFlower(screen, in, r, fg, bg);
      break;
    case Suit::Season:
      drawSeason(screen, in, r, fg, bg);
      break;
  }
}

}  // namespace mahjongui
