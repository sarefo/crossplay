#include "InstapaperSleepSync.h"

#include <Arduino.h>
#include <BatteryMonitor.h>
#include <HalGPIO.h>
#include <Logging.h>
#include <WiFi.h>

#include <ctime>
#include <optional>
#include <string>
#include <vector>

#include "../../DevMode.h"
#include "../../WifiCredentialStore.h"
#include "../ClockFloor.h"
#include "InstapaperIndex.h"
#include "InstapaperLibrary.h"
#include "InstapaperSync.h"

namespace instapaper {
namespace {

constexpr const char* kTag = "INSTASLP";
constexpr int64_t kStaleSeconds = 30 * 60;  // 30 minutes
constexpr int kMinBatteryPercent = 15;
constexpr uint32_t kJoinTimeoutMs = 5000;
constexpr uint32_t kPollIntervalMs = 1500;
constexpr uint32_t kPollTimeoutMs = 45000;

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

struct SleepRadioGuard {
  bool broughtRadioUp = false;
  bool yieldedDevMode = false;

  bool acquire() {
#if !defined(FREEINK_NET_WOLFSSL)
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
    WiFi.mode(WIFI_STA);
    WiFi.begin(cred->ssid.c_str(), cred->password.empty() ? nullptr : cred->password.c_str());
    broughtRadioUp = true;

    const unsigned long deadline = millis() + kJoinTimeoutMs;
    while (millis() < deadline) {
      if (WiFi.status() == WL_CONNECTED) {
        LOG_INF(kTag, "joined '%s'", cred->ssid.c_str());
        return true;
      }
      if (powerPressed()) {
        LOG_INF(kTag, "power pressed during Wi-Fi join; aborting sleep sync");
        return false;
      }
      delay(100);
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

void sleepSync() {
  Library library;
  BridgeState bridge;
  if (!library.loadBridgeState(bridge) || !bridge.paired || bridge.token.empty()) return;

  library.load();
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
  if (!hasPending && !isStale) return;

  const int batteryPercent = readBatteryPercent();
  if (batteryPercent >= 0 && batteryPercent < kMinBatteryPercent && !gpio.isUsbConnected()) {
    LOG_INF(kTag, "battery %d%% < %d%%; skipping sleep sync", batteryPercent, kMinBatteryPercent);
    return;
  }

  SleepRadioGuard radio;
  if (!radio.acquire()) return;

  std::vector<int64_t> archive;
  for (const Article& a : library.articles()) {
    if (a.archivePending) archive.push_back(a.id);
  }
  std::vector<Article> have = composeHave(library.articles(), library.presentIds());
  if (!clockTrusted) {
    for (Article& a : have) a.progressAt = 0;
  }

  Sync sync;
  std::string jobId;
  std::string message;
  if (!sync.syncStart(bridge, have, archive, jobId, message)) {
    if (sync.unpaired) library.clearBridgeState();
    LOG_ERR(kTag, "syncStart failed: %s", message.c_str());
    return;
  }

  SyncSummary summary;
  const unsigned long pollDeadline = millis() + kPollTimeoutMs;
  std::string status;
  while (millis() < pollDeadline) {
    if (powerPressed()) {
      LOG_INF(kTag, "power pressed during poll; aborting sleep sync");
      return;
    }
    status = sync.syncStatus(bridge, jobId, summary, message);
    if (status == "done") break;
    if (status == "error") {
      if (sync.unpaired) library.clearBridgeState();
      LOG_ERR(kTag, "sync error: %s", message.c_str());
      return;
    }
    delay(kPollIntervalMs);
  }
  if (status != "done") {
    LOG_ERR(kTag, "sync poll timed out");
    return;
  }

  const MergePlan plan = mergeSummary(library.articles(), deliveredArticles(summary), summary.deleteIds,
                                      summary.archived, library.presentIds());
  for (const int64_t id : plan.drop) library.removeArticle(id);
  library.saveIndex();

  int downloaded = 0;
  bool cancel = false;
  for (const int64_t id : plan.download) {
    if (powerPressed()) {
      LOG_INF(kTag, "power pressed during downloads; stopping after %d", downloaded);
      break;
    }
    const Article* article = library.find(id);
    if (article == nullptr) continue;
    const uint32_t bytes = deliveredBytes(summary, id);
    const std::string part = library.partPathFor(id);
    if (sync.downloadToPart(bridge, *article, bytes, part, &cancel, message)) {
      if (library.commitPart(id)) ++downloaded;
    } else {
      library.discardPart(id);
      LOG_ERR(kTag, "article %lld download failed: %s", static_cast<long long>(id), message.c_str());
    }
  }

  bridge.lastSyncAt = static_cast<int64_t>(std::time(nullptr));
  library.saveBridgeState(bridge);
  LOG_INF(kTag, "sleep sync done: %d downloaded, %d archived, %d dropped, %d withheld", downloaded,
          static_cast<int>(summary.archived.size()), static_cast<int>(plan.drop.size()), summary.withheld);
}

}  // namespace instapaper
