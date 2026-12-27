#include "InstapaperSleepSync.h"

#include <Logging.h>

#include <ctime>
#include <optional>
#include <string>
#include <vector>

#if !defined(SIMULATOR)
#include <Arduino.h>
#include <BatteryMonitor.h>
#include <HalGPIO.h>
#endif

#if defined(FREEINK_NET_WOLFSSL)
#include <TrustedTime.h>
#include <WiFi.h>

#include "../../DevMode.h"
#include "../../WifiCredentialStore.h"
#endif

#include "../ClockFloor.h"
#include "InstapaperIndex.h"
#include "InstapaperLibrary.h"
#include "InstapaperSync.h"

namespace instapaper {
#if !defined(SIMULATOR)
namespace {

constexpr const char* kTag = "INSTASLP";
constexpr int64_t kStaleSeconds = 30 * 60;  // 30 minutes
constexpr int kMinBatteryPercent = 15;
constexpr uint32_t kJoinTimeoutMs = 8000;
constexpr uint32_t kPollIntervalMs = 1000;
constexpr uint32_t kHttpTimeoutMs = 8000;
constexpr uint32_t kTotalBudgetMs = 20000;

int readBatteryPercent() {
#if defined(SIMULATOR)
  return -1;
#else
  static const BatteryMonitor battery;
  uint16_t percent = 0;
  if (!battery.readPercentageChecked(percent)) return -1;
  if (percent == 0 && battery.readMillivolts() == 0) return -1;
  return static_cast<int>(percent);
#endif
}

bool powerPressed() {
#if defined(SIMULATOR)
  return false;
#else
  return gpio.isPowerButtonPhysicallyPressed();
#endif
}

// Tracks a deliberate NEW power-button press while sleep sync runs. Ignores
// the tail of the press that put the device to sleep by requiring a release
// first, then latches true the instant the button is pressed again.
struct PowerWakeWatcher {
  bool sawRelease = false;
  bool requested = false;

  PowerWakeWatcher() : sawRelease(!powerPressed()) {}

  bool check() {
    if (requested) return true;
    const bool down = powerPressed();
    if (!sawRelease) {
      if (!down) sawRelease = true;
      return false;
    }
    if (down) requested = true;
    return requested;
  }
};

// Sleeps for `ms` in 50ms slices, returning true immediately if the user
// presses power to wake the device back up.
bool sleepWatching(PowerWakeWatcher& wake, const uint32_t ms) {
  const unsigned long end = millis() + ms;
  while (static_cast<long>(end - millis()) > 0) {
    if (wake.check()) return true;
    delay(50);
  }
  return wake.check();
}

struct SleepRadioGuard {
  bool broughtRadioUp = false;
  bool yieldedDevMode = false;

  bool acquire(PowerWakeWatcher& wake) {
#if !defined(FREEINK_NET_WOLFSSL)
    (void)wake;
    return true;
#else
    if (WiFi.status() == WL_CONNECTED) return true;
    if (devmode::holdsRadio()) {
      LOG_INF(kTag, "Developer Mode holds radio; skipping sleep sync");
      return false;
    }

    WIFI_STORE.loadFromFile();
    std::optional<WifiCredential> cred;
    const std::string lastSsid = WIFI_STORE.getLastConnectedSsid();
    if (!lastSsid.empty()) cred = WIFI_STORE.findCredential(lastSsid);
    if (!cred.has_value() && WIFI_STORE.getCredentialCount() > 0) cred = WIFI_STORE.getCredentialAt(0);
    if (!cred.has_value()) return false;

    devmode::pause();
    yieldedDevMode = true;

    LOG_INF(kTag, "joining '%s' for sleep sync", cred->ssid.c_str());
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false);
    delay(100);
    WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
    WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
    WiFi.begin(cred->ssid.c_str(), cred->password.empty() ? nullptr : cred->password.c_str());
    broughtRadioUp = true;

    const unsigned long deadline = millis() + kJoinTimeoutMs;
    while (static_cast<long>(deadline - millis()) > 0) {
      if (WiFi.status() == WL_CONNECTED) {
        // Wait briefly for DHCP IP + DNS/ARP settle while still watching the
        // power button so the first TLS POST does not drop on a cold join.
        const unsigned long ipDeadline = millis() + 2000;
        while (WiFi.localIP() == IPAddress(0, 0, 0, 0) && static_cast<long>(ipDeadline - millis()) > 0) {
          if (wake.check()) return false;
          delay(50);
        }
        if (sleepWatching(wake, 300)) return false;
        trustedtime::startSync();
        LOG_INF(kTag, "joined '%s'", cred->ssid.c_str());
        return true;
      }
      if (wake.check()) {
        LOG_INF(kTag, "power pressed during Wi-Fi join; waking back up");
        return false;
      }
      delay(50);
    }
    LOG_INF(kTag, "could not join '%s' in %ums; skipping sleep sync", cred->ssid.c_str(),
            static_cast<unsigned>(kJoinTimeoutMs));
    return false;
#endif
  }

  ~SleepRadioGuard() {
#if defined(FREEINK_NET_WOLFSSL)
    if (broughtRadioUp) {
      if (WiFi.status() == WL_CONNECTED) WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      broughtRadioUp = false;
    }
    if (yieldedDevMode) {
      devmode::resume();
      yieldedDevMode = false;
    }
#endif
  }
};

}  // namespace
#endif  // !defined(SIMULATOR)

bool sleepSync() {
#if defined(SIMULATOR)
  return false;
#else
  Library library;
  BridgeState bridge;
  if (!library.loadBridgeState(bridge) || !bridge.paired || bridge.token.empty()) return false;

  if (!library.load()) return false;
  const int64_t now = static_cast<int64_t>(std::time(nullptr));
  const bool clockTrusted = clockfloor::trusted(now);

  bool hasPending = false;
  for (const Article& a : library.articles()) {
    if (a.archivePending || (a.progressDirty && a.progressAt > 0)) {
      hasPending = true;
      break;
    }
  }
  const bool isStale = clockTrusted && (bridge.lastSyncAt <= 0 || (now - bridge.lastSyncAt) >= kStaleSeconds);
  if (!hasPending && !isStale) return false;

  const int batteryPercent = readBatteryPercent();
  if (batteryPercent >= 0 && batteryPercent < kMinBatteryPercent && !gpio.isUsbConnected()) {
    LOG_INF(kTag, "battery %d%% < %d%%; skipping sleep sync", batteryPercent, kMinBatteryPercent);
    return false;
  }

  std::vector<int64_t> archive;
  for (const Article& a : library.articles()) {
    if (a.archivePending) archive.push_back(a.id);
  }
  std::vector<Article> have = composeHave(library.articles(), library.presentIds());
  for (Article& a : have) {
    if (!clockTrusted) a.progressAt = 0;
    a.title.clear();
    a.title.shrink_to_fit();
    a.domain.clear();
    a.domain.shrink_to_fit();
    a.sha.clear();
    a.sha.shrink_to_fit();
  }
  // Release the ~22 KB index from internal DRAM before starting Wi-Fi.
  library.unload();

  PowerWakeWatcher wake;
  const unsigned long budgetDeadline = millis() + kTotalBudgetMs;

  SleepRadioGuard radio;
  if (!radio.acquire(wake)) return wake.requested;
  if (wake.check()) return true;

  Sync sync;
  std::string jobId;
  std::string message;
  bool started = sync.syncStart(bridge, have, archive, jobId, message, kHttpTimeoutMs);
  if (!started && radio.broughtRadioUp && !sync.unpaired && !wake.check() &&
      static_cast<long>(budgetDeadline - millis()) >= 4000) {
    LOG_INF(kTag, "syncStart failed right after cold join (%s); retrying once", message.c_str());
    if (sleepWatching(wake, 500)) return true;
    started = sync.syncStart(bridge, have, archive, jobId, message, kHttpTimeoutMs);
  }
  if (!started) {
    if (sync.unpaired) library.clearBridgeState();
    LOG_ERR(kTag, "syncStart failed: %s", message.c_str());
    return wake.check();
  }
  have.clear();
  have.shrink_to_fit();
  archive.clear();
  archive.shrink_to_fit();

  SyncSummary summary;
  std::string status;
  while (static_cast<long>(budgetDeadline - millis()) > 0) {
    if (wake.check()) {
      LOG_INF(kTag, "power pressed during poll; waking back up");
      return true;
    }
    status = sync.syncStatus(bridge, jobId, summary, message, kHttpTimeoutMs);
    if (status == "done") break;
    if (status == "error") {
      if (sync.unpaired) library.clearBridgeState();
      LOG_ERR(kTag, "sync error: %s", message.c_str());
      return wake.check();
    }
    if (sleepWatching(wake, kPollIntervalMs)) {
      LOG_INF(kTag, "power pressed while waiting on bridge; waking back up");
      return true;
    }
  }
  if (status != "done") {
    LOG_INF(kTag, "sleep sync poll reached time budget; finishing next time");
    return wake.check();
  }

  if (!library.load()) {
    LOG_ERR(kTag, "index read failed before merge; leaving card untouched");
    return wake.check();
  }
  const MergePlan plan = mergeSummary(library.articles(), deliveredArticles(summary), summary.deleteIds,
                                      summary.archived, library.presentIds());
  for (const int64_t id : plan.drop) library.removeArticle(id);
  library.saveIndex();

  struct PendingDownload {
    int64_t id = 0;
    std::string hash;
    uint32_t bytes = 0;
  };
  std::vector<PendingDownload> toDownload;
  toDownload.reserve(plan.download.size());
  for (const int64_t id : plan.download) {
    const Article* article = library.find(id);
    if (article == nullptr) continue;
    toDownload.push_back(PendingDownload{id, article->hash, deliveredBytes(summary, id)});
  }
  const int archivedCount = static_cast<int>(summary.archived.size());
  const int droppedCount = static_cast<int>(plan.drop.size());
  const int withheldCount = summary.withheld;
  summary = SyncSummary{};
  library.unload();

  int downloaded = 0;
  bool cancel = false;
  for (const PendingDownload& item : toDownload) {
    if (wake.check()) {
      LOG_INF(kTag, "power pressed during downloads; waking back up after %d", downloaded);
      break;
    }
    if (static_cast<long>(budgetDeadline - millis()) <= 0) {
      LOG_INF(kTag, "sleep sync hit time budget after %d downloads; rest next sync", downloaded);
      break;
    }
    Article stub;
    stub.id = item.id;
    stub.hash = item.hash;
    const std::string part = library.partPathFor(item.id);
    if (sync.downloadToPart(bridge, stub, item.bytes, part, &cancel, message)) {
      if (library.commitPart(item.id)) ++downloaded;
    } else {
      library.discardPart(item.id);
      LOG_ERR(kTag, "article %lld download failed: %s", static_cast<long long>(item.id), message.c_str());
    }
  }

  bridge.lastSyncAt = static_cast<int64_t>(std::time(nullptr));
  library.saveBridgeState(bridge);
  LOG_INF(kTag, "sleep sync done: %d downloaded, %d archived, %d dropped, %d withheld", downloaded, archivedCount,
          droppedCount, withheldCount);
  return wake.check();
#endif
}

}  // namespace instapaper
