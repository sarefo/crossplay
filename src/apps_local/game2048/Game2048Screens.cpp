#include "Game2048Screens.h"

#include <cstdio>

namespace game2048ui {

namespace {

using namespace game2048;

constexpr int16_t kSideMargin = 16;
constexpr int16_t kBottomMargin = 16;

// Header band chip styles (matching Solitaire / Mahjong knocked-out language).
fui::StyleSet headerFilledStyles() {
  fui::StyleSet styles;
  styles.explicitlySet = true;
  styles.normal.background = fui::Paint::solid(fui::Color::White);
  styles.normal.foreground = fui::Paint::solid(fui::Color::Black);
  styles.selected = styles.normal;
  styles.disabled = styles.normal;
  return styles;
}

fui::StyleSet headerOutlinedStyles() {
  fui::StyleSet styles;
  styles.explicitlySet = true;
  styles.normal.background = fui::Paint::none();
  styles.normal.foreground = fui::Paint::solid(fui::Color::White);
  styles.normal.border = fui::Paint::solid(fui::Color::White);
  styles.normal.borderWidth = toybox::kHairline;
  styles.selected = styles.normal;
  styles.disabled = styles.normal;
  return styles;
}

// Draws a subtle 2px open chevron (< ^ v >) centred at (cx, cy), used as quiet
// compass edge indicators around the board with zero button-box clutter.
void drawEdgeChevron(fui::DrawTarget& target, const int16_t cx, const int16_t cy, const Dir dir) {
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const int16_t span = 5;

  if (dir == Dir::Left || dir == Dir::Right) {
    const int16_t tipX = (dir == Dir::Left) ? static_cast<int16_t>(cx - 3) : static_cast<int16_t>(cx + 3);
    const int16_t step = (dir == Dir::Left) ? 1 : -1;
    for (int16_t i = 0; i <= span; ++i) {
      const int16_t x = static_cast<int16_t>(tipX + i * step);
      target.fill(fui::makeRect(x, static_cast<int16_t>(cy - i), 2, 2), ink);
      target.fill(fui::makeRect(x, static_cast<int16_t>(cy + i), 2, 2), ink);
    }
  } else {
    const int16_t tipY = (dir == Dir::Up) ? static_cast<int16_t>(cy - 3) : static_cast<int16_t>(cy + 3);
    const int16_t step = (dir == Dir::Up) ? 1 : -1;
    for (int16_t i = 0; i <= span; ++i) {
      const int16_t y = static_cast<int16_t>(tipY + i * step);
      target.fill(fui::makeRect(static_cast<int16_t>(cx - i), y, 2, 2), ink);
      target.fill(fui::makeRect(static_cast<int16_t>(cx + i), y, 2, 2), ink);
    }
  }
}

// Draws delicate 1px L-shaped corner brackets for an empty cell on pure white
// paper -- zero dither fill so vacated tiles never ghost into grey noise.
void drawEmptyWell(fui::DrawTarget& target, const fui::Rect& cell, const int16_t arm) {
  const fui::Paint ink = fui::Paint::solid(fui::Color::Black);
  const int16_t l = cell.x;
  const int16_t t = cell.y;
  const int16_t r = static_cast<int16_t>(cell.x + cell.width - 1);
  const int16_t b = static_cast<int16_t>(cell.y + cell.height - 1);
  // Top-left
  target.fill(fui::makeRect(l, t, arm, 1), ink);
  target.fill(fui::makeRect(l, t, 1, arm), ink);
  // Top-right
  target.fill(fui::makeRect(static_cast<int16_t>(r - arm + 1), t, arm, 1), ink);
  target.fill(fui::makeRect(r, t, 1, arm), ink);
  // Bottom-left
  target.fill(fui::makeRect(l, b, arm, 1), ink);
  target.fill(fui::makeRect(l, static_cast<int16_t>(b - arm + 1), 1, arm), ink);
  // Bottom-right
  target.fill(fui::makeRect(static_cast<int16_t>(r - arm + 1), b, arm, 1), ink);
  target.fill(fui::makeRect(r, static_cast<int16_t>(b - arm + 1), 1, arm), ink);
}

void drawCornerDots(fui::DrawTarget& target, const fui::Rect& r, const int16_t inset, const int16_t sz,
                    const fui::Paint& paint) {
  target.fill(fui::makeRect(static_cast<int16_t>(r.x + inset), static_cast<int16_t>(r.y + inset), sz, sz), paint);
  target.fill(fui::makeRect(static_cast<int16_t>(r.x + r.width - inset - sz), static_cast<int16_t>(r.y + inset), sz, sz),
              paint);
  target.fill(fui::makeRect(static_cast<int16_t>(r.x + inset), static_cast<int16_t>(r.y + r.height - inset - sz), sz, sz),
              paint);
  target.fill(fui::makeRect(static_cast<int16_t>(r.x + r.width - inset - sz),
                            static_cast<int16_t>(r.y + r.height - inset - sz), sz, sz),
              paint);
}

// Renders one 2048 tile inside `cell` using a low-ghosting 1-bit visual ladder:
//   empty      : pure white well with delicate corner brackets (zero dither)
//   2..64      : white face with escalating borders & scale (keeps moving tiles
//                light in ink so fast partial refreshes stay crisp)
//   128..2048+ : solid black face with knocked-out white numerals and escalating
//                white inner frames + corner studs at trophy tiers.
void drawTile(fui::DrawTarget& target, const fui::Rect& cell, const uint8_t exp, const bool isNew,
              const bool wasMerged) {
  const fui::Paint black = fui::Paint::solid(fui::Color::Black);
  const fui::Paint white = fui::Paint::solid(fui::Color::White);

  if (exp == 0) {
    drawEmptyWell(target, cell, 6);
    return;
  }

  // Subtle outer halo on tiles that just merged (sits cleanly inside the 8px gutter).
  if (wasMerged) {
    const fui::Rect halo = fui::makeRect(static_cast<int16_t>(cell.x - 2), static_cast<int16_t>(cell.y - 2),
                                         static_cast<int16_t>(cell.width + 4), static_cast<int16_t>(cell.height + 4));
    target.stroke(halo, black, 1, 6);
  }

  const bool inverted = (exp >= 7);  // 128 and above invert to solid black.
  if (!inverted) {
    target.fill(cell, white, 5);
    const int16_t bw = (exp == 1) ? 1 : (exp <= 3 ? 2 : (exp <= 5 ? 3 : 4));
    target.stroke(cell, black, bw, 5);
    if (exp == 3 || exp == 5) {
      // 8 & 32: crisp inner hairline distinguishes them from 4 & 16 at a glance.
      const fui::Rect inner = fui::makeRect(static_cast<int16_t>(cell.x + 5), static_cast<int16_t>(cell.y + 5),
                                            static_cast<int16_t>(cell.width - 10),
                                            static_cast<int16_t>(cell.height - 10));
      target.stroke(inner, black, 1, 3);
    } else if (exp == 6) {
      // 64: bold 4px border + subtle inner corner pips.
      drawCornerDots(target, cell, 8, 3, black);
    }
    if (isNew) {
      // Quiet top-right corner pip marks where the new 2 or 4 appeared.
      target.fill(fui::makeRect(static_cast<int16_t>(cell.x + cell.width - 11), static_cast<int16_t>(cell.y + 6), 5, 5),
                  black);
    }
  } else {
    target.fill(cell, black, 5);
    if (exp == 8) {
      // 256: crisp 1px white inner frame.
      const fui::Rect inner = fui::makeRect(static_cast<int16_t>(cell.x + 4), static_cast<int16_t>(cell.y + 4),
                                            static_cast<int16_t>(cell.width - 8),
                                            static_cast<int16_t>(cell.height - 8));
      target.stroke(inner, white, 1, 3);
    } else if (exp == 9) {
      // 512: 2px white inner frame.
      const fui::Rect inner = fui::makeRect(static_cast<int16_t>(cell.x + 4), static_cast<int16_t>(cell.y + 4),
                                            static_cast<int16_t>(cell.width - 8),
                                            static_cast<int16_t>(cell.height - 8));
      target.stroke(inner, white, 2, 3);
    } else if (exp == 10) {
      // 1024: 2px white inner frame + corner pips.
      const fui::Rect inner = fui::makeRect(static_cast<int16_t>(cell.x + 4), static_cast<int16_t>(cell.y + 4),
                                            static_cast<int16_t>(cell.width - 8),
                                            static_cast<int16_t>(cell.height - 8));
      target.stroke(inner, white, 2, 3);
      drawCornerDots(target, cell, 9, 3, white);
    } else if (exp >= kWinExp) {
      // 2048+: trophy tier with bold 3px white frame + corner studs.
      const fui::Rect inner = fui::makeRect(static_cast<int16_t>(cell.x + 4), static_cast<int16_t>(cell.y + 4),
                                            static_cast<int16_t>(cell.width - 8),
                                            static_cast<int16_t>(cell.height - 8));
      target.stroke(inner, white, 3, 3);
      drawCornerDots(target, cell, 10, 4, white);
    }
  }

  const uint32_t val = tileValue(exp);
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%lu", static_cast<unsigned long>(val));

  fui::TextStyle ts;
  ts.align = fui::TextAlign::Center;
  ts.color = inverted ? fui::Color::White : fui::Color::Black;

  // Keep 2 & 4 sleeker (kUiFont) to minimize fast-refresh ink ghosting;
  // step up to bold kDisplayFont for 8..512, then kUiFont/kTileFont for 4+ digits.
  toybox::CutMetrics cut = toybox::kDisplayCut;
  if (val <= 4u) {
    ts.font = toybox::kUiFont;
    cut = toybox::kUiCut;
  } else if (val < 100u) {
    ts.font = toybox::kDisplayFont;
    cut = toybox::kDisplayCut;
  } else if (val < 1000u && cell.width >= 96) {
    ts.font = toybox::kDisplayFont;
    cut = toybox::kDisplayCut;
  } else if (val < 10000u) {
    ts.font = toybox::kUiFont;
    cut = toybox::kUiCut;
  } else {
    ts.font = toybox::kTileFont;
    cut = toybox::kTileCut;
  }

  target.text(toybox::inkCentred(cell, cut), buf, ts);
}

void drawMetricCard(fui::DrawTarget& target, const fui::Rect& box, const char* label, const char* badge,
                    const uint32_t value, const bool highlight) {
  const fui::Paint black = fui::Paint::solid(fui::Color::Black);
  const fui::Paint white = fui::Paint::solid(fui::Color::White);

  target.fill(box, highlight ? black : white, 6);
  target.stroke(box, black, highlight ? 2 : toybox::kHairline, 6);

  const fui::Color fg = highlight ? fui::Color::White : fui::Color::Black;

  fui::TextStyle lbl;
  lbl.font = toybox::kTileFont;
  lbl.align = fui::TextAlign::Left;
  lbl.color = fg;
  const fui::Rect topRow =
      fui::makeRect(static_cast<int16_t>(box.x + 10), static_cast<int16_t>(box.y + 4),
                    static_cast<int16_t>(box.width - 20), 20);
  target.text(toybox::inkCentred(topRow, toybox::kTileCut), label, lbl);

  if (badge != nullptr && badge[0] != '\0') {
    fui::TextStyle bdg = lbl;
    bdg.align = fui::TextAlign::Right;
    target.text(toybox::inkCentred(topRow, toybox::kTileCut), badge, bdg);
  }

  char valBuf[16];
  std::snprintf(valBuf, sizeof(valBuf), "%lu", static_cast<unsigned long>(value));
  fui::TextStyle num;
  num.font = toybox::kUiFont;
  num.align = fui::TextAlign::Left;
  num.color = fg;
  const fui::Rect valRow =
      fui::makeRect(static_cast<int16_t>(box.x + 10), static_cast<int16_t>(box.y + 24),
                    static_cast<int16_t>(box.width - 20), static_cast<int16_t>(box.height - 28));
  target.text(toybox::inkCentred(valRow, toybox::kUiCut), valBuf, num);
}

void drawModalCard(toybox::Screen& screen, const fui::Rect& area, const char* title, const char* subtitle,
                   const char* leftLabel, const ButtonId leftId, const bool leftFilled, const char* rightLabel,
                   const ButtonId rightId, const bool rightFilled) {
  auto& target = screen.target();
  const fui::Paint black = fui::Paint::solid(fui::Color::Black);
  const fui::Paint white = fui::Paint::solid(fui::Color::White);

  const int16_t cardW = static_cast<int16_t>(area.width - 20 > 432 ? 432 : area.width - 20);
  const int16_t cardH = 196;
  const int16_t cardX = static_cast<int16_t>(area.x + (area.width - cardW) / 2);
  const int16_t cardY = static_cast<int16_t>(area.y + (area.height - cardH) / 2);
  const fui::Rect card = fui::makeRect(cardX, cardY, cardW, cardH);

  // Drop shadow + crisp white modal frame.
  target.fill(fui::makeRect(static_cast<int16_t>(cardX + 5), static_cast<int16_t>(cardY + 5), cardW, cardH), black, 8);
  target.fill(card, white, 8);
  target.stroke(card, black, 3, 8);

  fui::TextStyle titleStyle;
  titleStyle.font = toybox::kDisplayFont;
  titleStyle.align = fui::TextAlign::Center;
  target.text(toybox::inkCentred(fui::makeRect(static_cast<int16_t>(cardX + 12), static_cast<int16_t>(cardY + 18),
                                               static_cast<int16_t>(cardW - 24), 48),
                                 toybox::kDisplayCut),
              title, titleStyle);

  fui::TextStyle subStyle;
  subStyle.font = toybox::kUiFont;
  subStyle.align = fui::TextAlign::Center;
  target.text(toybox::inkCentred(fui::makeRect(static_cast<int16_t>(cardX + 12), static_cast<int16_t>(cardY + 74),
                                               static_cast<int16_t>(cardW - 24), 32),
                                 toybox::kUiCut),
              subtitle, subStyle);

  const int16_t pad = 14;
  const int16_t gap = 12;
  const int16_t btnY = static_cast<int16_t>(cardY + cardH - pad - toybox::kPillHeight);

  if (leftLabel != nullptr && leftLabel[0] != '\0') {
    const int16_t btnW = static_cast<int16_t>((cardW - pad * 2 - gap) / 2);
    fui::ButtonProps b1;
    b1.label = leftLabel;
    b1.action = ActionButton;
    b1.value = leftId;
    if (!leftFilled) {
      b1.styles = toybox::rowStyles();
    } else {
      b1.borderEdges = fui::EdgesNone;
    }
    screen.button(b1, fui::makeRect(static_cast<int16_t>(cardX + pad), btnY, btnW, toybox::kPillHeight));

    fui::ButtonProps b2;
    b2.label = rightLabel;
    b2.action = ActionButton;
    b2.value = rightId;
    if (!rightFilled) {
      b2.styles = toybox::rowStyles();
    } else {
      b2.borderEdges = fui::EdgesNone;
    }
    screen.button(b2,
                  fui::makeRect(static_cast<int16_t>(cardX + pad + btnW + gap), btnY, btnW, toybox::kPillHeight));
  } else {
    const int16_t btnW = static_cast<int16_t>(cardW - pad * 2);
    fui::ButtonProps b;
    b.label = rightLabel;
    b.action = ActionButton;
    b.value = rightId;
    b.borderEdges = fui::EdgesNone;
    screen.button(b, fui::makeRect(static_cast<int16_t>(cardX + pad), btnY, btnW, toybox::kPillHeight));
  }
}

void drawMiniPreview(fui::DrawTarget& target, const fui::Rect& box, const Game* game) {
  const fui::Paint black = fui::Paint::solid(fui::Color::Black);
  const fui::Paint white = fui::Paint::solid(fui::Color::White);

  target.fill(box, white, 8);
  target.stroke(box, black, 3, 8);

  static constexpr uint8_t kSampleCells[kCellCount] = {
      1, 2, 3, 4,  // 2, 4, 8, 16
      2, 5, 6, 3,  // 4, 32, 64, 8
      1, 7, 8, 5,  // 2, 128, 256, 32
      0, 9, 10, 11 // ., 512, 1024, 2048
  };

  const int16_t pad = 10;
  const int16_t gap = 6;
  const int16_t side = static_cast<int16_t>((box.width - pad * 2 - gap * (kGridSize - 1)) / kGridSize);
  const int16_t used = static_cast<int16_t>(side * kGridSize + gap * (kGridSize - 1));
  const int16_t ox = static_cast<int16_t>(box.x + (box.width - used) / 2);
  const int16_t oy = static_cast<int16_t>(box.y + (box.height - used) / 2);

  for (int r = 0; r < kGridSize; ++r) {
    for (int c = 0; c < kGridSize; ++c) {
      const int idx = r * kGridSize + c;
      const uint8_t exp = (game != nullptr && game->hasActiveBoard()) ? game->cell(idx) : kSampleCells[idx];
      const fui::Rect cell = fui::makeRect(static_cast<int16_t>(ox + c * (side + gap)),
                                           static_cast<int16_t>(oy + r * (side + gap)), side, side);
      if (exp == 0) {
        drawEmptyWell(target, cell, 4);
      } else if (exp < 7) {
        target.fill(cell, white, 3);
        target.stroke(cell, black, exp <= 2 ? 1 : 2, 3);
      } else {
        target.fill(cell, black, 3);
        if (exp >= 9) {
          target.stroke(fui::makeRect(static_cast<int16_t>(cell.x + 3), static_cast<int16_t>(cell.y + 3),
                                      static_cast<int16_t>(cell.width - 6), static_cast<int16_t>(cell.height - 6)),
                        white, 1, 2);
        }
      }

      if (exp > 0) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%lu", static_cast<unsigned long>(tileValue(exp)));
        fui::TextStyle ts;
        ts.font = toybox::kTileFont;
        ts.align = fui::TextAlign::Center;
        ts.color = exp >= 7 ? fui::Color::White : fui::Color::Black;
        target.text(toybox::inkCentred(cell, toybox::kTileCut), buf, ts);
      }
    }
  }
}

}  // namespace

void buildBoard(toybox::Screen& screen, const BoardModel& model, BoardLayout& layout) {
  layout = BoardLayout{};
  if (model.game == nullptr) return;
  const Game& game = *model.game;
  auto& target = screen.target();
  const fui::Rect band = screen.device().screen();

  fui::HeaderProps header;
  header.title = "2048";
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);

  // Header controls knocked out of the black band (108px clears MENU & UNDO in toybox_20).
  const fui::Rect hdr = toybox::headerBandRect(screen);
  const int16_t btnH = 44;
  const int16_t btnY = toybox::bandCenterY(screen, btnH);
  const int16_t btnW = 108;
  const int16_t btnGap = 10;
  const int16_t menuX = static_cast<int16_t>(band.width - kSideMargin - btnW);
  const int16_t undoX = static_cast<int16_t>(menuX - btnGap - btnW);

  const bool modalOpen = model.showWinModal || model.showOverModal;

  fui::ButtonProps undoBtn;
  undoBtn.label = "UNDO";
  undoBtn.action = ActionButton;
  undoBtn.value = ButtonUndo;
  undoBtn.enabled = game.canUndo() && !modalOpen;
  undoBtn.styles = (game.canUndo() && !modalOpen) ? headerFilledStyles() : headerOutlinedStyles();
  undoBtn.borderEdges = (game.canUndo() && !modalOpen) ? fui::EdgesNone : fui::EdgesAll;
  screen.button(undoBtn, fui::makeRect(undoX, btnY, btnW, btnH));

  fui::ButtonProps menuBtn;
  menuBtn.label = "MENU";
  menuBtn.action = ActionButton;
  menuBtn.value = ButtonMenu;
  menuBtn.styles = headerOutlinedStyles();
  menuBtn.borderEdges = fui::EdgesAll;
  screen.button(menuBtn, fui::makeRect(menuX, btnY, btnW, btnH));

  // Layout arithmetic below the chrome band.
  // Leave clean 28px side margins for subtle edge chevrons and centre the 4x4
  // board generously in the open canvas below the score strip.
  const int16_t contentTop = static_cast<int16_t>(toybox::chromeBelow(hdr.height) + 14);
  const int16_t cardH = 62;
  const int16_t edgeBand = 32;  // Breathing room above & below the board for edge chevrons.
  const int16_t hintH = 26;
  const int16_t playTop = static_cast<int16_t>(contentTop + cardH + 6);
  const int16_t maxBoardW = static_cast<int16_t>(band.width - 56);
  const int16_t maxBoardH = static_cast<int16_t>(band.height - playTop - edgeBand * 2 - hintH - kBottomMargin);
  int16_t boardSide = maxBoardW < maxBoardH ? maxBoardW : maxBoardH;
  if (boardSide < 240) boardSide = 240;
  const int16_t boardX = static_cast<int16_t>((band.width - boardSide) / 2);

  // Score & Best metric cards aligned cleanly with the board edges.
  const int16_t cardGap = 12;
  const int16_t cardW = static_cast<int16_t>((boardSide - cardGap) / 2);
  char gainBuf[20] = {};
  if (game.lastGain() > 0u) {
    std::snprintf(gainBuf, sizeof(gainBuf), "+%lu", static_cast<unsigned long>(game.lastGain()));
  }
  const bool newRecord = game.score() > 0u && game.score() == game.bestScore();
  drawMetricCard(target, fui::makeRect(boardX, contentTop, cardW, cardH), "SCORE", gainBuf, game.score(), false);
  drawMetricCard(target,
                 fui::makeRect(static_cast<int16_t>(boardX + cardW + cardGap), contentTop,
                               static_cast<int16_t>(boardSide - cardW - cardGap), cardH),
                 "BEST", newRecord ? "NEW" : "", game.bestScore(), newRecord);

  // Centre the 4x4 board vertically in the play area between the score strip and footer hint.
  const int16_t hintY = static_cast<int16_t>(band.height - kBottomMargin - hintH);
  const int16_t availCenterH = static_cast<int16_t>(hintY - playTop);
  const int16_t boardY = static_cast<int16_t>(playTop + (availCenterH - boardSide) / 2);
  layout.boardRect = fui::makeRect(boardX, boardY, boardSide, boardSide);
  layout.playArea = fui::makeRect(0, playTop, band.width, static_cast<int16_t>(band.height - playTop));

  const fui::Paint black = fui::Paint::solid(fui::Color::Black);
  const fui::Paint white = fui::Paint::solid(fui::Color::White);
  target.fill(layout.boardRect, white, 8);
  target.stroke(layout.boardRect, black, 3, 8);

  const int16_t innerPad = 8;
  const int16_t cellGap = 8;
  const int16_t tileSize = static_cast<int16_t>((boardSide - innerPad * 2 - cellGap * (kGridSize - 1)) / kGridSize);
  layout.tileSize = tileSize;
  const int16_t gridSpan = static_cast<int16_t>(tileSize * kGridSize + cellGap * (kGridSize - 1));
  const int16_t gx = static_cast<int16_t>(boardX + (boardSide - gridSpan) / 2);
  const int16_t gy = static_cast<int16_t>(boardY + (boardSide - gridSpan) / 2);

  for (int r = 0; r < kGridSize; ++r) {
    for (int c = 0; c < kGridSize; ++c) {
      const int idx = r * kGridSize + c;
      const fui::Rect cell = fui::makeRect(static_cast<int16_t>(gx + c * (tileSize + cellGap)),
                                           static_cast<int16_t>(gy + r * (tileSize + cellGap)), tileSize, tileSize);
      layout.cellRect[idx] = cell;
      drawTile(target, cell, game.cell(idx), idx == game.spawnedIndex(), game.wasMerged(idx));
    }
  }

  // Four quiet compass chevrons tucked outside the board edges (no button boxes).
  if (!modalOpen) {
    const int16_t bcx = static_cast<int16_t>(boardX + boardSide / 2);
    const int16_t bcy = static_cast<int16_t>(boardY + boardSide / 2);
    drawEdgeChevron(target, bcx, static_cast<int16_t>(boardY - 16), Dir::Up);
    drawEdgeChevron(target, bcx, static_cast<int16_t>(layout.boardRect.bottom() + 16), Dir::Down);
    drawEdgeChevron(target, static_cast<int16_t>(boardX - 14), bcy, Dir::Left);
    drawEdgeChevron(target, static_cast<int16_t>(layout.boardRect.right() + 14), bcy, Dir::Right);
  }

  fui::TextStyle hint;
  hint.font = toybox::kTileFont;
  hint.align = fui::TextAlign::Center;
  target.text(toybox::inkCentred(
                  fui::makeRect(kSideMargin, hintY, static_cast<int16_t>(band.width - kSideMargin * 2), 20),
                  toybox::kTileCut),
              "SWIPE OR TAP ANY SIDE", hint);

  // Modal overlays (drawn over the board so the final position remains visible).
  if (model.showWinModal) {
    char sub[64];
    std::snprintf(sub, sizeof(sub), "SCORE %lu - %u MOVES", static_cast<unsigned long>(game.score()),
                  static_cast<unsigned>(game.moveCount()));
    drawModalCard(screen, layout.boardRect, "2048!", sub, "CONTINUE", ButtonContinue, true, "NEW GAME", ButtonNew,
                  false);
  } else if (model.showOverModal) {
    char sub[64];
    if (newRecord) {
      std::snprintf(sub, sizeof(sub), "NEW BEST - %lu", static_cast<unsigned long>(game.score()));
    } else {
      std::snprintf(sub, sizeof(sub), "SCORE %lu - BEST %lu", static_cast<unsigned long>(game.score()),
                    static_cast<unsigned long>(game.bestScore()));
    }
    drawModalCard(screen, layout.boardRect, "NO MOVES", sub, game.canUndo() ? "UNDO" : "", ButtonUndo, false,
                  "NEW GAME", ButtonNew, true);
  }
}

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  auto& target = screen.target();
  const fui::Rect band = screen.device().screen();

  fui::HeaderProps header;
  header.title = "2048";
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);

  const fui::Rect hdr = toybox::headerBandRect(screen);
  const int16_t top = static_cast<int16_t>(toybox::chromeBelow(hdr.height) + 24);
  const int16_t usable = static_cast<int16_t>(band.width - kSideMargin * 2);

  fui::TextStyle hero;
  hero.font = toybox::kDisplayFont;
  hero.align = fui::TextAlign::Center;
  target.text(toybox::inkCentred(fui::makeRect(kSideMargin, top, usable, 48), toybox::kDisplayCut),
              model.hasResume ? "BOARD IN PLAY" : "SLIDE & MERGE", hero);

  char subLine[80];
  if (model.hasResume && model.game != nullptr) {
    std::snprintf(subLine, sizeof(subLine), "SCORE %lu - TOP TILE %lu",
                  static_cast<unsigned long>(model.game->score()), static_cast<unsigned long>(model.game->maxTile()));
  } else {
    std::snprintf(subLine, sizeof(subLine), "MERGE MATCHING TILES TO 2048");
  }
  fui::TextStyle sub;
  sub.font = toybox::kUiFont;
  sub.align = fui::TextAlign::Center;
  target.text(toybox::inkCentred(fui::makeRect(kSideMargin, static_cast<int16_t>(top + 54), usable, 30),
                                 toybox::kUiCut),
              subLine, sub);

  // Bottom action row.
  const int16_t rowY = static_cast<int16_t>(band.height - kBottomMargin - toybox::kPillHeight);

  // Stats line right above the action buttons.
  char statsLine[96];
  if (model.played == 0 && model.bestScore == 0u) {
    std::snprintf(statsLine, sizeof(statsLine), "SWIPE OR TAP ANY SIDE TO SLIDE");
  } else if (model.wins2048 > 0) {
    std::snprintf(statsLine, sizeof(statsLine), "BEST %lu - TOP %lu - %d WINS",
                  static_cast<unsigned long>(model.bestScore), static_cast<unsigned long>(model.bestTile),
                  model.wins2048);
  } else {
    std::snprintf(statsLine, sizeof(statsLine), "BEST %lu - TOP TILE %lu - %d GAMES",
                  static_cast<unsigned long>(model.bestScore), static_cast<unsigned long>(model.bestTile),
                  model.played);
  }
  const int16_t statsY = static_cast<int16_t>(rowY - 40);
  fui::TextStyle statsStyle;
  statsStyle.font = toybox::kTileFont;
  statsStyle.align = fui::TextAlign::Center;
  target.text(toybox::inkCentred(fui::makeRect(kSideMargin, statsY, usable, 24), toybox::kTileCut), statsLine,
              statsStyle);

  // Centered square board preview in the open space between subtitle and stats.
  const int16_t prevTop = static_cast<int16_t>(top + 100);
  const int16_t prevAvailH = static_cast<int16_t>(statsY - prevTop - 16);
  const int16_t prevMaxW = static_cast<int16_t>(usable - 48);
  int16_t prevSide = prevAvailH < prevMaxW ? prevAvailH : prevMaxW;
  if (prevSide > 320) prevSide = 320;
  if (prevSide >= 160) {
    const int16_t px = static_cast<int16_t>((band.width - prevSide) / 2);
    const int16_t py = static_cast<int16_t>(prevTop + (prevAvailH - prevSide) / 2);
    drawMiniPreview(target, fui::makeRect(px, py, prevSide, prevSide), model.hasResume ? model.game : nullptr);
  }

  // Action buttons sized so no label truncates in toybox_20 at 480px width.
  const int16_t gap = toybox::kGutter;
  if (model.hasResume) {
    const int16_t resumeW = static_cast<int16_t>((usable - gap * 2) * 36 / 100);
    const int16_t remW = static_cast<int16_t>((usable - gap * 2 - resumeW) / 2);

    fui::ButtonProps resume;
    resume.label = "RESUME";
    resume.action = ActionButton;
    resume.value = ButtonResume;
    resume.borderEdges = fui::EdgesNone;
    screen.button(resume, fui::makeRect(kSideMargin, rowY, resumeW, toybox::kPillHeight));

    fui::ButtonProps fresh;
    fresh.label = "NEW";
    fresh.action = ActionButton;
    fresh.value = ButtonNew;
    fresh.styles = toybox::rowStyles();
    screen.button(fresh, fui::makeRect(static_cast<int16_t>(kSideMargin + resumeW + gap), rowY, remW,
                                       toybox::kPillHeight));

    fui::ButtonProps rules;
    rules.label = "RULES";
    rules.action = ActionButton;
    rules.value = ButtonRules;
    rules.styles = toybox::rowStyles();
    screen.button(rules,
                  fui::makeRect(static_cast<int16_t>(kSideMargin + resumeW + gap + remW + gap), rowY,
                                static_cast<int16_t>(usable - resumeW - remW - gap * 2), toybox::kPillHeight));
  } else {
    const int16_t btnW = static_cast<int16_t>((usable - gap) / 2);
    fui::ButtonProps play;
    play.label = "PLAY";
    play.action = ActionButton;
    play.value = ButtonNew;
    play.borderEdges = fui::EdgesNone;
    screen.button(play, fui::makeRect(kSideMargin, rowY, btnW, toybox::kPillHeight));

    fui::ButtonProps rules;
    rules.label = "RULES";
    rules.action = ActionButton;
    rules.value = ButtonRules;
    rules.styles = toybox::rowStyles();
    screen.button(rules,
                  fui::makeRect(static_cast<int16_t>(kSideMargin + btnW + gap), rowY,
                                static_cast<int16_t>(usable - btnW - gap), toybox::kPillHeight));
  }
}

void buildRules(toybox::Screen& screen) {
  auto& target = screen.target();
  const fui::Rect band = screen.device().screen();

  fui::HeaderProps header;
  header.title = "2048";
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);

  const fui::Rect hdr = toybox::headerBandRect(screen);
  const int16_t left = kSideMargin;
  const int16_t usable = static_cast<int16_t>(band.width - kSideMargin * 2);
  int16_t y = static_cast<int16_t>(toybox::chromeBelow(hdr.height) + 24);

  fui::TextStyle h1;
  h1.font = toybox::kDisplayFont;
  h1.align = fui::TextAlign::Left;
  target.text(toybox::inkCentred(fui::makeRect(left, y, usable, 44), toybox::kDisplayCut), "HOW TO PLAY", h1);
  y = static_cast<int16_t>(y + 56);

  static const char* kLines[] = {
      "1. SWIPE ANYWHERE ON THE BOARD",
      "   OR TAP ANY OF THE FOUR SIDES",
      "   TO SLIDE ALL TILES THAT WAY.",
      "",
      "2. MATCHING TILES THAT COLLIDE",
      "   MERGE INTO ONE DOUBLE TILE.",
      "   EACH TILE MERGES ONCE PER MOVE.",
      "",
      "3. A NEW 2 OR 4 APPEARS AFTER",
      "   EVERY MOVE, MARKED BY A CORNER",
      "   DOT. MERGED TILES SHOW A RING.",
      "",
      "4. REACH THE 2048 TILE TO WIN,",
      "   THEN KEEP GOING FOR A HIGHER",
      "   SCORE. UP TO 20 UNDOS SAVED.",
  };

  fui::TextStyle body;
  body.font = toybox::kTileFont;
  body.align = fui::TextAlign::Left;
  const int16_t step = 28;
  for (const char* line : kLines) {
    if (line[0] != '\0') {
      target.text(toybox::inkCentred(fui::makeRect(left, y, usable, 24), toybox::kTileCut), line, body);
      y = static_cast<int16_t>(y + step);
    } else {
      y = static_cast<int16_t>(y + 12);
    }
  }

  const int16_t btnW = 160;
  const int16_t btnX = static_cast<int16_t>((band.width - btnW) / 2);
  const int16_t btnY = static_cast<int16_t>(band.height - kBottomMargin - toybox::kPillHeight);
  fui::ButtonProps done;
  done.label = "DONE";
  done.action = ActionButton;
  done.value = ButtonDone;
  done.borderEdges = fui::EdgesNone;
  screen.button(done, fui::makeRect(btnX, btnY, btnW, toybox::kPillHeight));
}

}  // namespace game2048ui
