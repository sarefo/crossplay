#pragma once

// Freestanding FreeInkUI screen builders for 2048 (portrait layout).
// No GfxRenderer or Arduino dependencies so every screen is host-testable.

#include <FreeInkUI.h>

#include <cstdint>

#include "../ui/ToyboxScreen.h"
#include "../ui/ToyboxTokens.h"
#include "Game2048Core.h"

namespace game2048ui {

namespace fui = freeink::ui;

constexpr fui::ActionId ActionButton = 1;
constexpr fui::ActionId ActionMove = 2;

enum ButtonId : int32_t {
  ButtonResume = 1,
  ButtonNew = 2,
  ButtonRules = 3,
  ButtonDone = 4,
  ButtonMenu = 5,
  ButtonUndo = 6,
  ButtonContinue = 7,
};

struct BoardLayout {
  fui::Rect boardRect = {};
  fui::Rect cellRect[game2048::kCellCount] = {};
  int16_t tileSize = 0;

  bool inBoard(const int x, const int y) const {
    return x >= boardRect.x && x < boardRect.x + boardRect.width && y >= boardRect.y &&
           y < boardRect.y + boardRect.height;
  }
};

struct BoardModel {
  const game2048::Game* game = nullptr;
  bool showWinModal = false;
  bool showOverModal = false;
};

struct MenuModel {
  const game2048::Game* game = nullptr;
  bool hasResume = false;
  uint32_t bestScore = 0;
  uint32_t bestTile = 0;
  int played = 0;
  int wins2048 = 0;
};

void buildBoard(toybox::Screen& screen, const BoardModel& model, BoardLayout& layout);
void buildMenu(toybox::Screen& screen, const MenuModel& model);
void buildRules(toybox::Screen& screen);

}  // namespace game2048ui
