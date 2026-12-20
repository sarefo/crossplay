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

  // Maps a tap on any of the four sides to a slide direction using a cross
  // aligned to the 4x4 grid so ambiguous corners and the centre 2x2 are dead:
  //   - Outside boardRect: directly above/below -> Up/Down, left/right -> Left/Right
  //     (the four outer diagonal corners are ignored).
  //   - Inside boardRect: middle two tiles along each edge -> that edge's direction;
  //     the four corner tiles and centre 2x2 tiles are ignored.
  bool tapDirection(const int x, const int y, game2048::Dir& outDir) const {
    if (!inPlayArea(x, y) || boardRect.width <= 0 || boardRect.height <= 0) return false;
    const int bx1 = boardRect.x;
    const int bx2 = boardRect.x + boardRect.width;
    const int by1 = boardRect.y;
    const int by2 = boardRect.y + boardRect.height;

    const bool inX = (x >= bx1 && x < bx2);
    const bool inY = (y >= by1 && y < by2);
    if (!inX || !inY) {
      if (inX && y < by1) {
        outDir = game2048::Dir::Up;
        return true;
      }
      if (inX && y >= by2) {
        outDir = game2048::Dir::Down;
        return true;
      }
      if (inY && x < bx1) {
        outDir = game2048::Dir::Left;
        return true;
      }
      if (inY && x >= bx2) {
        outDir = game2048::Dir::Right;
        return true;
      }
      return false;
    }

    const int qx = boardRect.width / 4;
    const int qy = boardRect.height / 4;
    const bool inMidX = (x >= bx1 + qx && x < bx2 - qx);
    const bool inMidY = (y >= by1 + qy && y < by2 - qy);
    if (inMidX && !inMidY) {
      outDir = (y < by1 + qy) ? game2048::Dir::Up : game2048::Dir::Down;
      return true;
    }
    if (inMidY && !inMidX) {
      outDir = (x < bx1 + qx) ? game2048::Dir::Left : game2048::Dir::Right;
      return true;
    }
    return false;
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
