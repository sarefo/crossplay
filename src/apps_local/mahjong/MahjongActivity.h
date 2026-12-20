#pragma once

#include <memory>

#include "../../activities/Activity.h"
#include "../ui/ToyboxScreen.h"
#include "MahjongCore.h"
#include "MahjongScreens.h"

// Mahjong Solitaire, in landscape.
//
// Rotates the renderer to landscape in onEnter() and restores portrait in
// onExit(), matching SolitaireActivity. Board tiles are hit-tested against
// the exact rectangles emitted by buildBoard() and gated by surfaceRevealed().
class MahjongActivity final : public Activity {
 public:
  MahjongActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Mahjong", renderer, mappedInput) {}
  ~MahjongActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class View : uint8_t { Menu, Board, Settings, Rules, Won };

  uint32_t surfaceMeaning() const override;

  void newDeal();
  void settleWin();
  void clearHint();
  void routeTileTap(int tx, int ty);
  void routeButton(int button);
  void routeSettingsRow(int row);

  void saveGame() const;
  void touchSave();
  void flushSave();
  bool loadGame();
  void clearSave() const;

  void saveSettings() const;
  void loadSettings();

  void recordResult(bool won) const;
  void fillStats(int& played, int& wins, int& streak) const;

  mahjong::Game game;
  mahjongui::Layout layout;
  View view = View::Menu;

  mahjong::LayoutId preferredLayout = mahjong::LayoutId::Turtle;
  bool shadeBlocked = true;

  bool hasGame = false;
  bool recorded = false;
  bool interactionsReady = false;
  bool flashOnNextPaint = false;
  int paintsSinceFlash = 0;
  int unsaved = 0;

  int selected = -1;
  int hintA = -1;
  int hintB = -1;
  int hintCycle = 0;

  toybox::Interactions interactions;
  freeink::ui::ThemeTokens themeTokens_{};
};
