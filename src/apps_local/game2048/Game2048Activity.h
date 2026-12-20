#pragma once

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "Game2048Core.h"
#include "Game2048Screens.h"

class Game2048Activity final : public Activity {
 public:
  Game2048Activity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Game2048", renderer, mappedInput) {}

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class View : uint8_t { Board, Menu, Rules };

  struct StatsData {
    uint8_t version = 1;
    uint8_t pad[3] = {};
    uint32_t bestScore = 0;
    uint32_t bestTile = 0;
    uint32_t played = 0;
    uint32_t wins2048 = 0;
  };

  uint32_t surfaceMeaning() const override;

  void startFreshGame(bool countAbandoned);
  void applyMove(game2048::Dir dir);
  void routeButton(int button);

  void touchSave();
  void flushSave();
  void saveGame() const;
  bool loadGame();
  void saveStats() const;
  void loadStats();
  void syncStatsFromGame();

  game2048::Game game;
  game2048ui::BoardLayout layout;
  toybox::Interactions interactions;
  bool interactionsReady = false;

  View view = View::Board;
  bool showWinModal = false;
  bool showOverModal = false;
  bool gameCounted = false;
  bool winCounted = false;
  bool flashOnNextPaint = false;
  bool cleanOnNextPaint = false;
  int unsaved = 0;

  // Idle e-ink de-ghosting: rapid swipes stay on FAST_REFRESH with zero
  // flashes, and one quiet HALF_REFRESH scrubs residual numerals during a
  // natural thinking pause.
  uint16_t dirtyMoves = 0;
  bool heavyGhost = false;
  unsigned long lastMoveMs = 0;

  // Board touch-drag gesture state (avoids horizontal SwipeDir::Left/Right).
  bool dragActive = false;
  int dragStartX = 0;
  int dragStartY = 0;
  int dragLastX = 0;
  int dragLastY = 0;

  StatsData stats;
};
