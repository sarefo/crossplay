#pragma once

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#if defined(BOARD_HAS_PSRAM) && !defined(SIMULATOR)
#include <esp_heap_caps.h>
#endif

#include "RecorderFingering.h"

namespace recorder {

// PSRAM-preferring STL allocator so large tune catalogs (700+ entries) and sync
// diff buffers never consume ESP32-S3 internal DRAM needed by Wi-Fi / PHY.
template <typename T>
struct PsramAllocator {
  using value_type = T;

  PsramAllocator() noexcept = default;
  template <typename U>
  constexpr PsramAllocator(const PsramAllocator<U>&) noexcept {}

  T* allocate(const size_t n) {
    if (n == 0) return nullptr;
    const size_t bytes = n * sizeof(T);
#if defined(BOARD_HAS_PSRAM) && !defined(SIMULATOR)
    void* p = heap_caps_malloc_prefer(bytes, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT,
                                      MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#else
    void* p = std::malloc(bytes);
#endif
    return static_cast<T*>(p);
  }

  void deallocate(T* p, size_t) noexcept { std::free(p); }
};

template <typename T, typename U>
constexpr bool operator==(const PsramAllocator<T>&, const PsramAllocator<U>&) noexcept {
  return true;
}

template <typename T, typename U>
constexpr bool operator!=(const PsramAllocator<T>&, const PsramAllocator<U>&) noexcept {
  return false;
}

template <typename T>
using PsramVec = std::vector<T, PsramAllocator<T>>;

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
constexpr const char* kBundleUrlPrimary = "https://sarefo.github.io/Recorder/js/data/abc-bundle.zip";
constexpr const char* kBundleUrlFallback =
    "https://raw.githubusercontent.com/sarefo/Recorder/master/js/data/abc-bundle.zip";
constexpr const char* kUserDataUrl = "https://raw.githubusercontent.com/sarefo/Recorder/user-data/user-data.json";

enum class PracticeStatus : uint8_t {
  None = 0,
  NeedsPractice = 1,
  Practicing = 2,
  Good = 3,
  Mastered = 4,
};

struct SongRecord {
  uint32_t fileOff = 0;      // Relative path under abc/, e.g. "albanian/jarnana.abc"
  uint32_t categoryOff = 0;  // e.g. "albanian" or "bartok/romanian folk dances"
  uint32_t nameOff = 0;      // Display title
  uint32_t hashOff = 0;      // 10-char server content hash (empty for local-only files)
  bool favorite = false;
  PracticeStatus status = PracticeStatus::None;
};

// Flat string-pool catalog backed by PSRAM on S3 boards (0 bytes of internal DRAM
// even with 750+ tunes, avoiding per-string malloc fragmentation).
class SongLibrary {
 public:
  void clear() {
    PsramVec<SongRecord>().swap(records_);
    PsramVec<char>().swap(pool_);
  }

  void reserve(const size_t songCount, const size_t poolBytes) {
    records_.reserve(songCount);
    pool_.reserve(poolBytes);
  }

  bool empty() const { return records_.empty(); }
  size_t size() const { return records_.size(); }

  size_t add(const char* file, const char* category, const char* name, const char* hash, bool favorite = false,
             PracticeStatus status = PracticeStatus::None);

  const SongRecord& record(const size_t i) const { return records_[i]; }
  SongRecord& record(const size_t i) { return records_[i]; }

  const char* file(const size_t i) const { return strAt(records_[i].fileOff); }
  const char* category(const size_t i) const { return strAt(records_[i].categoryOff); }
  const char* name(const size_t i) const { return strAt(records_[i].nameOff); }
  const char* hash(const size_t i) const { return strAt(records_[i].hashOff); }

  void sortByFile();
  // Binary search by relative file path (requires sortByFile()). Returns index or -1.
  int findByFile(const char* file) const;

 private:
  uint32_t intern(const char* s);
  const char* strAt(const uint32_t off) const { return (off > 0 && off < pool_.size()) ? (pool_.data() + off) : ""; }

  PsramVec<SongRecord> records_;
  PsramVec<char> pool_;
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

// Parses `js/data/abc-file-list.js` from an on-disk file into `out` (streaming, sorted by file).
bool parseAbcFileListFromFile(const char* path, SongLibrary& out);

// Parses `user-data.json` from an on-disk file and writes compact TSV caches
// (userdata.tsv, recent.txt, remote_marks.tsv) using streaming line I/O.
bool extractUserDataFromFile(const char* jsonPath);

// Ensures all parent directories for a full SD path exist.
bool ensureParentDirs(const std::string& fullPath);

// Full SD card path for a relative `file` ("albanian/jarnana.abc" -> "/recorder/abc/albanian/jarnana.abc").
std::string songSdPath(const std::string& relFile);

// Loads manifest.tsv (or falls back to scanning /recorder/abc/ if missing),
// sorts by file, then merges userdata.tsv (favorites + status) and recent.txt.
bool loadLibrary(SongLibrary& songs, std::vector<std::string>& recentFiles);

// Loads only manifest.tsv (or scans /recorder/abc/ if missing), sorted by file.
bool loadManifestSorted(SongLibrary& songs);

// Saves `songs` back to /recorder/manifest.tsv atomically.
bool saveManifest(const SongLibrary& songs);

// Streams a sorted merged manifest checkpoint from `remote` (where remoteSynced[i] != 0)
// and `local` (where localKeep[i] != 0) without allocating intermediate maps or vectors.
bool saveSyncedManifest(const SongLibrary& remote, const PsramVec<uint8_t>& remoteSynced, const SongLibrary& local,
                        const PsramVec<uint8_t>& localKeep);

// Builds sorted category list with counts.
std::vector<CategorySummary> buildCategories(const SongLibrary& songs);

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
