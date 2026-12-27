#include "RecorderLibrary.h"

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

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
  const size_t keyLen = std::strlen(key);
  size_t kPos = 0;
  while (true) {
    kPos = line.find('"', kPos);
    if (kPos == std::string::npos || kPos + 1 + keyLen >= line.size()) return false;
    if (line.compare(kPos + 1, keyLen, key) == 0 && line[kPos + 1 + keyLen] == '"') {
      break;
    }
    ++kPos;
  }
  const size_t colon = line.find(':', kPos + keyLen + 2);
  if (colon == std::string::npos) return false;
  const size_t q1 = line.find('"', colon + 1);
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

void appendSanitizedTsv(std::string& dst, const char* s) {
  if (!s) return;
  for (; *s != '\0'; ++s) {
    const char c = *s;
    dst.push_back((c == '\t' || c == '\r' || c == '\n') ? ' ' : c);
  }
}

void writeRaw(HalFile& f, const char* data, const size_t len) {
  if (len > 0) f.write(reinterpret_cast<const uint8_t*>(data), len);
}

void writeStr(HalFile& f, const std::string& s) { writeRaw(f, s.data(), s.size()); }

void writeManifestRow(HalFile& f, std::string& buf, const char* file, const char* cat, const char* name,
                      const char* hash) {
  buf.clear();
  appendSanitizedTsv(buf, file);
  buf.push_back('\t');
  appendSanitizedTsv(buf, cat);
  buf.push_back('\t');
  appendSanitizedTsv(buf, name);
  buf.push_back('\t');
  appendSanitizedTsv(buf, hash);
  buf.push_back('\n');
  writeStr(f, buf);
}

std::string readAbcTitleFromHead(const char* fullPath, const std::string& fallback) {
  char head[512] = {};
  const size_t got = Storage.readFileToBuffer(fullPath, head, sizeof(head), sizeof(head) - 1);
  if (got == 0) return fallback;

  size_t pos = 0;
  while (pos < got) {
    size_t nl = pos;
    while (nl < got && head[nl] != '\n') ++nl;
    size_t end = nl;
    if (end > pos && head[end - 1] == '\r') --end;
    if (end - pos >= 2 && head[pos] == 'T' && head[pos + 1] == ':') {
      size_t t0 = pos + 2;
      while (t0 < end && head[t0] == ' ') ++t0;
      if (t0 < end) return std::string(head + t0, end - t0);
      break;
    }
    pos = (nl < got) ? nl + 1 : got;
  }
  return fallback;
}

void scanDirRecursive(const std::string& baseDir, const std::string& relPrefix, SongLibrary& out) {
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
      const char* cat = relPrefix.empty() ? "unsorted" : relPrefix.c_str();
      const std::string title =
          readAbcTitleFromHead((baseDir + "/" + rel).c_str(), entryName.substr(0, entryName.size() - 4));
      out.add(rel.c_str(), cat, title.c_str(), "");
    }
  }
  dir.close();
}

void parseMarksCsv(const std::string& line, const size_t startPos, std::vector<int16_t>& out) {
  out.clear();
  size_t pos = startPos;
  while (pos < line.size()) {
    size_t comma = line.find(',', pos);
    if (comma == std::string::npos) comma = line.size();
    if (comma > pos) {
      const int v = std::atoi(line.substr(pos, comma - pos).c_str());
      if (v >= 0 && v < 32000) out.push_back(static_cast<int16_t>(v));
    }
    pos = (comma < line.size()) ? comma + 1 : line.size();
  }
}

bool findMarksInFile(const char* path, const std::string& relFile, std::vector<int16_t>& out) {
  HalFile f;
  if (!Storage.openFileForRead(kTag, path, f)) return false;
  FileLineReader reader(f);
  std::string line;
  line.reserve(128);
  bool found = false;
  while (reader.nextLine(line)) {
    const size_t tab = line.find('\t');
    if (tab == std::string::npos) continue;
    if (tab == relFile.size() && line.compare(0, tab, relFile) == 0) {
      parseMarksCsv(line, tab + 1, out);
      found = true;
      break;
    }
  }
  f.close();
  return found;
}

}  // namespace

uint32_t SongLibrary::intern(const char* s) {
  if (!s || s[0] == '\0') return 0;
  if (pool_.empty()) pool_.push_back('\0');
  const uint32_t off = static_cast<uint32_t>(pool_.size());
  const size_t len = std::strlen(s);
  pool_.insert(pool_.end(), s, s + len + 1);
  return off;
}

size_t SongLibrary::add(const char* file, const char* category, const char* name, const char* hash, const bool favorite,
                        const PracticeStatus status) {
  SongRecord rec{};
  rec.fileOff = intern(file);
  rec.categoryOff = intern(category);
  rec.nameOff = intern(name);
  rec.hashOff = intern(hash);
  rec.favorite = favorite;
  rec.status = status;
  records_.push_back(rec);
  return records_.size() - 1;
}

void SongLibrary::sortByFile() {
  std::sort(records_.begin(), records_.end(), [this](const SongRecord& a, const SongRecord& b) {
    return std::strcmp(strAt(a.fileOff), strAt(b.fileOff)) < 0;
  });
}

int SongLibrary::findByFile(const char* target) const {
  if (!target || records_.empty()) return -1;
  auto it = std::lower_bound(records_.begin(), records_.end(), target, [this](const SongRecord& rec, const char* key) {
    return std::strcmp(strAt(rec.fileOff), key) < 0;
  });
  if (it != records_.end() && std::strcmp(strAt(it->fileOff), target) == 0) {
    return static_cast<int>(it - records_.begin());
  }
  return -1;
}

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

bool parseAbcFileListFromFile(const char* path, SongLibrary& out) {
  out.clear();
  HalFile f;
  if (!Storage.openFileForRead(kTag, path, f)) return false;

  out.reserve(512, 48 * 1024);

  FileLineReader reader(f);
  std::string line;
  line.reserve(160);
  std::string val;
  val.reserve(96);
  std::string curName;
  std::string curFile;
  std::string curCat;
  std::string curHash;
  bool inObj = false;

  while (reader.nextLine(line)) {
    if (line.find('{') != std::string::npos && !inObj) {
      // Ignore `class AbcFileList {` and `static getFiles() {`
      if (line.find("class ") == std::string::npos && line.find("getFiles") == std::string::npos) {
        inObj = true;
        curName.clear();
        curFile.clear();
        curCat.clear();
        curHash.clear();
      }
      continue;
    }
    if (!inObj) continue;

    if (extractJsonStringField(line, "name", val)) {
      curName = val;
    } else if (extractJsonStringField(line, "file", val)) {
      curFile = val;
    } else if (extractJsonStringField(line, "category", val)) {
      curCat = val;
    } else if (extractJsonStringField(line, "hash", val)) {
      curHash = val;
    }

    if (line.find('}') != std::string::npos) {
      if (!curFile.empty()) {
        if (curName.empty()) curName = curFile;
        if (curCat.empty()) {
          const size_t sl = curFile.rfind('/');
          curCat = (sl == std::string::npos) ? "unsorted" : curFile.substr(0, sl);
        }
        out.add(curFile.c_str(), curCat.c_str(), curName.c_str(), curHash.c_str());
      }
      inObj = false;
    }
  }
  f.close();
  out.sortByFile();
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
  line.reserve(160);
  std::string key;
  key.reserve(96);
  std::string val;
  val.reserve(96);
  std::string rowBuf;
  rowBuf.reserve(160);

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
      rowBuf.clear();
      appendSanitizedTsv(rowBuf, curSong.c_str());
      char tail[16];
      const int n =
          std::snprintf(tail, sizeof(tail), "\t%d\t%d\n", curFav ? 1 : 0, static_cast<int>(curStatus));
      if (n > 0) rowBuf.append(tail, static_cast<size_t>(n));
      writeStr(udFile, rowBuf);
    }
    curSong.clear();
    curFav = false;
    curStatus = PracticeStatus::None;
  };

  auto flushMarks = [&]() {
    if (!curMarkSong.empty() && !curRedNotes.empty()) {
      std::sort(curRedNotes.begin(), curRedNotes.end());
      curRedNotes.erase(std::unique(curRedNotes.begin(), curRedNotes.end()), curRedNotes.end());
      rowBuf.clear();
      appendSanitizedTsv(rowBuf, curMarkSong.c_str());
      rowBuf.push_back('\t');
      char nbuf[16];
      for (size_t i = 0; i < curRedNotes.size(); ++i) {
        if (i > 0) rowBuf.push_back(',');
        const int n = std::snprintf(nbuf, sizeof(nbuf), "%d", curRedNotes[i]);
        if (n > 0) rowBuf.append(nbuf, static_cast<size_t>(n));
      }
      rowBuf.push_back('\n');
      writeStr(mkFile, rowBuf);
    }
    curMarkSong.clear();
    curRedNotes.clear();
    curNoteIdx = -1;
  };

  while (reader.nextLine(line)) {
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
        if (extractJsonStringField(line, "status", val)) {
          curStatus = parseStatusString(val);
        } else if (line.find("\"favorite\"") != std::string::npos && line.find("true") != std::string::npos) {
          curFav = true;
        }
      }
    } else if (section == Section::Recent) {
      if (extractJsonStringField(line, "filePath", val) && !val.empty()) {
        rowBuf.clear();
        appendSanitizedTsv(rowBuf, val.c_str());
        rowBuf.push_back('\n');
        writeStr(recFile, rowBuf);
      }
    } else if (section == Section::MarkStates) {
      if (hasKey && indent == 4 && line.find('{') != std::string::npos) {
        flushMarks();
        curMarkSong = key;
      } else if (hasKey && indent == 8 && line.find('{') != std::string::npos) {
        curNoteIdx = std::atoi(key.c_str());
      } else if (!curMarkSong.empty() && curNoteIdx >= 0) {
        if (extractJsonStringField(line, "state", val) && val == "red") {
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

bool saveManifest(const SongLibrary& songs) {
  Storage.mkdir(kBaseDir, true);
  constexpr const char* kTmp = "/recorder/.manifest.tmp";
  HalFile f;
  if (!Storage.openFileForWrite(kTag, kTmp, f)) return false;

  std::string line;
  line.reserve(256);
  for (size_t i = 0; i < songs.size(); ++i) {
    writeManifestRow(f, line, songs.file(i), songs.category(i), songs.name(i), songs.hash(i));
  }
  f.close();
  return Storage.replaceFile(kTmp, kManifestPath);
}

bool saveSyncedManifest(const SongLibrary& remote, const PsramVec<uint8_t>& remoteSynced, const SongLibrary& local,
                        const PsramVec<uint8_t>& localKeep) {
  Storage.mkdir(kBaseDir, true);
  constexpr const char* kTmp = "/recorder/.manifest.tmp";
  HalFile f;
  if (!Storage.openFileForWrite(kTag, kTmp, f)) return false;

  std::string line;
  line.reserve(256);

  const size_t rN = remote.size();
  const size_t lN = local.size();
  size_t ri = 0;
  size_t li = 0;

  while (true) {
    while (ri < rN && (ri >= remoteSynced.size() || !remoteSynced[ri])) ++ri;
    while (li < lN && (li >= localKeep.size() || !localKeep[li])) ++li;
    if (ri >= rN && li >= lN) break;

    if (li >= lN) {
      writeManifestRow(f, line, remote.file(ri), remote.category(ri), remote.name(ri), remote.hash(ri));
      ++ri;
    } else if (ri >= rN) {
      writeManifestRow(f, line, local.file(li), local.category(li), local.name(li), local.hash(li));
      ++li;
    } else {
      const int cmp = std::strcmp(remote.file(ri), local.file(li));
      if (cmp < 0) {
        writeManifestRow(f, line, remote.file(ri), remote.category(ri), remote.name(ri), remote.hash(ri));
        ++ri;
      } else if (cmp > 0) {
        writeManifestRow(f, line, local.file(li), local.category(li), local.name(li), local.hash(li));
        ++li;
      } else {
        // Remote synced version supersedes previous local checkpoint entry.
        writeManifestRow(f, line, remote.file(ri), remote.category(ri), remote.name(ri), remote.hash(ri));
        ++ri;
        ++li;
      }
    }
  }

  f.close();
  return Storage.replaceFile(kTmp, kManifestPath);
}

bool loadManifestSorted(SongLibrary& songs) {
  songs.clear();
  songs.reserve(512, 48 * 1024);

  HalFile f;
  if (Storage.openFileForRead(kTag, kManifestPath, f)) {
    FileLineReader reader(f);
    std::string line;
    line.reserve(256);
    while (reader.nextLine(line)) {
      const size_t t1 = line.find('\t');
      if (t1 == std::string::npos || t1 == 0) continue;
      const size_t t2 = line.find('\t', t1 + 1);
      if (t2 == std::string::npos) continue;
      const size_t t3 = line.find('\t', t2 + 1);

      line[t1] = '\0';
      line[t2] = '\0';
      const char* file = line.c_str();
      const char* cat = line.c_str() + t1 + 1;
      const char* name = line.c_str() + t2 + 1;
      const char* hash = "";
      if (t3 != std::string::npos) {
        line[t3] = '\0';
        hash = line.c_str() + t3 + 1;
      }
      songs.add(file, cat, name, hash);
    }
    f.close();
    songs.sortByFile();
  } else if (Storage.exists(kAbcDir)) {
    // User copied abc/ manually via USB -- scan it automatically and cache manifest.
    scanDirRecursive(kAbcDir, "", songs);
    songs.sortByFile();
    if (!songs.empty()) saveManifest(songs);
  }
  return !songs.empty();
}

bool loadLibrary(SongLibrary& songs, std::vector<std::string>& recentFiles) {
  recentFiles.clear();
  loadManifestSorted(songs);

  // Merge user-data (favorites & practice status) via binary search (zero extra DRAM).
  if (!songs.empty()) {
    HalFile uf;
    if (Storage.openFileForRead(kTag, kUserDataPath, uf)) {
      FileLineReader reader(uf);
      std::string line;
      line.reserve(160);
      while (reader.nextLine(line)) {
        const size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        const size_t t2 = line.find('\t', t1 + 1);
        if (t2 == std::string::npos) continue;
        line[t1] = '\0';
        const int idx = songs.findByFile(line.c_str());
        if (idx < 0) continue;
        SongRecord& rec = songs.record(static_cast<size_t>(idx));
        rec.favorite = (line[t1 + 1] == '1');
        const int st = std::atoi(line.c_str() + t2 + 1);
        if (st >= 0 && st <= static_cast<int>(PracticeStatus::Mastered)) {
          rec.status = static_cast<PracticeStatus>(st);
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
    line.reserve(128);
    while (reader.nextLine(line)) {
      if (!line.empty() && recentFiles.size() < 40) recentFiles.push_back(line);
    }
    rf.close();
  }

  return !songs.empty();
}

std::vector<CategorySummary> buildCategories(const SongLibrary& songs) {
  std::vector<CategorySummary> out;
  out.reserve(64);
  for (size_t i = 0; i < songs.size(); ++i) {
    const char* cat = songs.category(i);
    bool found = false;
    for (auto& c : out) {
      if (c.name == cat) {
        ++c.count;
        found = true;
        break;
      }
    }
    if (!found) out.push_back({cat, 1});
  }
  std::sort(out.begin(), out.end(), [](const CategorySummary& a, const CategorySummary& b) { return a.name < b.name; });
  return out;
}

std::vector<int16_t> loadMarksForSong(const std::string& relFile) {
  // Local overrides take precedence if present for this song; otherwise fall back to synced remote marks.
  std::vector<int16_t> out;
  if (findMarksInFile(kLocalMarksPath, relFile, out)) return out;
  if (findMarksInFile(kRemoteMarksPath, relFile, out)) return out;
  return out;
}

bool saveLocalMarksForSong(const std::string& relFile, const std::vector<int16_t>& marks) {
  Storage.mkdir(kBaseDir, true);
  std::vector<int16_t> sorted = marks;
  std::sort(sorted.begin(), sorted.end());
  sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());

  std::string newRow;
  newRow.reserve(relFile.size() + sorted.size() * 5 + 8);
  appendSanitizedTsv(newRow, relFile.c_str());
  newRow.push_back('\t');
  char nbuf[16];
  for (size_t i = 0; i < sorted.size(); ++i) {
    if (i > 0) newRow.push_back(',');
    const int n = std::snprintf(nbuf, sizeof(nbuf), "%d", static_cast<int>(sorted[i]));
    if (n > 0) newRow.append(nbuf, static_cast<size_t>(n));
  }
  newRow.push_back('\n');

  constexpr const char* kTmp = "/recorder/.lmarks.tmp";
  HalFile outFile;
  if (!Storage.openFileForWrite(kTag, kTmp, outFile)) return false;

  bool written = false;
  HalFile inFile;
  if (Storage.openFileForRead(kTag, kLocalMarksPath, inFile)) {
    FileLineReader reader(inFile);
    std::string line;
    line.reserve(160);
    while (reader.nextLine(line)) {
      const size_t tab = line.find('\t');
      if (tab != std::string::npos && tab == relFile.size() && line.compare(0, tab, relFile) == 0) {
        if (!written) {
          writeStr(outFile, newRow);
          written = true;
        }
      } else if (!line.empty()) {
        line.push_back('\n');
        writeStr(outFile, line);
      }
    }
    inFile.close();
  }
  if (!written) writeStr(outFile, newRow);

  outFile.close();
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
  std::string row;
  row.reserve(128);
  for (const std::string& p : recentFiles) {
    row.clear();
    appendSanitizedTsv(row, p.c_str());
    row.push_back('\n');
    writeStr(f, row);
  }
  f.close();
  Storage.replaceFile(kTmp, kRecentPath);
}

}  // namespace recorder
