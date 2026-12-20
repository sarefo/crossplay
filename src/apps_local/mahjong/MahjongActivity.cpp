#include "MahjongActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstring>

#include "../../CrossPointSettings.h"
#include "../../activities/ActivityManager.h"
#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "../ui/ToyboxTheme.h"

namespace {

namespace fui = freeink::ui;
namespace ui = mahjongui;

constexpr char kSavePath[] = "/.crosspoint/mahjong.sav";
constexpr char kConfigPath[] = "/.crosspoint/mahjong.cfg";
constexpr char kResultsPath[] = "/.crosspoint/mahjong.res";

constexpr uint8_t kSaveVersion = 2;
constexpr uint8_t kConfigVersion = 2;
constexpr int kSaveEvery = 8;
constexpr int kMaxResults = 2048;

struct ConfigData {
  uint8_t version = kConfigVersion;
  uint8_t layout = static_cast<uint8_t>(mahjong::LayoutId::Mini);
  uint8_t shadeBlocked = 1;
};

// Respect the user's chosen landscape direction (CW vs CCW); default to CCW
// (native panel orientation, matching Solitaire and Hearts) when reading in
// portrait.
GfxRenderer::Orientation desiredOrientation() {
  return SETTINGS.orientation == CrossPointSettings::ORIENTATION::LANDSCAPE_CW
             ? GfxRenderer::Orientation::LandscapeClockwise
             : GfxRenderer::Orientation::LandscapeCounterClockwise;
}

}  // namespace

std::unique_ptr<Activity> MahjongActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<MahjongActivity>(renderer, mappedInput);
}

uint32_t MahjongActivity::surfaceMeaning() const {
  uint32_t h = paintclock::mixMeaning(paintclock::kMeaningSeed, static_cast<uint32_t>(view));
  h = paintclock::mixMeaning(h, static_cast<uint32_t>(desiredOrientation()));
  h = paintclock::mixMeaning(h, static_cast<uint32_t>(game.layout()));
  h = paintclock::mixMeaning(h, static_cast<uint32_t>(game.remaining()));
  h = paintclock::mixMeaning(h, static_cast<uint32_t>(game.shuffleCount()));
  return paintclock::mixMeaning(h, game.stuck() ? 1u : 0u);
}

void MahjongActivity::onEnter() {
  renderer.setOrientation(desiredOrientation());
  toybox::ensureFonts(renderer);
  themeTokens_ = toybox::themeTokens();
  themeTokens_.headerHeight = ui::kHeaderBand;

  loadSettings();
  hasGame = loadGame();
  if (hasGame && game.won()) {
    clearSave();
    hasGame = false;
  }
  view = View::Menu;
  selected = -1;
  clearHint();
  recorded = false;
  flashOnNextPaint = false;
  requestUpdate();
}

void MahjongActivity::onExit() {
  flushSave();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
}

void MahjongActivity::clearHint() {
  hintA = -1;
  hintB = -1;
}

void MahjongActivity::newDeal() {
  const uint32_t seed = static_cast<uint32_t>(millis()) ^ (static_cast<uint32_t>(game.seed()) * 2654435761u);
  game.deal(preferredLayout, seed != 0 ? seed : 1u);
  hasGame = true;
  recorded = false;
  selected = -1;
  clearHint();
  hintCycle = 0;
  unsaved = 0;
  saveGame();
  view = View::Board;
  requestUpdate();
}

void MahjongActivity::settleWin() {
  if (!game.won()) return;
  if (!recorded) {
    recordResult(true);
    recorded = true;
  }
  clearSave();
  hasGame = false;
  unsaved = 0;
  selected = -1;
  clearHint();
  view = View::Won;
  flashOnNextPaint = true;
}

void MahjongActivity::routeTileTap(const int tx, const int ty) {
  if (!surfaceRevealed()) return;
  const int hit = layout.tileAt(game, tx, ty);
  if (hit < 0) return;
  if (!game.isFree(hit)) return;

  clearHint();
  hintCycle = 0;

  if (selected < 0) {
    selected = hit;
    requestUpdate();
    return;
  }

  if (selected == hit) {
    selected = -1;
    requestUpdate();
    return;
  }

  if (game.removePair(selected, hit)) {
    selected = -1;
    touchSave();
    settleWin();
    requestUpdate();
    return;
  }

  // Non-matching free tile: smoothly switch selection in one tap.
  selected = hit;
  requestUpdate();
}

void MahjongActivity::routeSettingsRow(const int row) {
  if (row == ui::RowLayout) {
    const uint8_t next = static_cast<uint8_t>((static_cast<uint8_t>(preferredLayout) + 1) %
                                              static_cast<uint8_t>(mahjong::LayoutId::Count));
    preferredLayout = static_cast<mahjong::LayoutId>(next);
    saveSettings();
    requestUpdate();
  } else if (row == ui::RowShade) {
    shadeBlocked = !shadeBlocked;
    saveSettings();
    requestUpdate();
  }
}

void MahjongActivity::routeButton(const int button) {
  switch (button) {
    case ui::ButtonResume:
      selected = -1;
      clearHint();
      view = View::Board;
      requestUpdate();
      break;
    case ui::ButtonNew:
      if (hasGame && !game.won() && game.moveCount() > 0) recordResult(false);
      newDeal();
      break;
    case ui::ButtonAgain:
      newDeal();
      break;
    case ui::ButtonSettings:
      view = View::Settings;
      requestUpdate();
      break;
    case ui::ButtonRules:
      view = View::Rules;
      requestUpdate();
      break;
    case ui::ButtonDone:
      view = View::Menu;
      requestUpdate();
      break;
    case ui::ButtonMenu:
      flushSave();
      selected = -1;
      clearHint();
      view = View::Menu;
      requestUpdate();
      break;
    case ui::ButtonUndo:
      selected = -1;
      clearHint();
      hintCycle = 0;
      if (game.undo()) {
        touchSave();
        requestUpdate();
      }
      break;
    case ui::ButtonHint: {
      selected = -1;
      const mahjong::Pair p = game.findHint(hintCycle);
      if (p.valid()) {
        hintA = p.a;
        hintB = p.b;
        hintCycle++;
        requestUpdate();
      }
      break;
    }
    case ui::ButtonShuffle: {
      selected = -1;
      clearHint();
      hintCycle = 0;
      const uint32_t seed =
          static_cast<uint32_t>(millis()) ^ (static_cast<uint32_t>(game.shuffleCount() + 1) * 1664525u);
      if (game.reshuffle(seed)) {
        saveGame();
        unsaved = 0;
        requestUpdate();
      }
      break;
    }
    default:
      break;
  }
}

void MahjongActivity::loop() {
  const GfxRenderer::Orientation want = desiredOrientation();
  if (renderer.getOrientation() != want) {
    renderer.setOrientation(want);
    flashOnNextPaint = true;
    requestUpdate();
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (view == View::Menu) {
      shelf::leave(renderer, mappedInput);
    } else if (view == View::Board) {
      flushSave();
      selected = -1;
      clearHint();
      view = View::Menu;
      requestUpdate();
    } else {
      view = View::Menu;
      requestUpdate();
    }
    return;
  }

  fui::InputSnapshot input;
  int tapX = 0;
  int tapY = 0;
  if (mappedInput.wasScreenTapped(tapX, tapY)) {
    input.touchReleased = true;
    input.touchX = static_cast<int16_t>(tapX);
    input.touchY = static_cast<int16_t>(tapY);
  }
  if (!input.touchReleased || !interactionsReady) return;

  const fui::ActionEvent action = interactions.route(input);
  if (action.action == ui::ActionButton) {
    routeButton(action.value);
    return;
  }
  if (action.action == ui::ActionRow && view == View::Settings) {
    routeSettingsRow(action.value);
    return;
  }

  if (view == View::Board && !game.stuck()) {
    routeTileTap(tapX, tapY);
  }
}

void MahjongActivity::render(RenderLock&&) {
  const GfxRenderer::Orientation want = desiredOrientation();
  if (renderer.getOrientation() != want) {
    renderer.setOrientation(want);
    flashOnNextPaint = true;
  }
  renderer.clearScreen();
  fui::GfxRendererTarget target = toybox::makeTarget(renderer, toybox::toyboxFaces());
  const fui::InputSnapshot noInput{};
  interactionsReady = false;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions);
  toybox::Screen screen(frame, themeTokens_);

  if (view == View::Board) {
    ui::BoardModel model;
    model.game = &game;
    model.selected = selected;
    model.hintA = hintA;
    model.hintB = hintB;
    model.shadeBlocked = shadeBlocked;
    ui::buildBoard(screen, model, layout);
  } else if (view == View::Settings) {
    ui::SettingsModel model;
    model.layout = preferredLayout;
    model.shadeBlocked = shadeBlocked;
    model.hasSave = hasGame && !game.won();
    ui::buildSettings(screen, model);
  } else if (view == View::Rules) {
    ui::buildRules(screen);
  } else if (view == View::Won) {
    ui::WinModel model;
    model.layout = game.layout();
    model.moves = game.tileCount() / 2;
    model.shuffles = game.shuffleCount();
    int played = 0;
    fillStats(played, model.wins, model.streak);
    ui::buildWin(screen, model);
  } else {
    ui::MenuModel model;
    model.hasSave = hasGame && !game.won();
    model.savedLayout = game.layout();
    model.savedRemaining = game.remaining();
    model.savedMoves = game.moveCount();
    model.preferredLayout = preferredLayout;
    fillStats(model.played, model.wins, model.streak);
    ui::buildMenu(screen, model);
  }

  interactionsReady = true;
  toybox::reportOverflow(interactions, "Mahjong");

  const auto labels = mappedInput.mapLabels("Back", "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  // Full refresh as punctuation on win only; gameplay stays on fast refresh.
  renderer.displayBuffer(flashOnNextPaint ? HalDisplay::FULL_REFRESH : HalDisplay::FAST_REFRESH);
  flashOnNextPaint = false;
}

void MahjongActivity::touchSave() {
  if (++unsaved < kSaveEvery) return;
  flushSave();
}

void MahjongActivity::flushSave() {
  if (unsaved == 0) return;
  unsaved = 0;
  if (!hasGame || game.won()) return;
  saveGame();
}

void MahjongActivity::saveGame() const {
  auto state = makeUniqueNoThrow<mahjong::Game::Save>();
  if (!state) return;
  game.save(*state);
  HalFile file;
  if (!Storage.openFileForWrite("MAJ", kSavePath, file)) return;
  const uint8_t version = kSaveVersion;
  file.write(&version, 1);
  file.write(reinterpret_cast<const uint8_t*>(state.get()), sizeof(mahjong::Game::Save));
  file.flush();
}

bool MahjongActivity::loadGame() {
  if (!Storage.exists(kSavePath)) return false;
  HalFile file;
  if (!Storage.openFileForRead("MAJ", kSavePath, file)) return false;
  uint8_t version = 0;
  if (file.read(&version, 1) != 1 || version != kSaveVersion) return false;
  auto state = makeUniqueNoThrow<mahjong::Game::Save>();
  if (!state) return false;
  if (file.read(reinterpret_cast<uint8_t*>(state.get()), sizeof(mahjong::Game::Save)) != sizeof(mahjong::Game::Save)) {
    return false;
  }
  return game.restore(*state);
}

void MahjongActivity::clearSave() const { Storage.remove(kSavePath); }

void MahjongActivity::saveSettings() const {
  ConfigData cfg;
  cfg.version = kConfigVersion;
  cfg.layout = static_cast<uint8_t>(preferredLayout);
  cfg.shadeBlocked = shadeBlocked ? 1 : 0;
  HalFile file;
  if (!Storage.openFileForWrite("MAJ", kConfigPath, file)) return;
  file.write(reinterpret_cast<const uint8_t*>(&cfg), sizeof(cfg));
  file.flush();
}

void MahjongActivity::loadSettings() {
  if (!Storage.exists(kConfigPath)) return;
  HalFile file;
  if (!Storage.openFileForRead("MAJ", kConfigPath, file)) return;
  ConfigData cfg;
  if (file.read(reinterpret_cast<uint8_t*>(&cfg), sizeof(cfg)) != sizeof(cfg)) return;
  if (cfg.version != kConfigVersion) return;
  if (cfg.layout < static_cast<uint8_t>(mahjong::LayoutId::Count)) {
    preferredLayout = static_cast<mahjong::LayoutId>(cfg.layout);
  }
  shadeBlocked = (cfg.shadeBlocked != 0);
}

void MahjongActivity::recordResult(const bool won) const {
  auto buffer = makeUniqueNoThrow<uint8_t[]>(kMaxResults);
  if (!buffer) {
    LOG_ERR("MAJ", "OOM recording result");
    return;
  }
  std::memset(buffer.get(), 0, kMaxResults);
  size_t existing = 0;
  HalFile in;
  if (Storage.openFileForRead("MAJ", kResultsPath, in)) {
    existing = in.read(buffer.get(), kMaxResults);
    in = HalFile{};
  }
  if (existing >= static_cast<size_t>(kMaxResults)) {
    std::memmove(buffer.get(), buffer.get() + 1, static_cast<size_t>(kMaxResults) - 1);
    existing = static_cast<size_t>(kMaxResults) - 1;
  }
  buffer[existing] = won ? 2 : 1;
  existing++;

  HalFile out;
  if (!Storage.openFileForWrite("MAJ", kResultsPath, out)) return;
  out.write(buffer.get(), existing);
  out.flush();
}

void MahjongActivity::fillStats(int& played, int& wins, int& streak) const {
  played = 0;
  wins = 0;
  streak = 0;
  auto buffer = makeUniqueNoThrow<uint8_t[]>(kMaxResults);
  if (!buffer) return;
  std::memset(buffer.get(), 0, kMaxResults);
  size_t read = 0;
  HalFile file;
  if (Storage.openFileForRead("MAJ", kResultsPath, file)) {
    read = file.read(buffer.get(), kMaxResults);
  }
  for (size_t i = 0; i < read; ++i) {
    if (buffer[i] == 0) continue;
    played++;
    if (buffer[i] == 2) wins++;
  }
  for (int i = static_cast<int>(read) - 1; i >= 0; --i) {
    if (buffer[i] != 2) break;
    streak++;
  }
}
