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
  fui::Rect playArea = {};
  fui::Rect cellRect[game2048::kCellCount] = {};
  int16_t tileSize = 0;

  bool inBoard(const int x, const int y) const {
    return x >= boardRect.x && x < boardRect.x + boardRect.width && y >= boardRect.y &&
           y < boardRect.y + boardRect.height;
  }

  bool inPlayArea(const int x, const int y) const {
    return x >= playArea.x && x < playArea.x + playArea.width && y >= playArea.y && y < playArea.y + playArea.height;
  }

  // Maps a tap on any of the four sides around/inside the board to a slide
  // direction using 4 compass quadrants, leaving a small dead-zone at center.
  bool tapDirection(const int x, const int y, game2048::Dir& outDir) const {
    if (!inPlayArea(x, y) || boardRect.width <= 0) return false;
    const int bcx = boardRect.x + boardRect.width / 2;
    const int bcy = boardRect.y + boardRect.height / 2;
    const int dx = x - bcx;
    const int dy = y - bcy;
    const int adx = dx < 0 ? -dx : dx;
    const int ady = dy < 0 ? -dy : dy;
    const int deadZone = boardRect.width / 7;
    if (adx < deadZone && ady < deadZone) return false;
    if (adx >= ady) {
      outDir = dx < 0 ? game2048::Dir::Left : game2048::Dir::Right;
    } else {
      outDir = dy < 0 ? game2048::Dir::Up : game2048::Dir::Down;
    }
    return true;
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
