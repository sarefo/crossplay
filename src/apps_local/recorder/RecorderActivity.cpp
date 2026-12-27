#include "RecorderActivity.h"

#include <BlePageTurner.h>
#include <FontCacheManager.h>
#include <HalMemory.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>
#include <ZipFile.h>
#include <esp_mac.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "../../CrossPointSettings.h"
#include "../../SilentRestart.h"
#include "../../WifiCredentialStore.h"
#include "../../activities/ActivityManager.h"
#include "../../activities/network/WifiSelectionActivity.h"
#include "../../network/HttpDownloader.h"
#include "../../network/WifiPowerSaveGuard.h"
#include "../Shelf.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxFonts.h"
#include "DevMode.h"
#include "RecorderRender.h"

namespace {

constexpr const char* kTag = "REC";
constexpr int kHeaderH = 38;
constexpr int kBrowserTabH = 34;
constexpr int kFooterH = 34;
constexpr int kSwipeMinPx = 44;

// Touch action IDs
enum Action : int {
  kActNone = 0,
  kActResume = 1,
  kActSync = 2,
  kActOptions = 3,
  kActTab = 4,
  kActRow = 5,
  kActPrevPage = 6,
  kActNextPage = 7,
  kActCatBack = 8,
  kActScoreBack = 9,
  kActCycleSystem = 10,
  kActCycleFingering = 11,
  kActToggleRef = 12,
  kActOptRow = 13,
  kActOptDone = 14,
  kActTransposeMinus = 15,
  kActTransposePlus = 16,
  kActNoticeOk = 17,
};

// Respect the user's chosen landscape direction (CW vs CCW); default to CCW
// (native panel orientation, matching Mahjong/Solitaire) when reading in portrait.
GfxRenderer::Orientation desiredOrientation() {
  return SETTINGS.orientation == CrossPointSettings::ORIENTATION::LANDSCAPE_CW
             ? GfxRenderer::Orientation::LandscapeClockwise
             : GfxRenderer::Orientation::LandscapeCounterClockwise;
}

std::string truncateToWidth(GfxRenderer& r, const int fontId, const std::string& text, const int maxW) {
  if (r.getTextWidth(fontId, text.c_str()) <= maxW) return text;
  std::string s = text;
  while (s.size() > 3) {
    s.pop_back();
    // Avoid cutting in the middle of a UTF-8 multibyte sequence.
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back();
    const std::string cand = s + "...";
    if (r.getTextWidth(fontId, cand.c_str()) <= maxW) return cand;
  }
  return "...";
}

void drawHeaderChip(GfxRenderer& r, const int x, const int y, const int w, const int h, const char* label,
                    const bool filled) {
  if (filled) {
    r.fillRoundedRect(x, y, w, h, 4, Color::White);
  } else {
    r.drawRoundedRect(x, y, w, h, 1, 4, false);
  }
  const int font = toybox::kTileFontId;
  const int tw = r.getTextWidth(font, label);
  toybox::drawCapsCentered(r, font, x + (w - tw) / 2, y, h, label, filled);
}

int headerChipWidth(GfxRenderer& r, const char* label, const int minW = 36) {
  return std::max(minW, r.getTextWidth(toybox::kTileFontId, label) + 14);
}

void drawPillButton(GfxRenderer& r, const int x, const int y, const int w, const int h, const char* label,
                    const bool filled) {
  if (filled) {
    r.fillRoundedRect(x, y, w, h, 5, Color::Black);
  } else {
    r.fillRoundedRect(x, y, w, h, 5, Color::White);
    r.drawRoundedRect(x, y, w, h, 2, 5, true);
  }
  const int font = toybox::kReadingBoldFontId;
  const int tw = r.getTextWidth(font, label);
  toybox::drawCapsCentered(r, font, x + (w - tw) / 2, y, h, label, !filled);
}

}  // namespace

std::unique_ptr<Activity> RecorderActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<RecorderActivity>(renderer, mappedInput);
}

uint32_t RecorderActivity::surfaceMeaning() const {
  uint32_t h = paintclock::mixMeaning(paintclock::kMeaningSeed, static_cast<uint32_t>(view_));
  h = paintclock::mixMeaning(h, static_cast<uint32_t>(desiredOrientation()));
  h = paintclock::mixMeaning(h, static_cast<uint32_t>(tab_));
  h = paintclock::mixMeaning(h, static_cast<uint32_t>(browserPage_));
  h = paintclock::mixMeaning(h, static_cast<uint32_t>(scorePage_));
  h = paintclock::mixMeaning(h, static_cast<uint32_t>(cfg_.system));
  return paintclock::mixMeaning(h, static_cast<uint32_t>(cfg_.fingeringMode));
}

void RecorderActivity::onEnter() {
  Activity::onEnter();
  renderer.setOrientation(desiredOrientation());
  toybox::ensureFonts(renderer);

  recorder::loadConfig(cfg_);
  reloadLibrary();

  // Default to Favorites if there are favorites; otherwise Categories or All.
  bool hasFavs = false;
  for (size_t i = 0; i < songs_.size(); ++i) {
    if (songs_.record(i).favorite) {
      hasFavs = true;
      break;
    }
  }
  tab_ = hasFavs ? Tab::Favorites : (songs_.empty() ? Tab::All : Tab::Categories);
  activeCategory_.clear();
  browserPage_ = 0;
  browserSelected_ = 0;
  rebuildVisibleList();

  view_ = View::Browser;
  flashOnNextPaint_ = true;
  requestUpdate();
}

void RecorderActivity::onExit() {
  recorder::saveConfig(cfg_);
  closeSong();
  songs_.clear();
  categories_.clear();
  filteredSongIndices_.clear();
  recentFiles_.clear();

  if (wifiStartedByUs_ && WiFi.getMode() != WIFI_MODE_NULL && !devmode::holdsRadio()) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  Activity::onExit();
}

// --- Library & Filtering ----------------------------------------------------

void RecorderActivity::reloadLibrary() {
  recorder::loadLibrary(songs_, recentFiles_);
  categories_ = recorder::buildCategories(songs_);
  rebuildVisibleList();
}

void RecorderActivity::rebuildVisibleList() {
  filteredSongIndices_.clear();
  if (tab_ == Tab::Categories && activeCategory_.empty()) {
    clampBrowserPaging();
    return;
  }

  if (tab_ == Tab::Recent) {
    for (const std::string& rf : recentFiles_) {
      const int idx = songs_.findByFile(rf.c_str());
      if (idx >= 0) filteredSongIndices_.push_back(idx);
    }
    clampBrowserPaging();
    return;
  }

  for (size_t i = 0; i < songs_.size(); ++i) {
    const recorder::SongRecord& rec = songs_.record(i);
    if (tab_ == Tab::Favorites) {
      if (rec.favorite) filteredSongIndices_.push_back(static_cast<int>(i));
    } else if (tab_ == Tab::Practice) {
      if (rec.status == recorder::PracticeStatus::NeedsPractice ||
          rec.status == recorder::PracticeStatus::Practicing) {
        filteredSongIndices_.push_back(static_cast<int>(i));
      }
    } else if (tab_ == Tab::Categories) {
      if (activeCategory_ == songs_.category(i)) filteredSongIndices_.push_back(static_cast<int>(i));
    } else {
      filteredSongIndices_.push_back(static_cast<int>(i));
    }
  }
  clampBrowserPaging();
}

int RecorderActivity::visibleItemCount() const {
  if (tab_ == Tab::Categories && activeCategory_.empty()) {
    return static_cast<int>(categories_.size());
  }
  return static_cast<int>(filteredSongIndices_.size());
}

int RecorderActivity::totalBrowserPages() const {
  const int n = visibleItemCount();
  return std::max(1, (n + kRowsPerPage - 1) / kRowsPerPage);
}

void RecorderActivity::clampBrowserPaging() {
  const int pages = totalBrowserPages();
  if (browserPage_ >= pages) browserPage_ = pages - 1;
  if (browserPage_ < 0) browserPage_ = 0;
  const int n = visibleItemCount();
  const int onPage = std::min(kRowsPerPage, std::max(0, n - browserPage_ * kRowsPerPage));
  if (browserSelected_ >= onPage) browserSelected_ = std::max(0, onPage - 1);
}

// --- Tune Loading & Layout --------------------------------------------------

bool RecorderActivity::openSongByPath(const std::string& relFile, const int tuneIndexInFile) {
  const std::string sdPath = recorder::songSdPath(relFile);
  std::string raw;
  // Cap at 512 KB (even the massive 670_songs.abc multi-tune file fits comfortably in PSRAM).
  if (!Storage.readFileToString(kTag, sdPath, 512 * 1024, raw)) {
    showNotice("TUNE NOT ON CARD", "Could not read " + relFile + ". Tap SYNC to download it.");
    return false;
  }

  std::vector<recorder::TuneHeaderEntry> tunes = recorder::listTunesInAbc(raw, 128);
  const int idx = std::max(0, std::min(static_cast<int>(tunes.size()) - 1, tuneIndexInFile));
  recorder::Tune parsed{};
  if (!recorder::parseAbc(raw, parsed, idx)) {
    showNotice("UNREADABLE ABC", "Could not parse notation in " + relFile + ".");
    return false;
  }

  // Fallback title from library manifest if ABC has no T: line.
  if (parsed.title.empty()) {
    const int idxByFile = songs_.findByFile(relFile.c_str());
    if (idxByFile >= 0) parsed.title = songs_.name(static_cast<size_t>(idxByFile));
    if (parsed.title.empty()) parsed.title = relFile;
  }

  currentFile_ = relFile;
  currentAbcRaw_ = std::move(raw);
  fileTunes_ = std::move(tunes);
  currentTuneIdxInFile_ = idx;
  transposeSemitones_ = 0;
  currentTune_ = std::move(parsed);
  markedNotes_ = recorder::loadMarksForSong(relFile);
  scorePage_ = 0;
  selectedHitIdx_ = -1;

  std::snprintf(cfg_.lastSong, sizeof(cfg_.lastSong), "%s", relFile.c_str());
  recorder::saveConfig(cfg_);
  recorder::recordRecentlyOpened(relFile, recentFiles_);

  rebuildScoreLayout();
  view_ = View::Score;
  flashOnNextPaint_ = true;
  requestUpdate();
  return true;
}

void RecorderActivity::closeSong() {
  currentFile_.clear();
  currentAbcRaw_.clear();
  fileTunes_.clear();
  currentTune_ = recorder::Tune{};
  layout_ = recorder::ScoreLayout{};
  markedNotes_.clear();
  selectedHitIdx_ = -1;
}

void RecorderActivity::rebuildScoreLayout() {
  recorder::RenderOptions opts{};
  opts.system = cfg_.system;
  opts.fingeringMode = cfg_.fingeringMode;
  opts.diffHints = cfg_.diffHints;
  opts.showChords = cfg_.showChords;
  opts.showRefRow = cfg_.showRefRow;

  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();
  layout_ = recorder::computeScoreLayout(currentTune_, 0, kHeaderH, static_cast<int16_t>(sw),
                                         static_cast<int16_t>(sh - kHeaderH), opts, markedNotes_);
  if (scorePage_ >= layout_.pageCount) scorePage_ = std::max(0, layout_.pageCount - 1);
  selectedHitIdx_ = -1;
}

void RecorderActivity::toggleMarkOnNote(const int16_t noteIndex) {
  if (noteIndex < 0) return;
  auto it = std::find(markedNotes_.begin(), markedNotes_.end(), noteIndex);
  if (it != markedNotes_.end()) {
    markedNotes_.erase(it);
  } else {
    markedNotes_.push_back(noteIndex);
  }
  recorder::saveLocalMarksForSong(currentFile_, markedNotes_);
  const int keepPage = scorePage_;
  rebuildScoreLayout();
  scorePage_ = std::min(keepPage, std::max(0, layout_.pageCount - 1));
}

void RecorderActivity::applyTransposeDelta(const int deltaSemitones) {
  if (currentAbcRaw_.empty()) return;
  const int next = std::max(-6, std::min(6, transposeSemitones_ + deltaSemitones));
  if (next == transposeSemitones_) return;
  transposeSemitones_ = next;

  // Re-parse cleanly from raw ABC then transpose once to avoid cumulative spelling drift.
  recorder::Tune fresh{};
  if (recorder::parseAbc(currentAbcRaw_, fresh, currentTuneIdxInFile_)) {
    if (fresh.title.empty()) fresh.title = currentTune_.title;
    if (transposeSemitones_ != 0) recorder::transposeTune(fresh, transposeSemitones_);
    currentTune_ = std::move(fresh);
    rebuildScoreLayout();
  }
}

// --- Wi-Fi & Read-Only Server Sync ------------------------------------------

void RecorderActivity::releaseMemoryForNetwork() {
  closeSong();
  songs_.clear();
  std::vector<recorder::CategorySummary>().swap(categories_);
  recorder::PsramVec<int>().swap(filteredSongIndices_);
  std::vector<std::string>().swap(recentFiles_);
  if (auto* fcm = renderer.getFontCacheManager()) {
    fcm->releaseSdFontCaches();
    fcm->clearCache();
  }
}

void RecorderActivity::beginSync() {
  bleturner::stopNow(2000);
  releaseMemoryForNetwork();
  syncCancel_ = false;
  syncDone_ = 0;
  syncTotal_ = 0;

  if (WiFi.status() == WL_CONNECTED) {
    std::snprintf(syncHeadline_, sizeof(syncHeadline_), "SYNCING LIBRARY");
    std::snprintf(syncDetail_, sizeof(syncDetail_), "Checking sarefo/Recorder...");
    view_ = View::Syncing;
    syncStep_ = SyncStep::RunSync;
    requestUpdate();
    return;
  }

  if (!devmode::holdsRadio()) {
    WIFI_STORE.loadFromFile();
    std::optional<WifiCredential> cred;
    const std::string lastSsid = WIFI_STORE.getLastConnectedSsid();
    if (!lastSsid.empty()) cred = WIFI_STORE.findCredential(lastSsid);
    if (!cred.has_value() && WIFI_STORE.getCredentialCount() > 0) cred = WIFI_STORE.getCredentialAt(0);
    if (cred.has_value()) {
      std::snprintf(syncHeadline_, sizeof(syncHeadline_), "CONNECTING WI-FI");
      std::snprintf(syncDetail_, sizeof(syncDetail_), "%s", cred->ssid.c_str());
      view_ = View::Syncing;
      syncStep_ = SyncStep::JoinWifi;
      requestUpdate();
      return;
    }
  }

  launchWifiPicker(/*autoConnect=*/false);
}

void RecorderActivity::launchWifiPicker(const bool autoConnect) {
  wifiStartedByUs_ = true;
  WiFi.mode(WIFI_STA);
  // WifiSelectionActivity is portrait; temporarily switch so picker renders cleanly.
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput, autoConnect),
                         [this](const ActivityResult& result) { onWifiChosen(!result.isCancelled); });
}

void RecorderActivity::onWifiChosen(const bool connected) {
  renderer.setOrientation(desiredOrientation());
  if (!connected) {
    reloadLibrary();
    view_ = View::Browser;
    flashOnNextPaint_ = true;
    requestUpdate();
    return;
  }
  std::snprintf(syncHeadline_, sizeof(syncHeadline_), "SYNCING LIBRARY");
  std::snprintf(syncDetail_, sizeof(syncDetail_), "Checking sarefo/Recorder...");
  view_ = View::Syncing;
  syncStep_ = SyncStep::RunSync;
  flashOnNextPaint_ = true;
  requestUpdate();
}

void RecorderActivity::doJoinWifi() {
  WIFI_STORE.loadFromFile();
  std::optional<WifiCredential> cred;
  const std::string lastSsid = WIFI_STORE.getLastConnectedSsid();
  if (!lastSsid.empty()) cred = WIFI_STORE.findCredential(lastSsid);
  if (!cred.has_value() && WIFI_STORE.getCredentialCount() > 0) cred = WIFI_STORE.getCredentialAt(0);
  if (!cred.has_value()) {
    launchWifiPicker(/*autoConnect=*/false);
    return;
  }

  struct DevModeYield {
    DevModeYield() { devmode::pause(); }
    ~DevModeYield() { devmode::resume(); }
  };

  {
    DevModeYield yield;
    wifiStartedByUs_ = true;
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false);
    delay(100);
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    uint8_t mac[6] = {};
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
      char hostname[sizeof("CrossPlay-") + 12];
      std::snprintf(hostname, sizeof(hostname), "CrossPlay-%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3],
                    mac[4], mac[5]);
      WiFi.setHostname(hostname);
    }
    WiFi.begin(cred->ssid.c_str(), cred->password.empty() ? nullptr : cred->password.c_str());

    const unsigned long deadline = millis() + 15000;
    while (static_cast<long>(deadline - millis()) > 0) {
      if (WiFi.status() == WL_CONNECTED) {
        const unsigned long ipDeadline = millis() + 2000;
        while (WiFi.localIP() == IPAddress(0, 0, 0, 0) && static_cast<long>(ipDeadline - millis()) > 0) {
          mappedInput.update();
          if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
            WiFi.disconnect(true);
            WiFi.mode(WIFI_OFF);
            reloadLibrary();
            view_ = View::Browser;
            requestUpdate();
            return;
          }
          delay(50);
        }
        delay(250);
        WIFI_STORE.setLastConnectedSsid(cred->ssid);
        std::snprintf(syncHeadline_, sizeof(syncHeadline_), "SYNCING LIBRARY");
        std::snprintf(syncDetail_, sizeof(syncDetail_), "Checking sarefo/Recorder...");
        syncStep_ = SyncStep::RunSync;
        requestUpdate();
        return;
      }
      mappedInput.update();
      if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
        reloadLibrary();
        view_ = View::Browser;
        requestUpdate();
        return;
      }
      delay(80);
    }
    WiFi.disconnect(false);
    delay(100);
  }

  launchWifiPicker(/*autoConnect=*/false);
}

void RecorderActivity::paintSyncProgressNow(const char* headline, const char* detail, const int done, const int total) {
  {
    RenderLock lock(*this);
    std::snprintf(syncHeadline_, sizeof(syncHeadline_), "%s", headline);
    std::snprintf(syncDetail_, sizeof(syncDetail_), "%s", detail);
    syncDone_ = done;
    syncTotal_ = total;
  }
  requestUpdate(true);
}

void RecorderActivity::doRunSync() {
  Storage.mkdir(recorder::kBaseDir, true);
  Storage.mkdir(recorder::kAbcDir, true);

  const auto dramStart = HalMemory::getInternalHeap();
  const auto psramStart = HalMemory::getPsramHeap();
  LOG_INF(kTag, "sync start: dram=%u (maxblk=%u) psram=%u", static_cast<unsigned>(dramStart.freeBytes),
          static_cast<unsigned>(dramStart.largestBlockBytes), static_cast<unsigned>(psramStart.freeBytes));

  if (dramStart.freeBytes < 35000 || dramStart.largestBlockBytes < 20000) {
    LOG_ERR(kTag, "sync aborted: low internal DRAM (%u free, %u maxblk)", static_cast<unsigned>(dramStart.freeBytes),
            static_cast<unsigned>(dramStart.largestBlockBytes));
    {
      RenderLock lock(*this);
      reloadLibrary();
      noticeHeadline_ = "LOW MEMORY";
      noticeBody_ = "Not enough free memory to sync right now. Leave Recorder and open it again.";
      view_ = View::Notice;
      flashOnNextPaint_ = true;
    }
    requestUpdate(true);
    return;
  }

  // Keep Wi-Fi out of modem sleep for the full sync session instead of letting
  // the radio sleep and re-enable PHY between every single tune download.
  WifiPowerSaveGuard psGuard;

  auto pumpCancel = [this](const size_t, const size_t) {
    mappedInput.update();
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) || mappedInput.wasHomeGesture()) {
      syncCancel_ = true;
    }
  };

  auto finishNotice = [this](const char* headline, std::string body) {
    {
      RenderLock lock(*this);
      reloadLibrary();
      noticeHeadline_ = headline;
      noticeBody_ = std::move(body);
      view_ = View::Notice;
      flashOnNextPaint_ = true;
    }
    requestUpdate(true);
  };

  // Step 1: Fetch remote abc-file-list.js to temp file on SD (minimal DRAM footprint).
  constexpr const char* kManifestJsTmp = "/recorder/.manifest_js.tmp";
  paintSyncProgressNow("SYNCING LIBRARY", "Fetching tune list from GitHub Pages...", 0, 0);

  auto err = HttpDownloader::downloadToFile(recorder::kManifestUrlPrimary, kManifestJsTmp, pumpCancel, &syncCancel_);
  bool useFallbackBase = false;
  if (err != HttpDownloader::OK && !syncCancel_) {
    paintSyncProgressNow("SYNCING LIBRARY", "Trying raw.githubusercontent.com...", 0, 0);
    err = HttpDownloader::downloadToFile(recorder::kManifestUrlFallback, kManifestJsTmp, pumpCancel, &syncCancel_);
    useFallbackBase = true;
  }

  if (syncCancel_) {
    Storage.remove(kManifestJsTmp);
    finishNotice("SYNC STOPPED", "Cancelled before downloading tunes.");
    return;
  }
  if (err != HttpDownloader::OK) {
    Storage.remove(kManifestJsTmp);
    finishNotice("SYNC FAILED", "Could not reach sarefo/Recorder. Check Wi-Fi and try again.");
    return;
  }

  recorder::SongLibrary remoteSongs;
  const bool parsedManifest = recorder::parseAbcFileListFromFile(kManifestJsTmp, remoteSongs);
  Storage.remove(kManifestJsTmp);
  if (!parsedManifest || remoteSongs.empty()) {
    finishNotice("SYNC FAILED", "Server tune list could not be parsed.");
    return;
  }

  // Step 2: Pull read-only user-data.json (favorites, practice status, recent, remote red marks).
  bool userDataOk = false;
  if (!syncCancel_) {
    paintSyncProgressNow("SYNCING LIBRARY", "Pulling favorites & practice status...", 0, 0);
    constexpr const char* kUserJsonTmp = "/recorder/.userdata_json.tmp";
    if (HttpDownloader::downloadToFile(recorder::kUserDataUrl, kUserJsonTmp, pumpCancel, &syncCancel_) ==
        HttpDownloader::OK) {
      userDataOk = recorder::extractUserDataFromFile(kUserJsonTmp);
    }
    Storage.remove(kUserJsonTmp);
  }

  // Step 3: Load existing local manifest (PSRAM, sorted by file) and diff via two-pointer merge.
  // Zero std::unordered_map / std::unordered_set allocations in internal DRAM.
  recorder::SongLibrary localSongs;
  recorder::loadManifestSorted(localSongs);

  const size_t rN = remoteSongs.size();
  const size_t lN = localSongs.size();
  recorder::PsramVec<uint8_t> remoteSynced(rN, 0);
  recorder::PsramVec<uint8_t> localKeep(lN, 0);
  recorder::PsramVec<uint32_t> toDownload;
  toDownload.reserve(rN);

  size_t ri = 0;
  size_t li = 0;
  while (ri < rN || li < lN) {
    if (li < lN && (ri >= rN || std::strcmp(localSongs.file(li), remoteSongs.file(ri)) < 0)) {
      if (localSongs.hash(li)[0] == '\0') {
        // User-added local file not tracked by server: always preserve!
        localKeep[li] = 1;
      } else {
        // Previously synced file removed on server: clean up locally.
        Storage.remove(recorder::songSdPath(localSongs.file(li)).c_str());
      }
      ++li;
    } else if (ri < rN && (li >= lN || std::strcmp(remoteSongs.file(ri), localSongs.file(li)) < 0)) {
      toDownload.push_back(static_cast<uint32_t>(ri));
      ++ri;
    } else {
      const char* rHash = remoteSongs.hash(ri);
      const char* lHash = localSongs.hash(li);
      const bool fileExists = Storage.exists(recorder::songSdPath(remoteSongs.file(ri)).c_str());
      if (fileExists && rHash[0] != '\0' && std::strcmp(lHash, rHash) == 0) {
        remoteSynced[ri] = 1;
      } else {
        toDownload.push_back(static_cast<uint32_t>(ri));
        if (fileExists) localKeep[li] = 1;
      }
      ++ri;
      ++li;
    }
  }

  const auto dramAfterDiff = HalMemory::getInternalHeap();
  LOG_INF(kTag, "sync diff: remote=%u local=%u toDownload=%u dram=%u (maxblk=%u)", static_cast<unsigned>(rN),
          static_cast<unsigned>(lN), static_cast<unsigned>(toDownload.size()),
          static_cast<unsigned>(dramAfterDiff.freeBytes), static_cast<unsigned>(dramAfterDiff.largestBlockBytes));

  auto flushCheckpoint = [&]() { recorder::saveSyncedManifest(remoteSongs, remoteSynced, localSongs, localKeep); };

  // Step 4: Download new & updated .abc files (single compressed bundle when many tunes need updating,
  // per-file incremental HTTPS when only a few changed).
  const char* baseUrl = useFallbackBase ? recorder::kAbcBaseUrlFallback : recorder::kAbcBaseUrlPrimary;
  const int initialToDownload = static_cast<int>(toDownload.size());
  int downloaded = 0;
  int failed = 0;

  constexpr size_t kBulkBundleThreshold = 16;
  if (toDownload.size() >= kBulkBundleThreshold && !syncCancel_) {
    constexpr const char* kBundleTmp = "/recorder/.bundle.zip.tmp";
    paintSyncProgressNow("SYNCING LIBRARY", "Downloading tune bundle...", 0, 0);
    const char* primaryBundle = useFallbackBase ? recorder::kBundleUrlFallback : recorder::kBundleUrlPrimary;
    const char* altBundle = useFallbackBase ? recorder::kBundleUrlPrimary : recorder::kBundleUrlFallback;
    auto berr = HttpDownloader::downloadToFile(primaryBundle, kBundleTmp, pumpCancel, &syncCancel_);
    if (berr != HttpDownloader::OK && !syncCancel_) {
      berr = HttpDownloader::downloadToFile(altBundle, kBundleTmp, pumpCancel, &syncCancel_);
    }
    if (berr == HttpDownloader::OK && !syncCancel_) {
      const std::string bundlePath(kBundleTmp);
      ZipFile zip(bundlePath);
      if (zip.open()) {
        LOG_INF(kTag, "sync bundle opened; unpacking %u tunes", static_cast<unsigned>(toDownload.size()));
        recorder::PsramVec<uint32_t> remainingQueue;
        remainingQueue.reserve(toDownload.size());
        const int bundleTotal = static_cast<int>(toDownload.size());
        unsigned long lastPaintMs = 0;

        for (int q = 0; q < bundleTotal; ++q) {
          mappedInput.update();
          if (mappedInput.wasReleased(MappedInputManager::Button::Back) || mappedInput.wasHomeGesture()) {
            syncCancel_ = true;
          }
          if (syncCancel_) break;

          const uint32_t rIdx = toDownload[static_cast<size_t>(q)];
          const char* rFile = remoteSongs.file(rIdx);
          const char* rName = remoteSongs.name(rIdx);
          const unsigned long now = millis();
          if (q == 0 || (now - lastPaintMs) >= 600 || q + 1 == bundleTotal) {
            char detail[96];
            std::snprintf(detail, sizeof(detail), "%d / %d  %s", q + 1, bundleTotal, rName);
            paintSyncProgressNow("UNPACKING TUNES", detail, q + 1, bundleTotal);
            lastPaintMs = now;
          }

          size_t outSize = 0;
          uint8_t* raw = zip.readFileToMemory(rFile, &outSize, false);
          if (raw && outSize > 0) {
            const std::string destPath = recorder::songSdPath(rFile);
            recorder::ensureParentDirs(destPath);
            constexpr const char* kTuneTmp = "/recorder/.tune.tmp";
            bool wroteOk = false;
            HalFile outF;
            if (Storage.openFileForWrite(kTag, kTuneTmp, outF)) {
              wroteOk = (outF.write(raw, outSize) == outSize);
              outF.close();
            }
            std::free(raw);
            if (wroteOk && Storage.replaceFile(kTuneTmp, destPath.c_str())) {
              remoteSynced[rIdx] = 1;
              ++downloaded;
              if (downloaded % 50 == 0) flushCheckpoint();
            } else {
              Storage.remove(kTuneTmp);
              remainingQueue.push_back(rIdx);
            }
          } else {
            if (raw) std::free(raw);
            remainingQueue.push_back(rIdx);
          }
        }
        zip.close();
        if (!syncCancel_) {
          toDownload.swap(remainingQueue);
        } else {
          toDownload.clear();
        }
        const auto d = HalMemory::getInternalHeap();
        LOG_INF(kTag, "sync bundle done: unpacked=%d remaining=%u dram=%u (maxblk=%u)", downloaded,
                static_cast<unsigned>(toDownload.size()), static_cast<unsigned>(d.freeBytes),
                static_cast<unsigned>(d.largestBlockBytes));
      }
    }
    Storage.remove(kBundleTmp);
  }

  const int totalQueue = static_cast<int>(toDownload.size());
  unsigned long lastPaintMs = 0;

  for (int q = 0; q < totalQueue; ++q) {
    mappedInput.update();
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) || mappedInput.wasHomeGesture()) {
      syncCancel_ = true;
    }
    if (syncCancel_) break;

    const uint32_t rIdx = toDownload[static_cast<size_t>(q)];
    const char* rFile = remoteSongs.file(rIdx);
    const char* rName = remoteSongs.name(rIdx);
    const unsigned long now = millis();
    if (q == 0 || (now - lastPaintMs) >= 600 || q + 1 == totalQueue) {
      char detail[96];
      std::snprintf(detail, sizeof(detail), "%d / %d  %s", q + 1, totalQueue, rName);
      paintSyncProgressNow("DOWNLOADING TUNES", detail, q + 1, totalQueue);
      lastPaintMs = now;
    }

    const std::string destPath = recorder::songSdPath(rFile);
    recorder::ensureParentDirs(destPath);
    const std::string tmpPath = "/recorder/.tune.tmp";
    const std::string encPath = recorder::urlEncodePath(rFile);
    const std::string url = std::string(baseUrl) + encPath;

    auto derr = HttpDownloader::downloadToFile(url, tmpPath, pumpCancel, &syncCancel_);
    if (derr == HttpDownloader::HTTP_ERROR && !syncCancel_) {
      const char* altBase = useFallbackBase ? recorder::kAbcBaseUrlPrimary : recorder::kAbcBaseUrlFallback;
      derr = HttpDownloader::downloadToFile(std::string(altBase) + encPath, tmpPath, pumpCancel, &syncCancel_);
    }
    if (derr == HttpDownloader::OK) {
      if (Storage.replaceFile(tmpPath.c_str(), destPath.c_str())) {
        remoteSynced[rIdx] = 1;
        ++downloaded;
        if (downloaded % 20 == 0) {
          flushCheckpoint();
          const auto d = HalMemory::getInternalHeap();
          LOG_INF(kTag, "sync checkpoint %d/%d: dram=%u (maxblk=%u)", downloaded, totalQueue,
                  static_cast<unsigned>(d.freeBytes), static_cast<unsigned>(d.largestBlockBytes));
        }
      } else {
        Storage.remove(tmpPath.c_str());
        ++failed;
      }
    } else {
      Storage.remove(tmpPath.c_str());
      if (syncCancel_) break;
      ++failed;
      // If 5 consecutive downloads fail right away, bail cleanly instead of grinding 690 timeouts.
      if (failed >= 5 && downloaded == 0) break;
    }
    delay(15);
  }

  flushCheckpoint();
  remoteSongs.clear();
  localSongs.clear();

  const int upToDate = static_cast<int>(rN) - initialToDownload;
  char summary[220];
  if (syncCancel_) {
    std::snprintf(summary, sizeof(summary),
                  "Stopped early. Saved %d new/updated tunes (%d already up to date). Tap SYNC again to resume.",
                  downloaded, upToDate);
    finishNotice("SYNC PAUSED", summary);
  } else {
    std::snprintf(summary, sizeof(summary), "%d downloaded, %d up to date%s%s. %s", downloaded, upToDate,
                  failed > 0 ? ", " : "", failed > 0 ? (std::to_string(failed) + " failed").c_str() : "",
                  userDataOk ? "Favorites & marks synced." : "User data unchanged.");
    finishNotice("SYNC COMPLETE", summary);
  }
}

void RecorderActivity::showNotice(const char* headline, std::string body) {
  noticeHeadline_ = headline;
  noticeBody_ = std::move(body);
  view_ = View::Notice;
  flashOnNextPaint_ = true;
  requestUpdate();
}

// --- Input Loop -------------------------------------------------------------

void RecorderActivity::loop() {
  // Deferred sync step: runs right after the Syncing screen paints so the glass never looks frozen.
  if (view_ == View::Syncing && syncStep_ != SyncStep::None) {
    const SyncStep step = syncStep_;
    syncStep_ = SyncStep::None;
    if (step == SyncStep::JoinWifi) {
      doJoinWifi();
    } else if (step == SyncStep::RunSync) {
      doRunSync();
    }
    return;
  }

  switch (view_) {
    case View::Browser:
      handleBrowserInput();
      break;
    case View::Score:
      handleScoreInput();
      break;
    case View::Options:
      handleOptionsInput();
      break;
    case View::Notice:
      handleNoticeInput();
      break;
    case View::Syncing:
      if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
        syncCancel_ = true;
      }
      break;
  }
}

void RecorderActivity::handleBrowserInput() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (tab_ == Tab::Categories && !activeCategory_.empty()) {
      activeCategory_.clear();
      browserPage_ = 0;
      browserSelected_ = 0;
      rebuildVisibleList();
      requestUpdate();
    } else {
      shelf::leave(renderer, mappedInput);
    }
    return;
  }

  const int n = visibleItemCount();
  const int onPage = std::min(kRowsPerPage, std::max(0, n - browserPage_ * kRowsPerPage));

  if (mappedInput.wasReleased(MappedInputManager::Button::Up) ||
      mappedInput.wasReleased(MappedInputManager::Button::NavPrevious)) {
    if (browserSelected_ > 0) {
      --browserSelected_;
      requestUpdate();
    } else if (browserPage_ > 0) {
      --browserPage_;
      browserSelected_ = kRowsPerPage - 1;
      clampBrowserPaging();
      requestUpdate();
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Down) ||
      mappedInput.wasReleased(MappedInputManager::Button::NavNext)) {
    if (browserSelected_ + 1 < onPage) {
      ++browserSelected_;
      requestUpdate();
    } else if (browserPage_ + 1 < totalBrowserPages()) {
      ++browserPage_;
      browserSelected_ = 0;
      requestUpdate();
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Left) ||
      mappedInput.wasReleased(MappedInputManager::Button::PageBack)) {
    if (browserPage_ > 0) {
      --browserPage_;
      browserSelected_ = 0;
      requestUpdate();
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Right) ||
      mappedInput.wasReleased(MappedInputManager::Button::PageForward)) {
    if (browserPage_ + 1 < totalBrowserPages()) {
      ++browserPage_;
      browserSelected_ = 0;
      requestUpdate();
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (onPage > 0) {
      executeTouchAction(kActRow, browserPage_ * kRowsPerPage + browserSelected_);
    } else if (songs_.empty()) {
      beginSync();
    }
    return;
  }

  // Touch tap & horizontal swipe for paging.
  int tx = 0, ty = 0;
  if (mappedInput.wasScreenTouchPressed(tx, ty)) {
    touchDown_ = true;
    touchStartX_ = touchLastX_ = tx;
    touchStartY_ = touchLastY_ = ty;
  } else if (touchDown_ && mappedInput.isScreenTouchHeld(tx, ty)) {
    touchLastX_ = tx;
    touchLastY_ = ty;
  } else if (touchDown_) {
    touchDown_ = false;
    const int dx = touchLastX_ - touchStartX_;
    const int dy = touchLastY_ - touchStartY_;
    if (std::abs(dx) >= kSwipeMinPx && std::abs(dx) > std::abs(dy) * 2) {
      if (dx < 0 && browserPage_ + 1 < totalBrowserPages()) {
        ++browserPage_;
        browserSelected_ = 0;
        requestUpdate();
      } else if (dx > 0 && browserPage_ > 0) {
        --browserPage_;
        browserSelected_ = 0;
        requestUpdate();
      }
      return;
    }
  }

  if (mappedInput.wasScreenTapped(tx, ty)) {
    int action = 0, param = 0;
    if (hitTouchBoxes(tx, ty, action, param)) {
      executeTouchAction(action, param);
    }
  }
}

void RecorderActivity::handleScoreInput() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    view_ = View::Browser;
    flashOnNextPaint_ = true;
    requestUpdate();
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Right) ||
      mappedInput.wasReleased(MappedInputManager::Button::Down) ||
      mappedInput.wasReleased(MappedInputManager::Button::PageForward)) {
    if (scorePage_ + 1 < layout_.pageCount) {
      ++scorePage_;
      selectedHitIdx_ = -1;
      requestUpdate();
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Left) ||
      mappedInput.wasReleased(MappedInputManager::Button::Up) ||
      mappedInput.wasReleased(MappedInputManager::Button::PageBack)) {
    if (scorePage_ > 0) {
      --scorePage_;
      selectedHitIdx_ = -1;
      requestUpdate();
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    // Confirm cycles fingering mode (Off -> Marked -> Full -> Off) for quick hands-free use!
    executeTouchAction(kActCycleFingering, 0);
    return;
  }

  // Horizontal swipe turns pages in Score view.
  int tx = 0, ty = 0;
  if (mappedInput.wasScreenTouchPressed(tx, ty)) {
    touchDown_ = true;
    touchStartX_ = touchLastX_ = tx;
    touchStartY_ = touchLastY_ = ty;
  } else if (touchDown_ && mappedInput.isScreenTouchHeld(tx, ty)) {
    touchLastX_ = tx;
    touchLastY_ = ty;
  } else if (touchDown_) {
    touchDown_ = false;
    const int dx = touchLastX_ - touchStartX_;
    const int dy = touchLastY_ - touchStartY_;
    if (std::abs(dx) >= kSwipeMinPx && std::abs(dx) > std::abs(dy) * 2) {
      if (dx < 0 && scorePage_ + 1 < layout_.pageCount) {
        ++scorePage_;
        selectedHitIdx_ = -1;
        requestUpdate();
      } else if (dx > 0 && scorePage_ > 0) {
        --scorePage_;
        selectedHitIdx_ = -1;
        requestUpdate();
      }
      return;
    }
  }

  if (mappedInput.wasScreenTapped(tx, ty)) {
    int action = 0, param = 0;
    if (hitTouchBoxes(tx, ty, action, param)) {
      executeTouchAction(action, param);
      return;
    }

    // Hit-test individual notes on the score!
    const int hitIdx = recorder::hitTestNote(layout_, scorePage_, tx, ty);
    if (hitIdx >= 0) {
      const int16_t tappedNoteIdx = layout_.hits[hitIdx].noteIndex;
      if (cfg_.fingeringMode == recorder::FingeringMode::Off) {
        // In OFF mode (no inline diagrams), tapping previews the fingering card;
        // tapping the same note again toggles its mark.
        const bool wasSameNote =
            (selectedHitIdx_ >= 0 && selectedHitIdx_ < static_cast<int>(layout_.hits.size()) &&
             layout_.hits[selectedHitIdx_].noteIndex == tappedNoteIdx);
        if (wasSameNote) {
          toggleMarkOnNote(tappedNoteIdx);
          selectedHitIdx_ = -1;
          for (int i = 0; i < static_cast<int>(layout_.hits.size()); ++i) {
            if (layout_.hits[i].noteIndex == tappedNoteIdx && layout_.hits[i].pageIndex == scorePage_) {
              selectedHitIdx_ = i;
              break;
            }
          }
        } else {
          selectedHitIdx_ = hitIdx;
        }
      } else {
        // In MARKED and FULL modes, tapping directly toggles the note's mark in place
        // (matching the web app) with no extra popup card cluttering the sheet music.
        toggleMarkOnNote(tappedNoteIdx);
        selectedHitIdx_ = -1;
      }
      requestUpdate();
    } else if (selectedHitIdx_ >= 0) {
      // Tap empty space dismisses the enlarged fingering card.
      selectedHitIdx_ = -1;
      requestUpdate();
    }
  }
}

void RecorderActivity::handleOptionsInput() {
  const int maxRow = currentFile_.empty() ? 4 : (fileTunes_.size() > 1 ? 7 : 6);
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    executeTouchAction(kActOptDone, 0);
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Up)) {
    optionsSelected_ = (optionsSelected_ + maxRow) % (maxRow + 1);
    requestUpdate();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    optionsSelected_ = (optionsSelected_ + 1) % (maxRow + 1);
    requestUpdate();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Left) && !currentFile_.empty() && optionsSelected_ == 5) {
    applyTransposeDelta(-1);
    requestUpdate();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Right) && !currentFile_.empty() && optionsSelected_ == 5) {
    applyTransposeDelta(+1);
    requestUpdate();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    executeTouchAction(kActOptRow, optionsSelected_);
    return;
  }

  int tx = 0, ty = 0;
  if (mappedInput.wasScreenTapped(tx, ty)) {
    int action = 0, param = 0;
    if (hitTouchBoxes(tx, ty, action, param)) {
      executeTouchAction(action, param);
    }
  }
}

void RecorderActivity::handleNoticeInput() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    view_ = View::Browser;
    flashOnNextPaint_ = true;
    requestUpdate();
    return;
  }
  int tx = 0, ty = 0;
  if (mappedInput.wasScreenTapped(tx, ty)) {
    view_ = View::Browser;
    flashOnNextPaint_ = true;
    requestUpdate();
  }
}

void RecorderActivity::executeTouchAction(const int action, const int param) {
  switch (action) {
    case kActResume:
      if (cfg_.lastSong[0] != '\0') openSongByPath(cfg_.lastSong);
      break;
    case kActSync:
      beginSync();
      break;
    case kActOptions:
      optionsReturnView_ = view_;
      optionsSelected_ = 0;
      view_ = View::Options;
      requestUpdate();
      break;
    case kActTab:
      tab_ = static_cast<Tab>(param);
      activeCategory_.clear();
      browserPage_ = 0;
      browserSelected_ = 0;
      rebuildVisibleList();
      requestUpdate();
      break;
    case kActCatBack:
      activeCategory_.clear();
      browserPage_ = 0;
      browserSelected_ = 0;
      rebuildVisibleList();
      requestUpdate();
      break;
    case kActPrevPage:
      if (view_ == View::Browser && browserPage_ > 0) {
        --browserPage_;
        browserSelected_ = 0;
        requestUpdate();
      } else if (view_ == View::Score && scorePage_ > 0) {
        --scorePage_;
        selectedHitIdx_ = -1;
        requestUpdate();
      }
      break;
    case kActNextPage:
      if (view_ == View::Browser && browserPage_ + 1 < totalBrowserPages()) {
        ++browserPage_;
        browserSelected_ = 0;
        requestUpdate();
      } else if (view_ == View::Score && scorePage_ + 1 < layout_.pageCount) {
        ++scorePage_;
        selectedHitIdx_ = -1;
        requestUpdate();
      }
      break;
    case kActRow:
      if (tab_ == Tab::Categories && activeCategory_.empty()) {
        if (param >= 0 && param < static_cast<int>(categories_.size())) {
          activeCategory_ = categories_[param].name;
          browserPage_ = 0;
          browserSelected_ = 0;
          rebuildVisibleList();
          requestUpdate();
        }
      } else if (param >= 0 && param < static_cast<int>(filteredSongIndices_.size())) {
        const int songIdx = filteredSongIndices_[static_cast<size_t>(param)];
        if (songIdx >= 0 && songIdx < static_cast<int>(songs_.size())) {
          openSongByPath(songs_.file(static_cast<size_t>(songIdx)));
        }
      }
      break;
    case kActScoreBack:
      view_ = View::Browser;
      flashOnNextPaint_ = true;
      requestUpdate();
      break;
    case kActCycleSystem:
      cfg_.system = static_cast<recorder::FingeringSystem>((static_cast<int>(cfg_.system) + 1) % 3);
      recorder::saveConfig(cfg_);
      rebuildScoreLayout();
      requestUpdate();
      break;
    case kActCycleFingering:
      cfg_.fingeringMode = static_cast<recorder::FingeringMode>((static_cast<int>(cfg_.fingeringMode) + 1) % 3);
      recorder::saveConfig(cfg_);
      rebuildScoreLayout();
      requestUpdate();
      break;
    case kActToggleRef:
      cfg_.showRefRow = !cfg_.showRefRow;
      recorder::saveConfig(cfg_);
      rebuildScoreLayout();
      requestUpdate();
      break;
    case kActTransposeMinus:
      applyTransposeDelta(-1);
      requestUpdate();
      break;
    case kActTransposePlus:
      applyTransposeDelta(+1);
      requestUpdate();
      break;
    case kActOptRow:
      optionsSelected_ = param;
      if (param == 0) {
        cfg_.system = static_cast<recorder::FingeringSystem>((static_cast<int>(cfg_.system) + 1) % 3);
      } else if (param == 1) {
        cfg_.fingeringMode = static_cast<recorder::FingeringMode>((static_cast<int>(cfg_.fingeringMode) + 1) % 3);
      } else if (param == 2) {
        cfg_.diffHints = !cfg_.diffHints;
      } else if (param == 3) {
        cfg_.showRefRow = !cfg_.showRefRow;
      } else if (param == 4) {
        cfg_.showChords = !cfg_.showChords;
      } else if (param == 5 && !currentFile_.empty()) {
        // Tapping Transpose row resets to 0 if non-zero, else +1
        applyTransposeDelta(transposeSemitones_ != 0 ? -transposeSemitones_ : 1);
      } else if (param == 6 && !currentFile_.empty()) {
        markedNotes_.clear();
        recorder::saveLocalMarksForSong(currentFile_, markedNotes_);
      } else if (param == 7 && fileTunes_.size() > 1) {
        const int nextIdx = (currentTuneIdxInFile_ + 1) % static_cast<int>(fileTunes_.size());
        openSongByPath(currentFile_, nextIdx);
        return;
      }
      recorder::saveConfig(cfg_);
      if (!currentFile_.empty()) rebuildScoreLayout();
      requestUpdate();
      break;
    case kActOptDone:
      view_ = optionsReturnView_;
      if (view_ == View::Score && !currentFile_.empty()) rebuildScoreLayout();
      requestUpdate();
      break;
    case kActNoticeOk:
      view_ = View::Browser;
      flashOnNextPaint_ = true;
      requestUpdate();
      break;
    default:
      break;
  }
}

// --- Rendering --------------------------------------------------------------

void RecorderActivity::addTouchBox(const int x, const int y, const int w, const int h, const int action,
                                   const int param) {
  touchBoxes_.push_back(
      {static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(w), static_cast<int16_t>(h), action, param});
}

bool RecorderActivity::hitTouchBoxes(const int tx, const int ty, int& actionOut, int& paramOut) const {
  for (const TouchBox& b : touchBoxes_) {
    if (tx >= b.x && tx < b.x + b.w && ty >= b.y && ty < b.y + b.h) {
      actionOut = b.action;
      paramOut = b.param;
      return true;
    }
  }
  return false;
}

void RecorderActivity::render(RenderLock&&) {
  const GfxRenderer::Orientation want = desiredOrientation();
  if (renderer.getOrientation() != want) {
    renderer.setOrientation(want);
    flashOnNextPaint_ = true;
  }

  renderer.clearScreen();
  touchBoxes_.clear();

  switch (view_) {
    case View::Browser:
      renderBrowser();
      break;
    case View::Score:
      renderScore();
      break;
    case View::Options:
      renderOptions();
      break;
    case View::Syncing:
      renderSyncing();
      break;
    case View::Notice:
      renderNotice();
      break;
  }

  renderer.displayBuffer(flashOnNextPaint_ ? HalDisplay::FULL_REFRESH : HalDisplay::FAST_REFRESH);
  flashOnNextPaint_ = false;
}

void RecorderActivity::renderBrowser() {
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();

  // Solid black top header.
  renderer.fillRect(0, 0, sw, kHeaderH, true);
  const int chipH = kHeaderH - 12;
  const int chipY = 6;
  const int chipGap = 6;

  int titleX = 12;
  if (tab_ == Tab::Categories && !activeCategory_.empty()) {
    const int bw = headerChipWidth(renderer, "< CATS", 62);
    drawHeaderChip(renderer, 8, chipY, bw, chipH, "< CATS", false);
    addTouchBox(4, 0, bw + 8, kHeaderH, kActCatBack);
    titleX = 8 + bw + 10;
  }

  // Right header buttons: OPT, SYNC, RESUME (dynamically sized so text never bleeds).
  int rightX = sw - 8;

  const int optW = headerChipWidth(renderer, "OPT", 44);
  rightX -= optW;
  drawHeaderChip(renderer, rightX, chipY, optW, chipH, "OPT", false);
  addTouchBox(rightX - 2, 0, optW + 4, kHeaderH, kActOptions);

  const int syncW = headerChipWidth(renderer, "SYNC", 52);
  rightX -= syncW + chipGap;
  drawHeaderChip(renderer, rightX, chipY, syncW, chipH, "SYNC", true);
  addTouchBox(rightX - 2, 0, syncW + 4, kHeaderH, kActSync);

  if (cfg_.lastSong[0] != '\0' && Storage.exists(recorder::songSdPath(cfg_.lastSong).c_str())) {
    const int resW = headerChipWidth(renderer, "RESUME", 66);
    rightX -= resW + chipGap;
    drawHeaderChip(renderer, rightX, chipY, resW, chipH, "RESUME", false);
    addTouchBox(rightX - 2, 0, resW + 4, kHeaderH, kActResume);
  }

  std::string headerTitle = "RECORDER";
  if (tab_ == Tab::Categories && !activeCategory_.empty()) {
    headerTitle = activeCategory_;
    for (char& c : headerTitle) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  headerTitle = truncateToWidth(renderer, toybox::kReadingBoldSmallFontId, headerTitle, rightX - titleX - 10);
  toybox::drawCapsCentered(renderer, toybox::kReadingBoldSmallFontId, titleX, 0, kHeaderH, headerTitle.c_str(), false);

  // Filter tab strip.
  const int tabY = kHeaderH + 4;
  static constexpr const char* kTabLabels[5] = {"FAVS", "PRACTICE", "RECENT", "CATEGORIES", "ALL"};
  const int tabGap = 6;
  const int tabTotalW = sw - 16;
  const int tabW = (tabTotalW - 4 * tabGap) / 5;
  for (int t = 0; t < 5; ++t) {
    const int tx = 8 + t * (tabW + tabGap);
    const bool active = (static_cast<int>(tab_) == t);
    if (active) {
      renderer.fillRoundedRect(tx, tabY, tabW, kBrowserTabH - 6, 4, Color::Black);
    } else {
      renderer.drawRoundedRect(tx, tabY, tabW, kBrowserTabH - 6, 1, 4, true);
    }
    const int font = toybox::kTileFontId;
    const int tw = renderer.getTextWidth(font, kTabLabels[t]);
    toybox::drawCapsCentered(renderer, font, tx + (tabW - tw) / 2, tabY, kBrowserTabH - 6, kTabLabels[t], !active);
    addTouchBox(tx, tabY - 2, tabW, kBrowserTabH, kActTab, t);
  }

  const int listTop = kHeaderH + kBrowserTabH + 4;
  const int listBottom = sh - kFooterH - 2;
  const int listH = listBottom - listTop;

  // Empty states.
  const int totalItems = visibleItemCount();
  if (songs_.empty()) {
    const char* h1 = "NO TUNES ON CARD YET";
    const char* h2 = "Tap SYNC to download from sarefo/Recorder over Wi-Fi,";
    const char* h3 = "or copy abc/ to /recorder/abc/ on the SD card.";
    const int cy = listTop + listH / 2 - 48;
    renderer.drawCenteredText(toybox::kReadingBoldFontId, cy, h1, true);
    renderer.drawCenteredText(toybox::kReadingFontId, cy + 26, h2, true);
    renderer.drawCenteredText(toybox::kReadingFontId, cy + 48, h3, true);
    const int bw = 200;
    const int bh = 40;
    drawPillButton(renderer, (sw - bw) / 2, cy + 82, bw, bh, "SYNC LIBRARY", true);
    addTouchBox((sw - bw) / 2, cy + 80, bw, bh + 4, kActSync);
    return;
  }

  if (totalItems == 0) {
    const char* msg = (tab_ == Tab::Favorites)
                          ? "No favorites yet. Tap SYNC to pull user-data, or browse Categories."
                          : (tab_ == Tab::Practice ? "No tunes marked Practicing / Needs-Practice."
                                                   : "No recently opened tunes yet.");
    renderer.drawCenteredText(toybox::kReadingFontId, listTop + listH / 2 - 12, msg, true);
  } else {
    const int rowH = listH / kRowsPerPage;
    const int startIdx = browserPage_ * kRowsPerPage;
    const int count = std::min(kRowsPerPage, totalItems - startIdx);

    for (int i = 0; i < count; ++i) {
      const int idx = startIdx + i;
      const int ry = listTop + i * rowH;
      const bool sel = (i == browserSelected_);

      if (sel) {
        renderer.fillRect(8, ry + 2, 5, rowH - 4, true);
        renderer.drawRect(13, ry + 2, sw - 21, rowH - 4, 1, true);
      } else {
        renderer.drawLine(14, ry + rowH - 1, sw - 14, ry + rowH - 1, true);
      }

      std::string leftLabel;
      std::string rightMeta;

      if (tab_ == Tab::Categories && activeCategory_.empty()) {
        leftLabel = categories_[idx].name;
        if (!leftLabel.empty()) leftLabel[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(leftLabel[0])));
        char cntBuf[24];
        std::snprintf(cntBuf, sizeof(cntBuf), "%d %s", categories_[idx].count,
                      categories_[idx].count == 1 ? "tune" : "tunes");
        rightMeta = cntBuf;
      } else {
        const size_t si = static_cast<size_t>(filteredSongIndices_[static_cast<size_t>(idx)]);
        const recorder::SongRecord& rec = songs_.record(si);
        leftLabel = rec.favorite ? (std::string("* ") + songs_.name(si)) : std::string(songs_.name(si));
        const char* badge = recorder::statusShortBadge(rec.status);
        if (activeCategory_.empty()) {
          rightMeta = songs_.category(si);
          if (badge[0] != '\0') rightMeta += std::string("  [") + badge + "]";
        } else if (badge[0] != '\0') {
          rightMeta = std::string("[") + badge + "]";
        }
      }

      const int metaW = rightMeta.empty() ? 0 : renderer.getTextWidth(toybox::kTileFontId, rightMeta.c_str()) + 12;
      const int maxLeftW = sw - 38 - metaW;
      const std::string fitted = truncateToWidth(renderer, toybox::kReadingSmallFontId, leftLabel, maxLeftW);

      toybox::drawCapsCentered(renderer, toybox::kReadingSmallFontId, 20, ry, rowH, fitted.c_str(), true);
      if (!rightMeta.empty()) {
        const int rw = renderer.getTextWidth(toybox::kTileFontId, rightMeta.c_str());
        toybox::drawCapsCentered(renderer, toybox::kTileFontId, sw - 16 - rw, ry, rowH, rightMeta.c_str(), true);
      }
      addTouchBox(8, ry, sw - 16, rowH, kActRow, idx);
    }
  }

  // Bottom pagination bar.
  const int fy = sh - kFooterH;
  renderer.drawLine(8, fy, sw - 8, fy, true);
  const int pages = totalBrowserPages();

  if (browserPage_ > 0) {
    renderer.drawRoundedRect(10, fy + 4, 88, kFooterH - 8, 1, 4, true);
    const char* prev = "< PREV";
    const int pw = renderer.getTextWidth(toybox::kTileFontId, prev);
    toybox::drawCapsCentered(renderer, toybox::kTileFontId, 10 + (88 - pw) / 2, fy + 4, kFooterH - 8, prev, true);
    addTouchBox(6, fy, 96, kFooterH, kActPrevPage);
  }
  if (browserPage_ + 1 < pages) {
    renderer.drawRoundedRect(sw - 98, fy + 4, 88, kFooterH - 8, 1, 4, true);
    const char* next = "NEXT >";
    const int nw = renderer.getTextWidth(toybox::kTileFontId, next);
    toybox::drawCapsCentered(renderer, toybox::kTileFontId, sw - 98 + (88 - nw) / 2, fy + 4, kFooterH - 8, next, true);
    addTouchBox(sw - 102, fy, 96, kFooterH, kActNextPage);
  }

  char pageBuf[64];
  std::snprintf(pageBuf, sizeof(pageBuf), "PAGE %d / %d  (%d %s)", browserPage_ + 1, pages, totalItems,
                (tab_ == Tab::Categories && activeCategory_.empty()) ? "CATEGORIES" : "TUNES");
  const int cw = renderer.getTextWidth(toybox::kTileFontId, pageBuf);
  toybox::drawCapsCentered(renderer, toybox::kTileFontId, (sw - cw) / 2, fy, kFooterH, pageBuf, true);
}

void RecorderActivity::renderScore() {
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();

  // Compact solid-black score header with dynamically sized 1-bit chips (zero overflow).
  renderer.fillRect(0, 0, sw, kHeaderH, true);
  const int chipY = 6;
  const int chipH = kHeaderH - 12;
  const int chipGap = 6;

  const int backW = headerChipWidth(renderer, "< LIST", 58);
  drawHeaderChip(renderer, 8, chipY, backW, chipH, "< LIST", false);
  addTouchBox(0, 0, backW + 12, kHeaderH, kActScoreBack);

  // Right-side interactive quick-toggles: [SYS] [MODE] [REF] [OPT] [< 1/N >]
  int rightX = sw - 8;

  if (layout_.pageCount > 1) {
    const int nw = 24;
    rightX -= nw;
    drawHeaderChip(renderer, rightX, chipY, nw, chipH, ">", scorePage_ + 1 < layout_.pageCount);
    addTouchBox(rightX - 2, 0, nw + 6, kHeaderH, kActNextPage);
    rightX -= 4;
  }

  char pageBuf[16];
  std::snprintf(pageBuf, sizeof(pageBuf), "%d/%d", scorePage_ + 1, std::max(1, layout_.pageCount));
  const int pgW = renderer.getTextWidth(toybox::kTileFontId, pageBuf) + 8;
  rightX -= pgW;
  toybox::drawCapsCentered(renderer, toybox::kTileFontId, rightX + 4, 0, kHeaderH, pageBuf, false);

  if (layout_.pageCount > 1) {
    const int pw = 24;
    rightX -= pw + 4;
    drawHeaderChip(renderer, rightX, chipY, pw, chipH, "<", scorePage_ > 0);
    addTouchBox(rightX - 2, 0, pw + 4, kHeaderH, kActPrevPage);
  }

  const int optW = headerChipWidth(renderer, "OPT", 42);
  rightX -= optW + chipGap;
  drawHeaderChip(renderer, rightX, chipY, optW, chipH, "OPT", false);
  addTouchBox(rightX - 2, 0, optW + 4, kHeaderH, kActOptions);

  const int refW = headerChipWidth(renderer, "REF", 42);
  rightX -= refW + chipGap;
  drawHeaderChip(renderer, rightX, chipY, refW, chipH, "REF", cfg_.showRefRow);
  addTouchBox(rightX - 2, 0, refW + 4, kHeaderH, kActToggleRef);

  const char* modeLbl = (cfg_.fingeringMode == recorder::FingeringMode::Off)
                            ? "OFF"
                            : (cfg_.fingeringMode == recorder::FingeringMode::Marked ? "MRK" : "ALL");
  const int modeW = headerChipWidth(renderer, modeLbl, 44);
  rightX -= modeW + chipGap;
  drawHeaderChip(renderer, rightX, chipY, modeW, chipH, modeLbl, cfg_.fingeringMode != recorder::FingeringMode::Off);
  addTouchBox(rightX - 2, 0, modeW + 4, kHeaderH, kActCycleFingering);

  const char* sysLbl = recorder::systemShortName(cfg_.system);
  const int sysW = headerChipWidth(renderer, sysLbl, 44);
  rightX -= sysW + chipGap;
  drawHeaderChip(renderer, rightX, chipY, sysW, chipH, sysLbl, false);
  addTouchBox(rightX - 2, 0, sysW + 4, kHeaderH, kActCycleSystem);

  // Title + key/transpose badge in remaining header space.
  std::string titleStr = currentTune_.title;
  char keyMeta[32];
  if (transposeSemitones_ != 0) {
    std::snprintf(keyMeta, sizeof(keyMeta), " [%s %+d]", currentTune_.key.label, transposeSemitones_);
  } else {
    std::snprintf(keyMeta, sizeof(keyMeta), " [%s]", currentTune_.key.label);
  }
  titleStr += keyMeta;
  const int titleX = 8 + backW + 10;
  const std::string fittedTitle =
      truncateToWidth(renderer, toybox::kReadingBoldSmallFontId, titleStr, std::max(40, rightX - titleX - 10));
  toybox::drawCapsCentered(renderer, toybox::kReadingBoldSmallFontId, titleX, 0, kHeaderH, fittedTitle.c_str(), false);

  // Sheet music page!
  recorder::RenderState st{};
  st.pageIndex = scorePage_;
  st.selectedHitIndex = selectedHitIdx_;
  st.options.system = cfg_.system;
  st.options.fingeringMode = cfg_.fingeringMode;
  st.options.diffHints = cfg_.diffHints;
  st.options.showChords = cfg_.showChords;
  st.options.showRefRow = cfg_.showRefRow;

  recorder::renderScorePage(renderer, currentTune_, layout_, st, 0, kHeaderH, sw, sh - kHeaderH);
}

void RecorderActivity::renderOptions() {
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();

  renderer.fillRect(0, 0, sw, kHeaderH, true);
  toybox::drawCapsCentered(renderer, toybox::kReadingBoldSmallFontId, 14, 0, kHeaderH, "RECORDER OPTIONS", false);
  const int doneW = headerChipWidth(renderer, "DONE", 60);
  drawHeaderChip(renderer, sw - doneW - 8, 6, doneW, kHeaderH - 12, "DONE", true);
  addTouchBox(sw - doneW - 12, 0, doneW + 12, kHeaderH, kActOptDone);

  struct OptRow {
    const char* label;
    std::string value;
    bool hasStepper;
  };
  std::vector<OptRow> rows;
  rows.push_back({"Fingering System", recorder::systemLongName(cfg_.system), false});
  rows.push_back({"Inline Fingering Diagrams", recorder::fingeringModeShortName(cfg_.fingeringMode), false});
  rows.push_back({"Baroque / German Diff Hints", cfg_.diffHints ? "ON" : "OFF", false});
  rows.push_back({"Reference Fingering Row", cfg_.showRefRow ? "ON" : "OFF", false});
  rows.push_back({"Chord Symbols", cfg_.showChords ? "ON" : "OFF", false});
  if (!currentFile_.empty()) {
    char tbuf[24];
    std::snprintf(tbuf, sizeof(tbuf), "%+d st (%s)", transposeSemitones_, currentTune_.key.label);
    rows.push_back({"Transpose Current Tune", transposeSemitones_ == 0 ? std::string("0 (") + currentTune_.key.label + ")" : tbuf, true});
    char mbuf[24];
    std::snprintf(mbuf, sizeof(mbuf), "%d marked (tap to clear)", static_cast<int>(markedNotes_.size()));
    rows.push_back({"Marked Notes on Tune", mbuf, false});
    if (fileTunes_.size() > 1) {
      char fbuf[48];
      std::snprintf(fbuf, sizeof(fbuf), "%d / %d (%s)", currentTuneIdxInFile_ + 1,
                    static_cast<int>(fileTunes_.size()), fileTunes_[currentTuneIdxInFile_].title.c_str());
      rows.push_back({"Tune in Multi-Tune File", fbuf, false});
    }
  }

  const int topY = kHeaderH + 14;
  const int rowH = 44;
  for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
    const int ry = topY + i * rowH;
    const bool sel = (i == optionsSelected_);
    if (sel) {
      renderer.fillRect(16, ry + 2, 5, rowH - 4, true);
      renderer.drawRect(21, ry + 2, sw - 37, rowH - 4, 1, true);
    } else {
      renderer.drawLine(20, ry + rowH - 1, sw - 20, ry + rowH - 1, true);
    }
    toybox::drawCapsCentered(renderer, toybox::kReadingSmallFontId, 30, ry, rowH, rows[i].label, true);

    if (rows[i].hasStepper) {
      // Draw [-]  value  [+]
      const int plusX = sw - 64;
      const int minusX = sw - 220;
      renderer.drawRoundedRect(minusX, ry + 6, 36, rowH - 12, 1, 4, true);
      toybox::drawCapsCentered(renderer, toybox::kTileFontId, minusX + 14, ry + 6, rowH - 12, "-", true);
      addTouchBox(minusX - 4, ry, 44, rowH, kActTransposeMinus);

      renderer.drawRoundedRect(plusX, ry + 6, 36, rowH - 12, 1, 4, true);
      toybox::drawCapsCentered(renderer, toybox::kTileFontId, plusX + 13, ry + 6, rowH - 12, "+", true);
      addTouchBox(plusX - 4, ry, 44, rowH, kActTransposePlus);

      const int vw = renderer.getTextWidth(toybox::kTileFontId, rows[i].value.c_str());
      const int midX = (minusX + 36 + plusX) / 2;
      toybox::drawCapsCentered(renderer, toybox::kTileFontId, midX - vw / 2, ry, rowH, rows[i].value.c_str(), true);
      addTouchBox(20, ry, minusX - 26, rowH, kActOptRow, i);
    } else {
      const int vw = renderer.getTextWidth(toybox::kTileFontId, rows[i].value.c_str());
      toybox::drawCapsCentered(renderer, toybox::kTileFontId, sw - 28 - vw, ry, rowH, rows[i].value.c_str(), true);
      addTouchBox(16, ry, sw - 32, rowH, kActOptRow, i);
    }
  }

  const int btnW = 160;
  const int btnH = 38;
  const int btnY = sh - btnH - 14;
  drawPillButton(renderer, (sw - btnW) / 2, btnY, btnW, btnH, "DONE", true);
  addTouchBox((sw - btnW) / 2, btnY - 2, btnW, btnH + 4, kActOptDone);
}

void RecorderActivity::renderSyncing() {
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();

  renderer.fillRect(0, 0, sw, kHeaderH, true);
  toybox::drawCapsCentered(renderer, toybox::kReadingBoldFontId, 14, 0, kHeaderH, "RECORDER SYNC", false);

  const int cy = sh / 2 - 40;
  renderer.drawCenteredText(toybox::kReadingBoldFontId, cy, syncHeadline_, true);
  const std::string det = truncateToWidth(renderer, toybox::kReadingFontId, syncDetail_, sw - 64);
  renderer.drawCenteredText(toybox::kReadingFontId, cy + 32, det.c_str(), true);

  if (syncTotal_ > 0) {
    const int barW = sw - 160;
    const int barH = 18;
    const int barX = 80;
    const int barY = cy + 68;
    renderer.drawRect(barX, barY, barW, barH, 2, true);
    const int fillW = std::max(0, std::min(barW - 4, (barW - 4) * syncDone_ / syncTotal_));
    if (fillW > 0) renderer.fillRect(barX + 2, barY + 2, fillW, barH - 4, true);
  }

  renderer.drawCenteredText(toybox::kReadingSmallFontId, sh - 36, "Press BACK to stop (progress is saved).", true);
}

void RecorderActivity::renderNotice() {
  const int sw = renderer.getScreenWidth();
  const int sh = renderer.getScreenHeight();

  renderer.fillRect(0, 0, sw, kHeaderH, true);
  toybox::drawCapsCentered(renderer, toybox::kReadingBoldFontId, 14, 0, kHeaderH, "RECORDER", false);

  const int cy = sh / 2 - 56;
  renderer.drawCenteredText(toybox::kReadingBoldFontId, cy, noticeHeadline_.c_str(), true);

  // Simple word-wrap for notice body.
  const int maxW = sw - 96;
  std::string line;
  std::string word;
  int lineY = cy + 34;
  auto flushLine = [&]() {
    if (!line.empty()) {
      renderer.drawCenteredText(toybox::kReadingFontId, lineY, line.c_str(), true);
      lineY += 22;
      line.clear();
    }
  };
  for (size_t i = 0; i <= noticeBody_.size(); ++i) {
    const char c = (i < noticeBody_.size()) ? noticeBody_[i] : ' ';
    if (c == ' ' || c == '\n') {
      if (!word.empty()) {
        const std::string cand = line.empty() ? word : (line + " " + word);
        if (renderer.getTextWidth(toybox::kReadingFontId, cand.c_str()) > maxW && !line.empty()) {
          flushLine();
          line = word;
        } else {
          line = cand;
        }
        word.clear();
      }
      if (c == '\n') flushLine();
    } else {
      word.push_back(c);
    }
  }
  flushLine();

  const int bw = 150;
  const int bh = 38;
  const int by = std::max(lineY + 20, sh - 74);
  drawPillButton(renderer, (sw - bw) / 2, by, bw, bh, "OK", true);
  addTouchBox((sw - bw) / 2, by - 2, bw, bh + 4, kActNoticeOk);
}
