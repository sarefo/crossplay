#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "RecorderFingering.h"

namespace recorder {

constexpr const char* kBaseDir = "/recorder";
constexpr const char* kAbcDir = "/recorder/abc";
constexpr const char* kManifestPath = "/recorder/manifest.tsv";
constexpr const char* kUserDataPath = "/recorder/userdata.tsv";
constexpr const char* kRecentPath = "/recorder/recent.txt";
constexpr const char* kRemoteMarksPath = "/recorder/remote_marks.tsv";
constexpr const char* kLocalMarksPath = "/recorder/local_marks.tsv";
constexpr const char* kConfigPath = "/recorder/config.bin";

// Public read-only endpoints for sarefo/Recorder.
constexpr const char* kManifestUrlPrimary = "https://sarefo.github.io/Recorder/js/data/abc-file-list.js";
constexpr const char* kManifestUrlFallback =
    "https://raw.githubusercontent.com/sarefo/Recorder/master/js/data/abc-file-list.js";
constexpr const char* kAbcBaseUrlPrimary = "https://sarefo.github.io/Recorder/abc/";
constexpr const char* kAbcBaseUrlFallback = "https://raw.githubusercontent.com/sarefo/Recorder/master/abc/";
constexpr const char* kUserDataUrl = "https://raw.githubusercontent.com/sarefo/Recorder/user-data/user-data.json";

enum class PracticeStatus : uint8_t {
  None = 0,
  NeedsPractice = 1,
  Practicing = 2,
  Good = 3,
  Mastered = 4,
};

struct SongEntry {
  std::string file;      // Relative path under abc/, e.g. "albanian/jarnana.abc"
  std::string category;  // e.g. "albanian" or "bartok/romanian folk dances"
  std::string name;      // Display title
  std::string hash;      // 10-char server content hash (empty for local-only files)
  bool favorite = false;
  PracticeStatus status = PracticeStatus::None;
};

struct CategorySummary {
  std::string name;
  int count = 0;
};

struct Config {
  uint8_t version = 1;
  FingeringSystem system = FingeringSystem::German;
  FingeringMode fingeringMode = FingeringMode::Marked;
  bool diffHints = true;
  bool showChords = true;
  bool showRefRow = false;
  char lastSong[128] = {};
};

const char* statusShortBadge(PracticeStatus st);

// Percent-encodes a relative path (preserving '/') for HTTPS requests.
std::string urlEncodePath(const std::string& relPath);

// Unescapes JSON string escapes including \uXXXX -> UTF-8.
std::string unescapeJsonString(const std::string& raw);

// Parses `js/data/abc-file-list.js` from an on-disk file into `out` (streaming, tiny heap).
bool parseAbcFileListFromFile(const char* path, std::vector<SongEntry>& out);

// Parses `user-data.json` from an on-disk file and writes compact TSV caches
// (userdata.tsv, recent.txt, remote_marks.tsv) using streaming line I/O.
bool extractUserDataFromFile(const char* jsonPath);

// Ensures all parent directories for a full SD path exist.
bool ensureParentDirs(const std::string& fullPath);

// Full SD card path for a relative `file` ("albanian/jarnana.abc" -> "/recorder/abc/albanian/jarnana.abc").
std::string songSdPath(const std::string& relFile);

// Loads manifest.tsv (or falls back to scanning /recorder/abc/ if missing),
// then merges userdata.tsv (favorites + status) and recent.txt.
bool loadLibrary(std::vector<SongEntry>& songs, std::vector<std::string>& recentFiles);

// Saves `songs` back to /recorder/manifest.tsv atomically.
bool saveManifest(const std::vector<SongEntry>& songs);

// Builds sorted category list with counts.
std::vector<CategorySummary> buildCategories(const std::vector<SongEntry>& songs);

// Loads merged marked note indices (remote red marks + local X4 Pro toggles) for `relFile`.
std::vector<int16_t> loadMarksForSong(const std::string& relFile);

// Saves updated marked note indices for `relFile` into /recorder/local_marks.tsv.
bool saveLocalMarksForSong(const std::string& relFile, const std::vector<int16_t>& marks);

// Loads / saves app settings in /recorder/config.bin.
void loadConfig(Config& cfg);
void saveConfig(const Config& cfg);

// Records `relFile` at the top of /recorder/recent.txt (deduped, capped at 30).
void recordRecentlyOpened(const std::string& relFile, std::vector<std::string>& recentFiles);

}  // namespace recorder
