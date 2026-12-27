#pragma once

#include <memory>
#include <string>
#include <vector>

#include "../../activities/Activity.h"
#include "RecorderAbc.h"
#include "RecorderFingering.h"
#include "RecorderLayout.h"
#include "RecorderLibrary.h"

// Native e-reader Recorder sheet music viewer & fingering reference for X4 Pro.
//
// Displays monophonic ABC tunes from /recorder/abc/ in landscape (respecting
// user CW/CCW landscape preference), supports German / Baroque / Dizi D
// fingerings (Off / Marked / Full + Baroque<->German diff hints + Reference Row),
// tap-a-note marking & enlarged fingering card, on-device transposition, and
// read-only incremental Wi-Fi sync from sarefo/Recorder (GitHub Pages + user-data).
class RecorderActivity final : public Activity {
 public:
  RecorderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Recorder", renderer, mappedInput) {}
  ~RecorderActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return view_ == View::Syncing; }

 private:
  enum class View : uint8_t {
    Browser = 0,
    Score,
    Options,
    Syncing,
    Notice,
  };

  enum class Tab : uint8_t {
    Favorites = 0,
    Practice,
    Recent,
    Categories,
    All,
  };

  enum class SyncStep : uint8_t {
    None = 0,
    JoinWifi,
    RunSync,
  };

  struct TouchBox {
    int16_t x = 0;
    int16_t y = 0;
    int16_t w = 0;
    int16_t h = 0;
    int action = 0;
    int param = 0;
  };

  static constexpr int kRowsPerPage = 9;

  uint32_t surfaceMeaning() const override;

  // Library & filtering
  void reloadLibrary();
  void rebuildVisibleList();
  int visibleItemCount() const;
  int totalBrowserPages() const;
  void clampBrowserPaging();

  // Opening & rendering tunes
  bool openSongByPath(const std::string& relFile, int tuneIndexInFile = 0);
  void closeSong();
  void rebuildScoreLayout();
  void toggleMarkOnNote(int16_t noteIndex);
  void applyTransposeDelta(int deltaSemitones);

  // Wi-Fi & read-only server sync
  void beginSync();
  void releaseMemoryForNetwork();
  void launchWifiPicker(bool autoConnect);
  void onWifiChosen(bool connected);
  void doJoinWifi();
  void doRunSync();
  void paintSyncProgressNow(const char* headline, const char* detail, int done, int total);
  void showNotice(const char* headline, std::string body);

  // Input routing
  void handleBrowserInput();
  void handleScoreInput();
  void handleOptionsInput();
  void handleNoticeInput();
  void executeTouchAction(int action, int param);

  // Rendering helpers
  void renderBrowser();
  void renderScore();
  void renderOptions();
  void renderSyncing();
  void renderNotice();
  void addTouchBox(int x, int y, int w, int h, int action, int param = 0);
  bool hitTouchBoxes(int tx, int ty, int& actionOut, int& paramOut) const;

  // State
  View view_ = View::Browser;
  View optionsReturnView_ = View::Browser;
  Tab tab_ = Tab::Favorites;
  std::string activeCategory_;  // Non-empty when drilled into a category from Categories tab

  recorder::Config cfg_{};
  recorder::SongLibrary songs_;
  std::vector<std::string> recentFiles_;
  std::vector<recorder::CategorySummary> categories_;
  recorder::PsramVec<int> filteredSongIndices_;  // Indices into songs_ for current tab/category

  int browserPage_ = 0;
  int browserSelected_ = 0;

  // Active tune state
  std::string currentFile_;
  std::string currentAbcRaw_;
  std::vector<recorder::TuneHeaderEntry> fileTunes_;
  int currentTuneIdxInFile_ = 0;
  int transposeSemitones_ = 0;
  recorder::Tune currentTune_{};
  recorder::ScoreLayout layout_{};
  std::vector<int16_t> markedNotes_;
  int scorePage_ = 0;
  int selectedHitIdx_ = -1;

  // Options state
  int optionsSelected_ = 0;

  // Sync & notice state
  SyncStep syncStep_ = SyncStep::None;
  bool syncCancel_ = false;
  bool wifiStartedByUs_ = false;
  char syncHeadline_[48] = {};
  char syncDetail_[96] = {};
  int syncDone_ = 0;
  int syncTotal_ = 0;

  std::string noticeHeadline_;
  std::string noticeBody_;

  // Touch boxes emitted by the current screen render
  std::vector<TouchBox> touchBoxes_;
  bool flashOnNextPaint_ = false;

  // Swipe tracking on Score & Browser
  bool touchDown_ = false;
  int touchStartX_ = 0;
  int touchStartY_ = 0;
  int touchLastX_ = 0;
  int touchLastY_ = 0;
};
