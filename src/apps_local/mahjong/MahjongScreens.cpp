#include "MahjongScreens.h"

#include <cstdio>

#include "MahjongTiles.h"

namespace mahjongui {

namespace {

using namespace mahjong;

constexpr int kSideMargin = toybox::kMargin;
constexpr int kBottomMargin = toybox::kMargin;

// Header band chip styles (same knocked-out / outlined vocabulary as Solitaire).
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

bool rectContains(const fui::Rect& r, const int tx, const int ty, const int pad) {
  return tx >= r.x - pad && tx < r.x + r.width + pad && ty >= r.y - pad && ty < r.y + r.height + pad;
}

// Draws a miniature 3D stack preview of `layoutId` inside `box` (used on Menu).
void drawLayoutPreview(toybox::Screen& screen, const fui::Rect& box, const LayoutId layoutId) {
  auto& t = screen.target();
  const fui::Paint black = fui::Paint::solid(fui::Color::Black);
  const fui::Paint white = fui::Paint::solid(fui::Color::White);

  Slot slots[kMaxTiles];
  const int count = fillLayoutSlots(layoutId, slots, kMaxTiles);
  const LayoutInfo info = layoutInfo(layoutId);

  const int16_t stepZ = 2;
  const int16_t stackPad = static_cast<int16_t>((info.layers - 1) * stepZ + 2);
  const int16_t availW = static_cast<int16_t>(box.width - stackPad - 8);
  const int16_t availH = static_cast<int16_t>(box.height - stackPad - 8);
  if (availW <= 16 || availH <= 16) return;

  int16_t tileW = static_cast<int16_t>((availW * 2) / info.spanX);
  int16_t tileH = static_cast<int16_t>((availH * 2) / info.spanY);
  // Keep miniature tiles close to Mahjong proportion.
  if (tileW > (tileH * 95) / 100) tileW = static_cast<int16_t>((tileH * 95) / 100);
  if (tileH > (tileW * 120) / 100) tileH = static_cast<int16_t>((tileW * 120) / 100);
  if (tileW < 8) tileW = 8;
  if (tileH < 10) tileH = 10;

  const int16_t totalW = static_cast<int16_t>((info.spanX * tileW) / 2 + stackPad);
  const int16_t totalH = static_cast<int16_t>((info.spanY * tileH) / 2 + stackPad);
  const int16_t originX = static_cast<int16_t>(box.x + (box.width - totalW) / 2 + (info.layers - 1) * stepZ);
  const int16_t originY = static_cast<int16_t>(box.y + (box.height - totalH) / 2 + (info.layers - 1) * stepZ);

  // Insertion-sort slots back-to-front (z, y, x).
  uint8_t order[kMaxTiles];
  for (int i = 0; i < count; ++i) order[i] = static_cast<uint8_t>(i);
  for (int i = 1; i < count; ++i) {
    const uint8_t key = order[i];
    const Slot& ks = slots[key];
    int j = i - 1;
    while (j >= 0) {
      const Slot& js = slots[order[j]];
      const bool after = (js.z > ks.z) || (js.z == ks.z && js.y > ks.y) ||
                         (js.z == ks.z && js.y == ks.y && js.x > ks.x);
      if (!after) break;
      order[j + 1] = order[j];
      j--;
    }
    order[j + 1] = key;
  }

  for (int i = 0; i < count; ++i) {
    const Slot& s = slots[order[i]];
    const int16_t fx = static_cast<int16_t>(originX + (s.x * tileW) / 2 - s.z * stepZ);
    const int16_t fy = static_cast<int16_t>(originY + (s.y * tileH) / 2 - s.z * stepZ);
    t.fill(fui::makeRect(static_cast<int16_t>(fx + 2), static_cast<int16_t>(fy + 2), tileW, tileH), black);
    t.fill(fui::makeRect(fx, fy, tileW, tileH), white);
    t.stroke(fui::makeRect(fx, fy, tileW, tileH), black, 1);
  }
}

}  // namespace

int Layout::tileAt(const Game& game, const int tx, const int ty) const {
  // Pass 1: exact face rect hit, front-to-back (highest layer first).
  for (int i = count - 1; i >= 0; --i) {
    const int idx = order[i];
    if (!game.isPresent(idx)) continue;
    if (rectContains(face[idx], tx, ty, 0)) return idx;
  }
  // Pass 2: small 4px forgiveness around free tiles (covers 3D bevel taps).
  for (int i = count - 1; i >= 0; --i) {
    const int idx = order[i];
    if (!game.isPresent(idx) || !game.isFree(idx)) continue;
    if (rectContains(face[idx], tx, ty, 4)) return idx;
  }
  return -1;
}

void buildMenu(toybox::Screen& screen, const MenuModel& model) {
  auto& target = screen.target();
  const fui::Rect band = screen.device().screen();

  fui::HeaderProps header;
  header.title = "MAHJONG";
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);

  const int16_t left = kSideMargin;
  const int16_t top = static_cast<int16_t>(toybox::chromeBelow(kHeaderBand) + 26);
  const int16_t colW = static_cast<int16_t>((band.width * 52) / 100);

  fui::TextStyle hero;
  hero.font = toybox::kDisplayFont;
  hero.align = fui::TextAlign::Left;
  target.text(toybox::inkCentred(fui::makeRect(left, top, colW, 56), toybox::kDisplayCut),
              model.hasSave ? "STACK IN PLAY" : "FRESH STACK", hero);

  const LayoutInfo activeInfo = layoutInfo(model.hasSave ? model.savedLayout : model.preferredLayout);
  char stateLine[80];
  if (model.hasSave) {
    std::snprintf(stateLine, sizeof(stateLine), "%s - %d LEFT", activeInfo.name, model.savedRemaining);
  } else {
    std::snprintf(stateLine, sizeof(stateLine), "%s - %d TILES", activeInfo.name, activeInfo.tileCount);
  }
  fui::TextStyle sub;
  sub.font = toybox::kUiFont;
  sub.align = fui::TextAlign::Left;
  target.text(toybox::inkCentred(fui::makeRect(left, static_cast<int16_t>(top + 64), colW, 28), toybox::kUiCut),
              stateLine, sub);

  char statsLine[96];
  if (model.played == 0) {
    std::snprintf(statsLine, sizeof(statsLine), "EVERY DEAL IS GUARANTEED SOLVABLE");
  } else {
    std::snprintf(statsLine, sizeof(statsLine), "%d PLAYED, %d CLEARED, %d IN A ROW", model.played, model.wins,
                  model.streak);
  }
  fui::TextStyle statsStyle;
  statsStyle.font = toybox::kTileFont;
  statsStyle.align = fui::TextAlign::Left;
  target.text(fui::makeRect(left, static_cast<int16_t>(top + 106), colW, 24), statsLine, statsStyle);

  // Right column: miniature 3D stack preview of the active layout.
  const int16_t prevX = static_cast<int16_t>(left + colW + 12);
  const int16_t prevW = static_cast<int16_t>(band.width - prevX - kSideMargin);
  const int16_t rowY = static_cast<int16_t>(band.height - kBottomMargin - toybox::kPillHeight);
  const int16_t prevH = static_cast<int16_t>(rowY - top - 34);
  if (prevW >= 120 && prevH >= 100) {
    const fui::Rect prevBox = fui::makeRect(prevX, top, prevW, prevH);
    target.stroke(prevBox, fui::Paint::solid(fui::Color::Black), toybox::kHairline, 6);
    drawLayoutPreview(screen, prevBox, activeInfo.id);

    fui::TextStyle cap;
    cap.font = toybox::kTileFont;
    cap.align = fui::TextAlign::Center;
    target.text(fui::makeRect(prevX, static_cast<int16_t>(prevBox.bottom() + 6), prevW, 22), activeInfo.name, cap);
  }

  // Bottom action row.
  const int16_t usable = static_cast<int16_t>(band.width - kSideMargin * 2);
  const int16_t gap = toybox::kGutter;
  const int slots = model.hasSave ? 4 : 3;
  const int16_t btnW = static_cast<int16_t>((usable - gap * (slots - 1)) / slots);
  int slot = 0;

  if (model.hasSave) {
    fui::ButtonProps resume;
    resume.label = "RESUME";
    resume.action = ActionButton;
    resume.value = ButtonResume;
    resume.borderEdges = fui::EdgesNone;
    screen.button(resume, fui::makeRect(static_cast<int16_t>(kSideMargin + slot * (btnW + gap)), rowY, btnW,
                                        toybox::kPillHeight));
    slot++;
  }

  fui::ButtonProps play;
  play.label = model.hasSave ? "NEW" : "PLAY";
  play.action = ActionButton;
  play.value = ButtonNew;
  play.styles = model.hasSave ? toybox::rowStyles() : fui::StyleSet{};
  play.borderEdges = model.hasSave ? fui::EdgesAll : fui::EdgesNone;
  screen.button(
      play, fui::makeRect(static_cast<int16_t>(kSideMargin + slot * (btnW + gap)), rowY, btnW, toybox::kPillHeight));
  slot++;

  fui::ButtonProps settings;
  settings.label = "SETTINGS";
  settings.action = ActionButton;
  settings.value = ButtonSettings;
  settings.styles = toybox::rowStyles();
  screen.button(settings, fui::makeRect(static_cast<int16_t>(kSideMargin + slot * (btnW + gap)), rowY, btnW,
                                        toybox::kPillHeight));
  slot++;

  fui::ButtonProps rules;
  rules.label = "RULES";
  rules.action = ActionButton;
  rules.value = ButtonRules;
  rules.styles = toybox::rowStyles();
  screen.button(
      rules, fui::makeRect(static_cast<int16_t>(kSideMargin + slot * (btnW + gap)), rowY, btnW, toybox::kPillHeight));
}

void buildBoard(toybox::Screen& screen, const BoardModel& model, Layout& layout) {
  if (model.game == nullptr) return;
  const Game& game = *model.game;
  auto& target = screen.target();
  const fui::Rect band = screen.device().screen();

  fui::HeaderProps header;
  header.title = "MAHJONG";
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);

  // Standing header controls (knocked out of the solid black band).
  // 108px comfortably clears MENU (102px) and UNDO (95px) in toybox_20 with no truncation.
  const int16_t btnH = kBandButtonH;
  const int16_t btnY = static_cast<int16_t>((toybox::headerBandRect(screen).height - btnH) / 2);
  const int16_t btnW = 108;
  const int16_t btnGap = 10;
  const int16_t menuX = static_cast<int16_t>(band.width - kSideMargin - btnW);
  const int16_t hintX = static_cast<int16_t>(menuX - btnGap - btnW);
  const int16_t undoX = static_cast<int16_t>(hintX - btnGap - btnW);

  const int pairs = game.openPairCount();
  const bool stuck = game.stuck();

  fui::ButtonProps undo;
  undo.label = "UNDO";
  undo.action = ActionButton;
  undo.value = ButtonUndo;
  undo.enabled = game.canUndo();
  undo.styles = game.canUndo() ? headerFilledStyles() : headerOutlinedStyles();
  undo.borderEdges = fui::EdgesNone;
  screen.button(undo, fui::makeRect(undoX, btnY, btnW, btnH));

  fui::ButtonProps hint;
  hint.label = "HINT";
  hint.action = ActionButton;
  hint.value = ButtonHint;
  hint.enabled = pairs > 0;
  hint.styles = pairs > 0 ? headerFilledStyles() : headerOutlinedStyles();
  hint.borderEdges = fui::EdgesNone;
  screen.button(hint, fui::makeRect(hintX, btnY, btnW, btnH));

  fui::ButtonProps menu;
  menu.label = "MENU";
  menu.action = ActionButton;
  menu.value = ButtonMenu;
  menu.styles = headerFilledStyles();
  menu.borderEdges = fui::EdgesNone;
  screen.button(menu, fui::makeRect(menuX, btnY, btnW, btnH));

  // Two-line tile & open-pair counter neatly stacked beside the controls.
  char tilesBuf[32];
  char pairsBuf[32];
  std::snprintf(tilesBuf, sizeof(tilesBuf), "%d TILES", game.remaining());
  std::snprintf(pairsBuf, sizeof(pairsBuf), "%d %s", pairs, pairs == 1 ? "PAIR" : "PAIRS");
  fui::TextStyle st;
  st.font = toybox::kTileFont;
  st.color = fui::Color::White;
  st.align = fui::TextAlign::Right;
  const int16_t statusLeft = 258;
  const int16_t statusRight = static_cast<int16_t>(undoX - 14);
  if (statusRight > statusLeft + 76) {
    const int16_t statusW = static_cast<int16_t>(statusRight - statusLeft);
    const int16_t rowH = static_cast<int16_t>(btnH / 2);
    target.text(toybox::inkCentred(fui::makeRect(statusLeft, btnY, statusW, rowH), toybox::kTileCut), tilesBuf, st);
    target.text(toybox::inkCentred(fui::makeRect(statusLeft, static_cast<int16_t>(btnY + rowH), statusW, rowH),
                                   toybox::kTileCut),
                pairsBuf, st);
  }

  // Compute tile size and centered origin from screen.body() so all 4 layouts
  // fit cleanly on both 800x480 and EEGO 768x552 panels.
  const fui::Rect body = screen.body();
  layout.boardArea = body;
  const LayoutInfo info = layoutInfo(game.layout());

  const int16_t padX = (toybox::kMargin > 16) ? static_cast<int16_t>(toybox::kMargin) : 10;
  const int16_t padY = toybox::kGutter;
  const int16_t depth = info.tileCount <= 80 ? 4 : 3;
  const int16_t stackShift = static_cast<int16_t>((info.layers - 1) * depth);
  const int16_t availW = static_cast<int16_t>(body.width - padX * 2 - stackShift - depth);
  const int16_t availH = static_cast<int16_t>(body.height - padY * 2 - stackShift - depth);

  int16_t tileW = static_cast<int16_t>((availW * 2) / info.spanX);
  int16_t tileH = static_cast<int16_t>((availH * 2) / info.spanY);

  // Preserve clean Mahjong tile proportion (~0.88 - 0.96 width/height).
  if (tileW > (tileH * 94) / 100) tileW = static_cast<int16_t>((tileH * 94) / 100);
  if (tileH > (tileW * 116) / 100) tileH = static_cast<int16_t>((tileW * 116) / 100);
  if (tileW < 34) tileW = 34;
  if (tileH < 38) tileH = 38;
  if (tileW > 70) tileW = 70;
  if (tileH > 78) tileH = 78;

  const int16_t gridW = static_cast<int16_t>((info.spanX * tileW) / 2);
  const int16_t gridH = static_cast<int16_t>((info.spanY * tileH) / 2);
  const int16_t totalW = static_cast<int16_t>(gridW + stackShift + depth);
  const int16_t totalH = static_cast<int16_t>(gridH + stackShift + depth);

  const int16_t originX = static_cast<int16_t>(body.x + (body.width - totalW) / 2 + stackShift);
  const int16_t originY = static_cast<int16_t>(body.y + (body.height - totalH) / 2 + stackShift);

  layout.tileW = tileW;
  layout.tileH = tileH;
  layout.depth = depth;
  layout.count = game.drawOrder(layout.order, kMaxTiles);

  for (int i = 0; i < layout.count; ++i) {
    const int idx = layout.order[i];
    const Slot& s = game.slot(idx);
    const int16_t fx = static_cast<int16_t>(originX + (s.x * tileW) / 2 - s.z * depth);
    const int16_t fy = static_cast<int16_t>(originY + (s.y * tileH) / 2 - s.z * depth);
    layout.face[idx] = fui::makeRect(fx, fy, tileW, tileH);

    if (!game.isPresent(idx)) continue;

    TileState state = TileState::Free;
    if (idx == model.selected) {
      state = TileState::Selected;
    } else if (idx == model.hintA || idx == model.hintB) {
      state = TileState::Hinted;
    } else if (model.shadeBlocked && !game.isFree(idx)) {
      state = TileState::Blocked;
    }
    drawTile(screen, layout.face[idx], depth, game.tile(idx), state);
  }

  // Dead-end card when no open matching pairs remain.
  if (stuck) {
    const int16_t cardW = 540;
    const int16_t cardH = 196;
    const fui::Rect card = fui::makeRect(static_cast<int16_t>(body.x + (body.width - cardW) / 2),
                                         static_cast<int16_t>(body.y + (body.height - cardH) / 2), cardW, cardH);
    target.fill(fui::makeRect(static_cast<int16_t>(card.x + 6), static_cast<int16_t>(card.y + 6), cardW, cardH),
                fui::Paint::solid(fui::Color::Black), 8);
    target.fill(card, fui::Paint::solid(fui::Color::White), 8);
    target.stroke(card, fui::Paint::solid(fui::Color::Black), toybox::kFrame, 8);

    fui::TextStyle h;
    h.font = toybox::kUiFont;
    h.align = fui::TextAlign::Center;
    target.text(toybox::inkCentred(fui::makeRect(card.x + 16, static_cast<int16_t>(card.y + 18),
                                                 static_cast<int16_t>(cardW - 32), 34),
                                   toybox::kUiCut),
                "NO MORE MOVES", h);

    fui::TextStyle note;
    note.font = toybox::kTileFont;
    note.align = fui::TextAlign::Center;
    target.text(fui::makeRect(card.x + 16, static_cast<int16_t>(card.y + 62), static_cast<int16_t>(cardW - 32), 26),
                "RESHUFFLE REMAINING TILES OR UNDO", note);

    const int16_t by = static_cast<int16_t>(card.bottom() - toybox::kPillHeight - 18);
    const int16_t shufW = 164;
    const int16_t undoW = 124;
    const int16_t freshW = 196;
    const int16_t bgap = 12;
    const int16_t startX = static_cast<int16_t>(card.x + (cardW - (shufW + undoW + freshW + bgap * 2)) / 2);

    fui::ButtonProps shuf;
    shuf.label = "SHUFFLE";
    shuf.action = ActionButton;
    shuf.value = ButtonShuffle;
    shuf.borderEdges = fui::EdgesNone;
    screen.button(shuf, fui::makeRect(startX, by, shufW, toybox::kPillHeight));

    fui::ButtonProps undoBtn;
    undoBtn.label = "UNDO";
    undoBtn.action = ActionButton;
    undoBtn.value = ButtonUndo;
    undoBtn.enabled = game.canUndo();
    undoBtn.styles = toybox::rowStyles();
    screen.button(undoBtn, fui::makeRect(static_cast<int16_t>(startX + shufW + bgap), by, undoW, toybox::kPillHeight));

    fui::ButtonProps freshBtn;
    freshBtn.label = "NEW GAME";
    freshBtn.action = ActionButton;
    freshBtn.value = ButtonNew;
    freshBtn.styles = toybox::rowStyles();
    screen.button(freshBtn, fui::makeRect(static_cast<int16_t>(startX + shufW + undoW + bgap * 2), by, freshW,
                                          toybox::kPillHeight));
  }
}

void buildSettings(toybox::Screen& screen, const SettingsModel& model) {
  const fui::Rect band = screen.device().screen();

  fui::HeaderProps header;
  header.title = "SETTINGS";
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);

  const LayoutInfo info = layoutInfo(model.layout);

  screen.insetContent(fui::Insets{22, kSideMargin, kBottomMargin, kSideMargin});

  fui::ListItem rows[2] = {};
  rows[RowLayout].label = "LAYOUT";
  rows[RowLayout].value = info.name;
  rows[RowLayout].actionValue = static_cast<int16_t>(RowLayout);

  rows[RowShade].label = "SHADE BLOCKED TILES";
  rows[RowShade].value = model.shadeBlocked ? "ON" : "OFF";
  rows[RowShade].actionValue = static_cast<int16_t>(RowShade);

  fui::ListProps list;
  list.items = rows;
  list.count = 2;
  list.selectedIndex = -1;
  list.action = ActionRow;
  list.rowHeight = toybox::kRowHeight;
  list.rowGap = 14;
  const int16_t listH = static_cast<int16_t>(toybox::kRowHeight * 2 + 14 + 8);
  screen.list(list, listH, fui::LayoutAnchor::Top);

  // Brief caption below the rows explaining the selected layout.
  const fui::Rect capRect = screen.takeTop(28, 8);
  fui::TextStyle capStyle;
  capStyle.font = toybox::kTileFont;
  capStyle.align = fui::TextAlign::Left;
  screen.target().text(capRect, info.subtitle, capStyle);

  const int16_t rowY = static_cast<int16_t>(band.height - kBottomMargin - toybox::kPillHeight);

  const int16_t usable = static_cast<int16_t>(band.width - kSideMargin * 2);
  if (model.hasSave) {
    const int16_t bw = static_cast<int16_t>((usable - toybox::kGutter) / 2);
    fui::ButtonProps fresh;
    fresh.label = "START NEW GAME";
    fresh.action = ActionButton;
    fresh.value = ButtonNew;
    fresh.styles = toybox::rowStyles();
    screen.button(fresh, fui::makeRect(kSideMargin, rowY, bw, toybox::kPillHeight));

    fui::ButtonProps done;
    done.label = "DONE";
    done.action = ActionButton;
    done.value = ButtonDone;
    done.borderEdges = fui::EdgesNone;
    screen.button(done, fui::makeRect(static_cast<int16_t>(kSideMargin + bw + toybox::kGutter), rowY, bw,
                                      toybox::kPillHeight));
  } else {
    fui::ButtonProps done;
    done.label = "DONE";
    done.action = ActionButton;
    done.value = ButtonDone;
    done.borderEdges = fui::EdgesNone;
    screen.button(done, fui::makeRect(kSideMargin, rowY, usable, toybox::kPillHeight));
  }
}

void buildRules(toybox::Screen& screen) {
  auto& target = screen.target();
  const fui::Rect band = screen.device().screen();

  fui::HeaderProps header;
  header.title = "HOW TO PLAY";
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);

  const int16_t top = static_cast<int16_t>(toybox::chromeBelow(kHeaderBand) + 22);
  const int16_t left = kSideMargin;
  const int16_t textW = static_cast<int16_t>(band.width - kSideMargin * 2);

  fui::TextStyle body;
  body.font = toybox::kUiFont;
  body.align = fui::TextAlign::Left;

  fui::TextStyle small;
  small.font = toybox::kTileFont;
  small.align = fui::TextAlign::Left;

  target.text(toybox::inkCentred(fui::makeRect(left, top, textW, 30), toybox::kUiCut),
              "MATCH FREE PAIRS TO CLEAR THE BOARD.", body);
  target.text(fui::makeRect(left, static_cast<int16_t>(top + 40), textW, 24),
              "A TILE IS FREE WHEN NOTHING SITS ON TOP OF IT AND ITS LEFT OR RIGHT SIDE IS OPEN.", small);
  target.text(fui::makeRect(left, static_cast<int16_t>(top + 70), textW, 24),
              "ANY FLOWER (F) MATCHES ANY FLOWER. ANY SEASON (S) MATCHES ANY SEASON.", small);
  target.text(fui::makeRect(left, static_cast<int16_t>(top + 100), textW, 24),
              "TAP HINT TO HIGHLIGHT A VALID PAIR. TAP AGAIN TO CYCLE OTHER PAIRS.", small);

  // Sample tiles illustrating Free, Selected, Flower pair, and Season pair.
  const int16_t sampleY = static_cast<int16_t>(top + 148);
  const int16_t tw = 56;
  const int16_t th = 64;
  const int16_t gap = 22;
  const int16_t totalW = static_cast<int16_t>(tw * 6 + gap * 5);
  const int16_t sx = static_cast<int16_t>((band.width - totalW) / 2);

  drawTile(screen, fui::makeRect(sx, sampleY, tw, th), 4, 0, TileState::Free);                   // 1-Dot
  drawTile(screen, fui::makeRect(static_cast<int16_t>(sx + (tw + gap) * 1), sampleY, tw, th), 4, 9,
           TileState::Selected);                                                                 // 1-Bamboo selected
  drawTile(screen, fui::makeRect(static_cast<int16_t>(sx + (tw + gap) * 2), sampleY, tw, th), 4, 31,
           TileState::Blocked);                                                                  // Red Dragon blocked
  drawTile(screen, fui::makeRect(static_cast<int16_t>(sx + (tw + gap) * 3), sampleY, tw, th), 4, 33,
           TileState::Hinted);                                                                   // White Dragon hinted
  drawTile(screen, fui::makeRect(static_cast<int16_t>(sx + (tw + gap) * 4), sampleY, tw, th), 4, 34,
           TileState::Free);                                                                     // Flower
  drawTile(screen, fui::makeRect(static_cast<int16_t>(sx + (tw + gap) * 5), sampleY, tw, th), 4, 38,
           TileState::Free);                                                                     // Season

  static constexpr const char* kCaptions[6] = {"FREE", "PICKED", "BLOCKED", "HINT", "FLOWER", "SEASON"};
  fui::TextStyle cap;
  cap.font = toybox::kTileFont;
  cap.align = fui::TextAlign::Center;
  for (int i = 0; i < 6; ++i) {
    target.text(fui::makeRect(static_cast<int16_t>(sx + (tw + gap) * i - 8), static_cast<int16_t>(sampleY + th + 10),
                              static_cast<int16_t>(tw + 16), 22),
                kCaptions[i], cap);
  }

  const int16_t rowY = static_cast<int16_t>(band.height - kBottomMargin - toybox::kPillHeight);
  fui::ButtonProps done;
  done.label = "DONE";
  done.action = ActionButton;
  done.value = ButtonDone;
  done.borderEdges = fui::EdgesNone;
  screen.button(done, fui::makeRect(kSideMargin, rowY, static_cast<int16_t>(band.width - kSideMargin * 2),
                                    toybox::kPillHeight));
}

void buildWin(toybox::Screen& screen, const WinModel& model) {
  auto& target = screen.target();
  const fui::Rect band = screen.device().screen();

  fui::HeaderProps header;
  header.title = "MAHJONG";
  header.borderEdges = fui::EdgesNone;
  toybox::absoluteChrome(screen);
  toybox::headerBand(screen, header);

  const int16_t top = static_cast<int16_t>(toybox::chromeBelow(kHeaderBand) + 28);

  fui::TextStyle hero;
  hero.font = toybox::kDisplayFont;
  hero.align = fui::TextAlign::Center;
  target.text(fui::makeRect(0, top, band.width, 64), "TABLE CLEARED", hero);

  const LayoutInfo info = layoutInfo(model.layout);
  char line[96];
  if (model.shuffles == 0) {
    std::snprintf(line, sizeof(line), "%s CLEARED IN %d PAIRS, NO SHUFFLES.", info.name, model.moves);
  } else {
    std::snprintf(line, sizeof(line), "%s CLEARED IN %d PAIRS (%d %s).", info.name, model.moves, model.shuffles,
                  model.shuffles == 1 ? "SHUFFLE" : "SHUFFLES");
  }
  fui::TextStyle sub;
  sub.font = toybox::kUiFont;
  sub.align = fui::TextAlign::Center;
  target.text(toybox::inkCentred(fui::makeRect(0, static_cast<int16_t>(top + 72), band.width, 28), toybox::kUiCut),
              line, sub);

  std::snprintf(line, sizeof(line), "%d CLEARED, %d IN A ROW", model.wins, model.streak);
  fui::TextStyle stats;
  stats.font = toybox::kTileFont;
  stats.align = fui::TextAlign::Center;
  target.text(fui::makeRect(0, static_cast<int16_t>(top + 108), band.width, 24), line, stats);

  const int16_t btnW = 210;
  const int16_t btnY = static_cast<int16_t>(top + 148);
  fui::ButtonProps again;
  again.label = "PLAY AGAIN";
  again.action = ActionButton;
  again.value = ButtonAgain;
  again.borderEdges = fui::EdgesNone;
  screen.button(again, fui::makeRect(static_cast<int16_t>(band.width / 2 - btnW - toybox::kGutter / 2), btnY, btnW,
                                     toybox::kPillHeight));

  fui::ButtonProps menu;
  menu.label = "MENU";
  menu.action = ActionButton;
  menu.value = ButtonMenu;
  menu.styles = toybox::rowStyles();
  screen.button(menu, fui::makeRect(static_cast<int16_t>(band.width / 2 + toybox::kGutter / 2), btnY, btnW,
                                    toybox::kPillHeight));

  // Decorative honor-tile parade across the foot of the screen.
  static constexpr uint8_t kParade[9] = {0, 9, 27, 28, 31, 32, 33, 34, 38};
  const int16_t tw = 52;
  const int16_t th = 58;
  const int16_t step = static_cast<int16_t>((band.width - tw - 48) / 8);
  const int16_t py = static_cast<int16_t>(band.height - kBottomMargin - th - 4);
  for (int i = 0; i < 9; ++i) {
    drawTile(screen, fui::makeRect(static_cast<int16_t>(24 + i * step), py, tw, th), 3, kParade[i], TileState::Free);
  }
}

}  // namespace mahjongui
