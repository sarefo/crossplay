#include "RecorderLibrary.h"

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

namespace recorder {
namespace {

constexpr const char* kTag = "RECLIB";
constexpr size_t kLineBufCap = 1024;

// Buffered line reader over HalFile so we never call read() 1 byte at a time on FAT32.
class FileLineReader {
 public:
  explicit FileLineReader(HalFile& f) : file_(f) {}

  bool nextLine(std::string& out) {
    out.clear();
    while (true) {
      if (pos_ >= len_) {
        const int n = file_.read(buf_, sizeof(buf_));
        if (n <= 0) return !out.empty();
        pos_ = 0;
        len_ = static_cast<size_t>(n);
      }
      while (pos_ < len_) {
        const char ch = static_cast<char>(buf_[pos_++]);
        if (ch == '\n') {
          if (!out.empty() && out.back() == '\r') out.pop_back();
          return true;
        }
        if (out.size() < kLineBufCap) out.push_back(ch);
      }
    }
  }

 private:
  HalFile& file_;
  uint8_t buf_[512] = {};
  size_t pos_ = 0;
  size_t len_ = 0;
};

int hexVal(const char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
  if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
  return -1;
}

void appendUtf8(std::string& out, const uint32_t cp) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

// Extracts `"key": "value"` from a JSON line; returns true if matched.
bool extractJsonStringField(const std::string& line, const char* key, std::string& out) {
  std::string pat = "\"";
  pat += key;
  pat += "\"";
  const size_t kPos = line.find(pat);
  if (kPos == std::string::npos) return false;
  size_t colon = line.find(':', kPos + pat.size());
  if (colon == std::string::npos) return false;
  size_t q1 = line.find('"', colon + 1);
  if (q1 == std::string::npos) return false;
  size_t i = q1 + 1;
  std::string raw;
  while (i < line.size()) {
    if (line[i] == '\\' && i + 1 < line.size()) {
      raw.push_back(line[i]);
      raw.push_back(line[i + 1]);
      i += 2;
      continue;
    }
    if (line[i] == '"') break;
    raw.push_back(line[i++]);
  }
  out = unescapeJsonString(raw);
  return true;
}

// Extracts the quoted object key on a line like `    "albanian/jarnana.abc": {`.
bool extractObjectKey(const std::string& line, std::string& keyOut, int& indentOut) {
  int ind = 0;
  while (ind < static_cast<int>(line.size()) && line[ind] == ' ') ++ind;
  if (ind >= static_cast<int>(line.size()) || line[ind] != '"') return false;
  size_t i = static_cast<size_t>(ind + 1);
  std::string raw;
  while (i < line.size()) {
    if (line[i] == '\\' && i + 1 < line.size()) {
      raw.push_back(line[i]);
      raw.push_back(line[i + 1]);
      i += 2;
      continue;
    }
    if (line[i] == '"') break;
    raw.push_back(line[i++]);
  }
  if (i >= line.size() || line[i] != '"') return false;
  size_t after = i + 1;
  while (after < line.size() && line[after] == ' ') ++after;
  if (after >= line.size() || line[after] != ':') return false;
  keyOut = unescapeJsonString(raw);
  indentOut = ind;
  return true;
}

PracticeStatus parseStatusString(const std::string& s) {
  if (s == "needs-practice") return PracticeStatus::NeedsPractice;
  if (s == "practicing") return PracticeStatus::Practicing;
  if (s == "good") return PracticeStatus::Good;
  if (s == "mastered") return PracticeStatus::Mastered;
  return PracticeStatus::None;
}

std::string sanitizeTsv(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (char c : s) {
    if (c == '\t' || c == '\r' || c == '\n') out.push_back(' ');
    else out.push_back(c);
  }
  return out;
}

void writeStr(HalFile& f, const std::string& s) {
  if (!s.empty()) f.write(reinterpret_cast<const uint8_t*>(s.data()), s.size());
}

void scanDirRecursive(const std::string& baseDir, const std::string& relPrefix, std::vector<SongEntry>& out) {
  const std::string fullDir = relPrefix.empty() ? baseDir : (baseDir + "/" + relPrefix);
  HalFile dir = Storage.open(fullDir.c_str());
  if (!dir || !dir.isDirectory()) return;

  while (true) {
    HalFile entry = dir.openNextFile();
    if (!entry) break;
    char nameBuf[192] = {};
    entry.getName(nameBuf, sizeof(nameBuf));
    const std::string entryName(nameBuf);
    const bool isDir = entry.isDirectory();
    entry.close();

    if (entryName.empty() || entryName[0] == '.') continue;
    const std::string rel = relPrefix.empty() ? entryName : (relPrefix + "/" + entryName);
    if (isDir) {
      scanDirRecursive(baseDir, rel, out);
    } else if (entryName.size() > 4 &&
               (entryName.compare(entryName.size() - 4, 4, ".abc") == 0 ||
                entryName.compare(entryName.size() - 4, 4, ".ABC") == 0)) {
      SongEntry se;
      se.file = rel;
      se.category = relPrefix.empty() ? "unsorted" : relPrefix;
      // Quick title read from first 512 bytes of file.
      se.name = entryName.substr(0, entryName.size() - 4);
      char head[512] = {};
      const size_t got = Storage.readFileToBuffer((baseDir + "/" + rel).c_str(), head, sizeof(head), sizeof(head) - 1);
      if (got > 0) {
        const std::string hs(head, got);
        size_t pos = 0;
        while (pos < hs.size()) {
          size_t nl = hs.find('\n', pos);
          if (nl == std::string::npos) nl = hs.size();
          std::string line = hs.substr(pos, nl - pos);
          if (!line.empty() && line.back() == '\r') line.pop_back();
          if (line.size() >= 2 && line[0] == 'T' && line[1] == ':') {
            size_t t0 = 2;
            while (t0 < line.size() && line[t0] == ' ') ++t0;
            if (t0 < line.size()) se.name = line.substr(t0);
            break;
          }
          pos = (nl < hs.size()) ? nl + 1 : hs.size();
        }
      }
      out.push_back(std::move(se));
    }
  }
  dir.close();
}

bool loadMarksMap(const char* path, std::unordered_map<std::string, std::vector<int16_t>>& out) {
  out.clear();
  HalFile f;
  if (!Storage.openFileForRead(kTag, path, f)) return false;
  FileLineReader reader(f);
  std::string line;
  while (reader.nextLine(line)) {
    const size_t tab = line.find('\t');
    if (tab == std::string::npos) continue;
    const std::string file = line.substr(0, tab);
    std::vector<int16_t> indices;
    size_t pos = tab + 1;
    while (pos < line.size()) {
      size_t comma = line.find(',', pos);
      if (comma == std::string::npos) comma = line.size();
      if (comma > pos) {
        const int v = std::atoi(line.substr(pos, comma - pos).c_str());
        if (v >= 0 && v < 32000) indices.push_back(static_cast<int16_t>(v));
      }
      pos = (comma < line.size()) ? comma + 1 : line.size();
    }
    out[file] = std::move(indices);
  }
  f.close();
  return true;
}

}  // namespace

const char* statusShortBadge(const PracticeStatus st) {
  switch (st) {
    case PracticeStatus::NeedsPractice:
      return "TODO";
    case PracticeStatus::Practicing:
      return "PRAC";
    case PracticeStatus::Good:
      return "GOOD";
    case PracticeStatus::Mastered:
      return "DONE";
    case PracticeStatus::None:
      return "";
  }
  return "";
}

std::string urlEncodePath(const std::string& relPath) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(relPath.size() + 16);
  for (unsigned char c : relPath) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
        c == '.' || c == '~' || c == '/') {
      out.push_back(static_cast<char>(c));
    } else {
      out.push_back('%');
      out.push_back(kHex[(c >> 4) & 0x0F]);
      out.push_back(kHex[c & 0x0F]);
    }
  }
  return out;
}

std::string unescapeJsonString(const std::string& raw) {
  std::string out;
  out.reserve(raw.size());
  for (size_t i = 0; i < raw.size(); ++i) {
    if (raw[i] == '\\' && i + 1 < raw.size()) {
      const char next = raw[++i];
      if (next == '"' || next == '\\' || next == '/') {
        out.push_back(next);
      } else if (next == 'n') {
        out.push_back(' ');
      } else if (next == 't') {
        out.push_back(' ');
      } else if (next == 'u' && i + 4 < raw.size()) {
        const int h0 = hexVal(raw[i + 1]);
        const int h1 = hexVal(raw[i + 2]);
        const int h2 = hexVal(raw[i + 3]);
        const int h3 = hexVal(raw[i + 4]);
        if (h0 >= 0 && h1 >= 0 && h2 >= 0 && h3 >= 0) {
          const uint32_t cp = static_cast<uint32_t>((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
          appendUtf8(out, cp);
          i += 4;
        }
      }
    } else {
      out.push_back(raw[i]);
    }
  }
  return out;
}

bool ensureParentDirs(const std::string& fullPath) {
  size_t pos = 1;  // skip leading '/'
  while (true) {
    const size_t slash = fullPath.find('/', pos);
    if (slash == std::string::npos) break;
    const std::string dir = fullPath.substr(0, slash);
    if (!dir.empty() && !Storage.exists(dir.c_str())) {
      Storage.mkdir(dir.c_str(), true);
    }
    pos = slash + 1;
  }
  return true;
}

std::string songSdPath(const std::string& relFile) { return std::string(kAbcDir) + "/" + relFile; }

bool parseAbcFileListFromFile(const char* path, std::vector<SongEntry>& out) {
  out.clear();
  HalFile f;
  if (!Storage.openFileForRead(kTag, path, f)) return false;

  FileLineReader reader(f);
  std::string line;
  SongEntry cur{};
  bool inObj = false;

  while (reader.nextLine(line)) {
    if (line.find('{') != std::string::npos && !inObj) {
      // Ignore `class AbcFileList {` and `static getFiles() {`
      if (line.find("class ") == std::string::npos && line.find("getFiles") == std::string::npos) {
        inObj = true;
        cur = SongEntry{};
      }
      continue;
    }
    if (!inObj) continue;

    std::string val;
    if (extractJsonStringField(line, "name", val)) {
      cur.name = val;
    } else if (extractJsonStringField(line, "file", val)) {
      cur.file = val;
    } else if (extractJsonStringField(line, "category", val)) {
      cur.category = val;
    } else if (extractJsonStringField(line, "hash", val)) {
      cur.hash = val;
    }

    if (line.find('}') != std::string::npos) {
      if (!cur.file.empty()) {
        if (cur.name.empty()) cur.name = cur.file;
        if (cur.category.empty()) {
          const size_t sl = cur.file.rfind('/');
          cur.category = (sl == std::string::npos) ? "unsorted" : cur.file.substr(0, sl);
        }
        out.push_back(std::move(cur));
      }
      inObj = false;
    }
  }
  f.close();
  return !out.empty();
}

bool extractUserDataFromFile(const char* jsonPath) {
  HalFile inFile;
  if (!Storage.openFileForRead(kTag, jsonPath, inFile)) return false;

  Storage.mkdir(kBaseDir, true);
  constexpr const char* kUdTmp = "/recorder/.userdata.tmp";
  constexpr const char* kRecTmp = "/recorder/.recent.tmp";
  constexpr const char* kMkTmp = "/recorder/.rmarks.tmp";

  HalFile udFile;
  HalFile recFile;
  HalFile mkFile;
  if (!Storage.openFileForWrite(kTag, kUdTmp, udFile) || !Storage.openFileForWrite(kTag, kRecTmp, recFile) ||
      !Storage.openFileForWrite(kTag, kMkTmp, mkFile)) {
    inFile.close();
    if (udFile.isOpen()) udFile.close();
    if (recFile.isOpen()) recFile.close();
    if (mkFile.isOpen()) mkFile.close();
    return false;
  }

  FileLineReader reader(inFile);
  std::string line;

  enum class Section : uint8_t { None, Songs, Recent, MarkStates };
  Section section = Section::None;

  // State for `songs`
  std::string curSong;
  bool curFav = false;
  PracticeStatus curStatus = PracticeStatus::None;

  // State for `markStates`
  std::string curMarkSong;
  int curNoteIdx = -1;
  std::vector<int> curRedNotes;

  auto flushSong = [&]() {
    if (!curSong.empty() && (curFav || curStatus != PracticeStatus::None)) {
      char row[256];
      std::snprintf(row, sizeof(row), "%s\t%d\t%d\n", sanitizeTsv(curSong).c_str(), curFav ? 1 : 0,
                    static_cast<int>(curStatus));
      writeStr(udFile, row);
    }
    curSong.clear();
    curFav = false;
    curStatus = PracticeStatus::None;
  };

  auto flushMarks = [&]() {
    if (!curMarkSong.empty() && !curRedNotes.empty()) {
      std::sort(curRedNotes.begin(), curRedNotes.end());
      curRedNotes.erase(std::unique(curRedNotes.begin(), curRedNotes.end()), curRedNotes.end());
      std::string row = sanitizeTsv(curMarkSong) + "\t";
      for (size_t i = 0; i < curRedNotes.size(); ++i) {
        if (i > 0) row.push_back(',');
        row += std::to_string(curRedNotes[i]);
      }
      row.push_back('\n');
      writeStr(mkFile, row);
    }
    curMarkSong.clear();
    curRedNotes.clear();
    curNoteIdx = -1;
  };

  while (reader.nextLine(line)) {
    std::string key;
    int indent = 0;
    const bool hasKey = extractObjectKey(line, key, indent);

    // Top-level section transitions (indent == 2 in pretty-printed user-data.json).
    if (hasKey && indent == 2) {
      if (section == Section::Songs) flushSong();
      if (section == Section::MarkStates) flushMarks();
      if (key == "songs") section = Section::Songs;
      else if (key == "recentlyPlayed") section = Section::Recent;
      else if (key == "markStates") section = Section::MarkStates;
      else section = Section::None;
      continue;
    }

    if (section == Section::Songs) {
      if (hasKey && indent == 4 && line.find('{') != std::string::npos) {
        flushSong();
        curSong = key;
      } else if (!curSong.empty()) {
        std::string val;
        if (extractJsonStringField(line, "status", val)) {
          curStatus = parseStatusString(val);
        } else if (line.find("\"favorite\"") != std::string::npos && line.find("true") != std::string::npos) {
          curFav = true;
        }
      }
    } else if (section == Section::Recent) {
      std::string fp;
      if (extractJsonStringField(line, "filePath", fp) && !fp.empty()) {
        writeStr(recFile, sanitizeTsv(fp) + "\n");
      }
    } else if (section == Section::MarkStates) {
      if (hasKey && indent == 4 && line.find('{') != std::string::npos) {
        flushMarks();
        curMarkSong = key;
      } else if (hasKey && indent == 8 && line.find('{') != std::string::npos) {
        curNoteIdx = std::atoi(key.c_str());
      } else if (!curMarkSong.empty() && curNoteIdx >= 0) {
        std::string st;
        if (extractJsonStringField(line, "state", st) && st == "red") {
          curRedNotes.push_back(curNoteIdx);
        }
      }
    }
  }

  if (section == Section::Songs) flushSong();
  if (section == Section::MarkStates) flushMarks();

  inFile.close();
  udFile.close();
  recFile.close();
  mkFile.close();

  Storage.replaceFile(kUdTmp, kUserDataPath);
  Storage.replaceFile(kRecTmp, kRecentPath);
  Storage.replaceFile(kMkTmp, kRemoteMarksPath);
  return true;
}

bool saveManifest(const std::vector<SongEntry>& songs) {
  Storage.mkdir(kBaseDir, true);
  constexpr const char* kTmp = "/recorder/.manifest.tmp";
  HalFile f;
  if (!Storage.openFileForWrite(kTag, kTmp, f)) return false;

  std::string line;
  line.reserve(256);
  for (const SongEntry& s : songs) {
    line.clear();
    line += sanitizeTsv(s.file);
    line.push_back('\t');
    line += sanitizeTsv(s.category);
    line.push_back('\t');
    line += sanitizeTsv(s.name);
    line.push_back('\t');
    line += sanitizeTsv(s.hash);
    line.push_back('\n');
    writeStr(f, line);
  }
  f.close();
  return Storage.replaceFile(kTmp, kManifestPath);
}

bool loadLibrary(std::vector<SongEntry>& songs, std::vector<std::string>& recentFiles) {
  songs.clear();
  recentFiles.clear();

  HalFile f;
  if (Storage.openFileForRead(kTag, kManifestPath, f)) {
    FileLineReader reader(f);
    std::string line;
    while (reader.nextLine(line)) {
      const size_t t1 = line.find('\t');
      if (t1 == std::string::npos) continue;
      const size_t t2 = line.find('\t', t1 + 1);
      if (t2 == std::string::npos) continue;
      const size_t t3 = line.find('\t', t2 + 1);
      SongEntry se;
      se.file = line.substr(0, t1);
      se.category = line.substr(t1 + 1, t2 - t1 - 1);
      if (t3 == std::string::npos) {
        se.name = line.substr(t2 + 1);
      } else {
        se.name = line.substr(t2 + 1, t3 - t2 - 1);
        se.hash = line.substr(t3 + 1);
      }
      if (!se.file.empty()) songs.push_back(std::move(se));
    }
    f.close();
  } else if (Storage.exists(kAbcDir)) {
    // User copied abc/ manually via USB — scan it automatically and cache manifest.
    scanDirRecursive(kAbcDir, "", songs);
    std::sort(songs.begin(), songs.end(), [](const SongEntry& a, const SongEntry& b) { return a.file < b.file; });
    if (!songs.empty()) saveManifest(songs);
  }

  // Merge user-data (favorites & practice status) if cached on SD.
  if (!songs.empty()) {
    HalFile uf;
    if (Storage.openFileForRead(kTag, kUserDataPath, uf)) {
      std::unordered_map<std::string, size_t> byFile;
      byFile.reserve(songs.size());
      for (size_t i = 0; i < songs.size(); ++i) byFile[songs[i].file] = i;

      FileLineReader reader(uf);
      std::string line;
      while (reader.nextLine(line)) {
        const size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        const size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        auto it = byFile.find(line.substr(0, t1));
        if (it == byFile.end()) continue;
        songs[it->second].favorite = (line[t1 + 1] == '1');
        const int st = std::atoi(line.substr(t2 + 1).c_str());
        if (st >= 0 && st <= static_cast<int>(PracticeStatus::Mastered)) {
          songs[it->second].status = static_cast<PracticeStatus>(st);
        }
      }
      uf.close();
    }
  }

  // Load recently opened / played list.
  HalFile rf;
  if (Storage.openFileForRead(kTag, kRecentPath, rf)) {
    FileLineReader reader(rf);
    std::string line;
    while (reader.nextLine(line)) {
      if (!line.empty() && recentFiles.size() < 40) recentFiles.push_back(line);
    }
    rf.close();
  }

  return !songs.empty();
}

std::vector<CategorySummary> buildCategories(const std::vector<SongEntry>& songs) {
  std::unordered_map<std::string, int> counts;
  for (const SongEntry& s : songs) {
    counts[s.category]++;
  }
  std::vector<CategorySummary> out;
  out.reserve(counts.size());
  for (const auto& kv : counts) {
    out.push_back({kv.first, kv.second});
  }
  std::sort(out.begin(), out.end(), [](const CategorySummary& a, const CategorySummary& b) { return a.name < b.name; });
  return out;
}

std::vector<int16_t> loadMarksForSong(const std::string& relFile) {
  // Local overrides take precedence if present for this song; otherwise fall back to synced remote marks.
  std::unordered_map<std::string, std::vector<int16_t>> map;
  if (loadMarksMap(kLocalMarksPath, map)) {
    auto it = map.find(relFile);
    if (it != map.end()) return it->second;
  }
  if (loadMarksMap(kRemoteMarksPath, map)) {
    auto it = map.find(relFile);
    if (it != map.end()) return it->second;
  }
  return {};
}

bool saveLocalMarksForSong(const std::string& relFile, const std::vector<int16_t>& marks) {
  Storage.mkdir(kBaseDir, true);
  std::unordered_map<std::string, std::vector<int16_t>> map;
  loadMarksMap(kLocalMarksPath, map);
  std::vector<int16_t> sorted = marks;
  std::sort(sorted.begin(), sorted.end());
  sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
  map[relFile] = std::move(sorted);

  constexpr const char* kTmp = "/recorder/.lmarks.tmp";
  HalFile f;
  if (!Storage.openFileForWrite(kTag, kTmp, f)) return false;
  for (const auto& kv : map) {
    std::string row = sanitizeTsv(kv.first) + "\t";
    for (size_t i = 0; i < kv.second.size(); ++i) {
      if (i > 0) row.push_back(',');
      row += std::to_string(kv.second[i]);
    }
    row.push_back('\n');
    writeStr(f, row);
  }
  f.close();
  return Storage.replaceFile(kTmp, kLocalMarksPath);
}

void loadConfig(Config& cfg) {
  cfg = Config{};
  HalFile f;
  if (!Storage.openFileForRead(kTag, kConfigPath, f)) return;
  Config raw{};
  if (f.read(&raw, sizeof(raw)) == static_cast<int>(sizeof(raw)) && raw.version == cfg.version) {
    cfg = raw;
    cfg.lastSong[sizeof(cfg.lastSong) - 1] = '\0';
  }
  f.close();
}

void saveConfig(const Config& cfg) {
  Storage.mkdir(kBaseDir, true);
  HalFile f;
  if (!Storage.openFileForWrite(kTag, kConfigPath, f)) return;
  f.write(reinterpret_cast<const uint8_t*>(&cfg), sizeof(cfg));
  f.close();
}

void recordRecentlyOpened(const std::string& relFile, std::vector<std::string>& recentFiles) {
  recentFiles.erase(std::remove(recentFiles.begin(), recentFiles.end(), relFile), recentFiles.end());
  recentFiles.insert(recentFiles.begin(), relFile);
  if (recentFiles.size() > 30) recentFiles.resize(30);

  Storage.mkdir(kBaseDir, true);
  constexpr const char* kTmp = "/recorder/.recent.tmp";
  HalFile f;
  if (!Storage.openFileForWrite(kTag, kTmp, f)) return;
  for (const std::string& p : recentFiles) {
    writeStr(f, sanitizeTsv(p) + "\n");
  }
  f.close();
  Storage.replaceFile(kTmp, kRecentPath);
}

}  // namespace recorder
