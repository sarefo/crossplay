#include "Game2048Activity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdlib>
#include <cstring>

#include "../../activities/ActivityManager.h"
#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"

namespace {

namespace fui = freeink::ui;
namespace ui = game2048ui;

constexpr char kSavePath[] = "/.crosspoint/game2048.sav";
constexpr char kStatsPath[] = "/.crosspoint/game2048.cfg";

constexpr uint8_t kSaveVersion = 1;
constexpr uint8_t kStatsVersion = 1;
constexpr int kSaveEvery = 6;
constexpr int kSwipeMinPx = 32;
constexpr uint16_t kIdleCleanMinMoves = 4;
constexpr unsigned long kIdleCleanMs = 1500;
constexpr unsigned long kHeavyCleanMs = 1200;
constexpr uint8_t kInvertedExpThreshold = 7;  // 128+ solid black tiles

}  // namespace

std::unique_ptr<Activity> Game2048Activity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<Game2048Activity>(renderer, mappedInput);
}

uint32_t Game2048Activity::surfaceMeaning() const {
  uint32_t h = paintclock::mixMeaning(paintclock::kMeaningSeed, static_cast<uint32_t>(view));
  h = paintclock::mixMeaning(h, static_cast<uint32_t>(game.moveCount()));
  h = paintclock::mixMeaning(h, game.score());
  h = paintclock::mixMeaning(h, showWinModal ? 1u : 0u);
  return paintclock::mixMeaning(h, showOverModal ? 1u : 0u);
}

void Game2048Activity::onEnter() {
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  toybox::ensureFonts(renderer);

  loadStats();
  const bool loaded = loadGame();
  if (!loaded || !game.hasActiveBoard()) {
    startFreshGame(false);
  } else {
    syncStatsFromGame();
    showWinModal = game.wonReached() && !game.endless() && !game.over();
    showOverModal = game.over();
    gameCounted = showOverModal;
    winCounted = game.wonReached();
    view = View::Board;
    dragActive = false;
    unsaved = 0;
    flashOnNextPaint = false;
    cleanOnNextPaint = true;
    dirtyMoves = 0;
    heavyGhost = false;
    lastMoveMs = 0;
    requestUpdate();
  }
}

void Game2048Activity::onExit() {
  flushSave();
  saveStats();
}

void Game2048Activity::startFreshGame(const bool countAbandoned) {
  if (countAbandoned && !gameCounted && game.moveCount() > 0) {
    stats.played++;
    saveStats();
  }
  const uint32_t seed =
      static_cast<uint32_t>(millis()) ^ (static_cast<uint32_t>(stats.played + 1u) * 2654435761u) ^ game.score();
  game.startNew(seed != 0u ? seed : 1u, stats.bestScore);
  showWinModal = false;
  showOverModal = false;
  gameCounted = false;
  winCounted = false;
  dragActive = false;
  unsaved = 0;
  dirtyMoves = 0;
  heavyGhost = false;
  lastMoveMs = 0;
  cleanOnNextPaint = true;
  saveGame();
  view = View::Board;
  requestUpdate();
}

void Game2048Activity::syncStatsFromGame() {
  bool dirty = false;
  if (game.bestScore() > stats.bestScore) {
    stats.bestScore = game.bestScore();
    dirty = true;
  }
  const uint32_t top = game.maxTile();
  if (top > stats.bestTile) {
    stats.bestTile = top;
    dirty = true;
  }
  if (dirty) saveStats();
}

void Game2048Activity::applyMove(const game2048::Dir dir) {
  if (view != View::Board || showWinModal || showOverModal) return;

  // Track whether any solid-black (128+) tile sits in a different slot after
  // this slide so idle de-ghosting scrubs heavy black->white residue sooner.
  uint16_t darkBefore = 0;
  for (int i = 0; i < game2048::kCellCount; ++i) {
    if (game.cell(i) >= kInvertedExpThreshold) darkBefore |= static_cast<uint16_t>(1u << i);
  }

  const game2048::MoveOutcome out = game.move(dir);
  if (!out.moved) return;

  uint16_t darkAfter = 0;
  for (int i = 0; i < game2048::kCellCount; ++i) {
    if (game.cell(i) >= kInvertedExpThreshold) darkAfter |= static_cast<uint16_t>(1u << i);
  }
  if ((darkBefore & ~darkAfter) != 0u) heavyGhost = true;

  if (dirtyMoves < 65535u) dirtyMoves++;
  lastMoveMs = millis();

  syncStatsFromGame();

  if (out.reachedWinNow) {
    if (!winCounted) {
      stats.wins2048++;
      winCounted = true;
      saveStats();
    }
    showWinModal = true;
    flashOnNextPaint = true;
    saveGame();
    unsaved = 0;
  } else if (out.gameOverNow) {
    if (!gameCounted) {
      stats.played++;
      gameCounted = true;
      saveStats();
    }
    showOverModal = true;
    cleanOnNextPaint = true;
    saveGame();
    unsaved = 0;
  } else {
    touchSave();
  }
  requestUpdate();
}

void Game2048Activity::routeButton(const int button) {
  switch (button) {
    case ui::ButtonResume:
      dragActive = false;
      cleanOnNextPaint = true;
      view = View::Board;
      requestUpdate();
      break;
    case ui::ButtonNew:
      startFreshGame(true);
      break;
    case ui::ButtonRules:
      dragActive = false;
      view = View::Rules;
      requestUpdate();
      break;
    case ui::ButtonDone:
      view = View::Menu;
      requestUpdate();
      break;
    case ui::ButtonMenu:
      flushSave();
      dragActive = false;
      view = View::Menu;
      requestUpdate();
      break;
    case ui::ButtonContinue:
      game.continueEndless();
      showWinModal = false;
      showOverModal = game.over();
      saveGame();
      unsaved = 0;
      requestUpdate();
      break;
    case ui::ButtonUndo:
      if (game.undo()) {
        showWinModal = false;
        showOverModal = game.over();
        if (dirtyMoves < 65535u) dirtyMoves++;
        lastMoveMs = millis();
        touchSave();
        requestUpdate();
      }
      break;
    default:
      break;
  }
}

void Game2048Activity::loop() {
  // Always read Back on the per-frame path above any tap gate (host-tests/backgesture).
  const bool back = mappedInput.wasReleased(MappedInputManager::Button::Back);

  // Direct board swipe detection via raw press/hold/release tracking.
  // Handled before Back so a right-swipe across the board never accidentally exits.
  if (view == View::Board && !showWinModal && !showOverModal && surfaceRevealed()) {
    int tx = 0;
    int ty = 0;
    if (!dragActive) {
      // Leave the left bezel strip free for the system left-edge Back gesture.
      if (mappedInput.wasScreenTouchPressed(tx, ty) && layout.inPlayArea(tx, ty) && tx >= layout.boardRect.x) {
        dragActive = true;
        dragStartX = tx;
        dragStartY = ty;
        dragLastX = tx;
        dragLastY = ty;
        return;
      }
    } else {
      int hx = 0;
      int hy = 0;
      if (mappedInput.isScreenTouchHeld(hx, hy)) {
        dragLastX = hx;
        dragLastY = hy;
        return;
      }
      dragActive = false;
      const int dx = dragLastX - dragStartX;
      const int dy = dragLastY - dragStartY;
      const int adx = std::abs(dx);
      const int ady = std::abs(dy);
      if (adx >= kSwipeMinPx || ady >= kSwipeMinPx) {
        const game2048::Dir dir = (adx >= ady) ? (dx > 0 ? game2048::Dir::Right : game2048::Dir::Left)
                                               : (dy > 0 ? game2048::Dir::Down : game2048::Dir::Up);
        applyMove(dir);
        return;
      }
    }
  } else {
    dragActive = false;
  }

  if (back) {
    if (view == View::Menu) {
      flushSave();
      saveStats();
      shelf::leave(renderer, mappedInput);
    } else if (view == View::Board) {
      flushSave();
      view = View::Menu;
      requestUpdate();
    } else {
      view = View::Menu;
      requestUpdate();
    }
    return;
  }

  // Physical directional buttons (button-only boards & simulator).
  if (view == View::Board && !showWinModal && !showOverModal && surfaceRevealed()) {
    if (mappedInput.wasReleased(MappedInputManager::Button::ScreenLeft)) {
      applyMove(game2048::Dir::Left);
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::ScreenRight)) {
      applyMove(game2048::Dir::Right);
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::ScreenUp)) {
      applyMove(game2048::Dir::Up);
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::ScreenDown)) {
      applyMove(game2048::Dir::Down);
      return;
    }
  }

  fui::InputSnapshot input;
  int tapX = 0;
  int tapY = 0;
  if (mappedInput.wasScreenTapped(tapX, tapY)) {
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(tapX);
    input.touchY = static_cast<int16_t>(tapY);
  }
  if (!input.touchReleased || !interactionsReady) {
    // Quiet idle de-ghosting: once the player pauses briefly after several moves
    // (or after a solid-black 128+ tile vacated a square), run a single
    // HALF_REFRESH charge scrub so old numerals vanish without interrupting swipes.
    if (view == View::Board && !dragActive && !showWinModal && !showOverModal && dirtyMoves > 0 && lastMoveMs != 0) {
      const unsigned long idleMs = millis() - lastMoveMs;
      const bool due = (heavyGhost && idleMs >= kHeavyCleanMs) ||
                       (dirtyMoves >= kIdleCleanMinMoves && idleMs >= kIdleCleanMs);
      if (due) {
        cleanOnNextPaint = true;
        dirtyMoves = 0;
        heavyGhost = false;
        lastMoveMs = 0;
        requestUpdate();
      }
    }
    return;
  }

  const fui::ActionEvent action = interactions.route(input);
  if (action.action == ui::ActionButton) {
    routeButton(action.value);
    return;
  }

  if (view == View::Board && !showWinModal && !showOverModal && surfaceRevealed()) {
    game2048::Dir dir = game2048::Dir::Left;
    if (layout.tapDirection(tapX, tapY, dir)) {
      applyMove(dir);
    }
  }
}

void Game2048Activity::render(RenderLock&&) {
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, toybox::toyboxFaces());
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions);
  toybox::Screen screen(frame, toybox::themeTokens());

  if (view == View::Board) {
    ui::BoardModel model;
    model.game = &game;
    model.showWinModal = showWinModal;
    model.showOverModal = showOverModal;
    ui::buildBoard(screen, model, layout);
  } else if (view == View::Rules) {
    ui::buildRules(screen);
  } else {
    ui::MenuModel model;
    model.game = &game;
    model.hasResume = game.hasActiveBoard() && !game.over();
    model.bestScore = stats.bestScore > game.bestScore() ? stats.bestScore : game.bestScore();
    const uint32_t top = game.maxTile();
    model.bestTile = stats.bestTile > top ? stats.bestTile : top;
    model.played = static_cast<int>(stats.played);
    model.wins2048 = static_cast<int>(stats.wins2048);
    ui::buildMenu(screen, model);
  }

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Game2048");

  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  // Full refresh on 2048 win, quiet HALF_REFRESH charge-scrub on idle/fresh board,
  // and snappy FAST_REFRESH during active swipes.
  HalDisplay::RefreshMode mode = HalDisplay::FAST_REFRESH;
  if (flashOnNextPaint) {
    mode = HalDisplay::FULL_REFRESH;
  } else if (cleanOnNextPaint) {
    mode = HalDisplay::HALF_REFRESH;
  }
  renderer.displayBuffer(mode);
  if (mode != HalDisplay::FAST_REFRESH) {
    dirtyMoves = 0;
    heavyGhost = false;
    lastMoveMs = 0;
  }
  flashOnNextPaint = false;
  cleanOnNextPaint = false;
}

void Game2048Activity::touchSave() {
  if (++unsaved < kSaveEvery) return;
  flushSave();
}

void Game2048Activity::flushSave() {
  if (unsaved == 0) return;
  unsaved = 0;
  if (!game.hasActiveBoard()) return;
  saveGame();
}

void Game2048Activity::saveGame() const {
  auto state = makeUniqueNoThrow<game2048::Game::Save>();
  if (!state) return;
  game.save(*state);
  Storage.ensureDirectoryExists("/.crosspoint");
  HalFile file;
  if (!Storage.openFileForWrite("2048", kSavePath, file)) return;
  const uint8_t version = kSaveVersion;
  file.write(&version, 1);
  file.write(reinterpret_cast<const uint8_t*>(state.get()), sizeof(game2048::Game::Save));
  file.flush();
}

bool Game2048Activity::loadGame() {
  if (!Storage.exists(kSavePath)) return false;
  HalFile file;
  if (!Storage.openFileForRead("2048", kSavePath, file)) return false;
  uint8_t version = 0;
  if (file.read(&version, 1) != 1 || version != kSaveVersion) return false;
  auto state = makeUniqueNoThrow<game2048::Game::Save>();
  if (!state) return false;
  if (file.read(reinterpret_cast<uint8_t*>(state.get()), sizeof(game2048::Game::Save)) !=
      sizeof(game2048::Game::Save)) {
    return false;
  }
  return game.restore(*state);
}

void Game2048Activity::saveStats() const {
  Storage.ensureDirectoryExists("/.crosspoint");
  HalFile file;
  if (!Storage.openFileForWrite("2048", kStatsPath, file)) return;
  file.write(reinterpret_cast<const uint8_t*>(&stats), sizeof(StatsData));
  file.flush();
}

void Game2048Activity::loadStats() {
  stats = StatsData{};
  stats.version = kStatsVersion;
  if (!Storage.exists(kStatsPath)) return;
  HalFile file;
  if (!Storage.openFileForRead("2048", kStatsPath, file)) return;
  StatsData loaded;
  if (file.read(reinterpret_cast<uint8_t*>(&loaded), sizeof(StatsData)) != sizeof(StatsData)) return;
  if (loaded.version != kStatsVersion) return;
  stats = loaded;
}
