#pragma once

// Freestanding landscape screens for Mahjong Solitaire.
//
// Follows Solitaire's landscape convention (kHeaderBand = 56) so the playfield
// keeps every vertical pixel it needs for 8-row stacks on 800x480 and 768x552.
// No renderer, no Activity, no storage -- compiles directly in host-tests/ui.

#include "../ui/ToyboxScreen.h"
#include "MahjongCore.h"

namespace mahjongui {

namespace fui = freeink::ui;

#if FREEINK_DEVICE_EEGO_A4
// Matches Solitaire/Hearts: the A4 panel has room for the standard band, and
// its rounded corners would clip the title and buttons of a slimmer one.
inline constexpr int16_t kHeaderBand = toybox::kHeaderHeight;
#else
// Matches Solitaire's landscape header band: 56px clears cap-centring and
// descenders while leaving maximum height for the tile stack.
inline constexpr int16_t kHeaderBand = 56;
#endif
// Header band buttons keep 40px height and sit vertically centred in the band.
inline constexpr int16_t kBandButtonH = 40;

enum : fui::ActionId {
  ActionButton = 1,
  ActionRow = 2,
};

enum Button : int {
  ButtonUndo = 0,
  ButtonHint = 1,
  ButtonMenu = 2,
  ButtonShuffle = 3,
  ButtonNew = 4,
  ButtonResume = 5,
  ButtonSettings = 6,
  ButtonRules = 7,
  ButtonDone = 8,
  ButtonAgain = 9,
};

enum SettingsRow : int {
  RowLayout = 0,
  RowShade = 1,
};

// Exact tile geometry written by buildBoard() while drawing and read by
// MahjongActivity for front-to-back hit-testing so taps always agree with pixels.
struct Layout {
  fui::Rect boardArea = {};
  fui::Rect face[mahjong::kMaxTiles] = {};
  uint8_t order[mahjong::kMaxTiles] = {};
  int count = 0;
  int16_t tileW = 0;
  int16_t tileH = 0;
  int16_t depth = 0;

  // Returns the topmost present tile index at logical (tx, ty), or -1.
  // Checks exact face bounds front-to-back first, then a small bevel-forgiveness
  // margin on free tiles so slightly off-center taps still land cleanly.
  int tileAt(const mahjong::Game& game, int tx, int ty) const;
};

struct BoardModel {
  const mahjong::Game* game = nullptr;
  int selected = -1;
  int hintA = -1;
  int hintB = -1;
  bool shadeBlocked = true;
};

struct MenuModel {
  bool hasSave = false;
  mahjong::LayoutId savedLayout = mahjong::LayoutId::Turtle;
  int savedRemaining = 0;
  int savedMoves = 0;
  mahjong::LayoutId preferredLayout = mahjong::LayoutId::Turtle;
  int played = 0;
  int wins = 0;
  int streak = 0;
};

struct SettingsModel {
  mahjong::LayoutId layout = mahjong::LayoutId::Turtle;
  bool shadeBlocked = true;
  bool hasSave = false;
};

struct WinModel {
  mahjong::LayoutId layout = mahjong::LayoutId::Turtle;
  int moves = 0;
  int shuffles = 0;
  int wins = 0;
  int streak = 0;
};

void buildMenu(toybox::Screen& screen, const MenuModel& model);
void buildBoard(toybox::Screen& screen, const BoardModel& model, Layout& layout);
void buildSettings(toybox::Screen& screen, const SettingsModel& model);
void buildRules(toybox::Screen& screen);
void buildWin(toybox::Screen& screen, const WinModel& model);

}  // namespace mahjongui
