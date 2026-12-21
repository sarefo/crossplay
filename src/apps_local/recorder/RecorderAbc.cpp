#include "RecorderAbc.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace recorder {
namespace {

constexpr int kNaturalSemitones[7] = {0, 2, 4, 5, 7, 9, 11};  // C D E F G A B
// Order of sharps: F C G D A E B -> letter indices 3, 0, 4, 1, 5, 2, 6
constexpr int kSharpOrder[7] = {3, 0, 4, 1, 5, 2, 6};
// Order of flats:  B E A D G C F -> letter indices 6, 2, 5, 1, 4, 0, 3
constexpr int kFlatOrder[7] = {6, 2, 5, 1, 4, 0, 3};

int letterIndex(const char c) {
  switch (std::toupper(static_cast<unsigned char>(c))) {
    case 'C':
      return 0;
    case 'D':
      return 1;
    case 'E':
      return 2;
    case 'F':
      return 3;
    case 'G':
      return 4;
    case 'A':
      return 5;
    case 'B':
    case 'H':  // German notation for B
      return 6;
    default:
      return -1;
  }
}

std::string trim(const std::string& s) {
  size_t a = 0;
  while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  size_t b = s.size();
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

std::string stripComment(const std::string& s) {
  const size_t pos = s.find('%');
  return pos == std::string::npos ? s : s.substr(0, pos);
}

// Converts an absolute diatonic index (C4 = 4*7 + 0 = 28, E4 = 30) to treble staff step (E4 = 0).
int8_t diatonicToStaffStep(const int absDiatonic) { return static_cast<int8_t>(absDiatonic - (4 * 7 + 2)); }

// Maps raw tick count to closest NoteType + dots (0..2).
void classifyDuration(const int ticks, NoteType& typeOut, uint8_t& dotsOut) {
  struct Cand {
    int ticks;
    NoteType type;
    uint8_t dots;
  };
  static constexpr Cand kCands[] = {
      {1440, NoteType::Whole, 1},       {960, NoteType::Whole, 0},       {840, NoteType::Half, 2},
      {720, NoteType::Half, 1},         {480, NoteType::Half, 0},        {420, NoteType::Quarter, 2},
      {360, NoteType::Quarter, 1},      {240, NoteType::Quarter, 0},     {210, NoteType::Eighth, 2},
      {180, NoteType::Eighth, 1},       {120, NoteType::Eighth, 0},      {105, NoteType::Sixteenth, 2},
      {90, NoteType::Sixteenth, 1},     {60, NoteType::Sixteenth, 0},    {45, NoteType::ThirtySecond, 1},
      {30, NoteType::ThirtySecond, 0},
  };
  int bestDiff = 999999;
  NoteType bestType = NoteType::Eighth;
  uint8_t bestDots = 0;
  for (const auto& c : kCands) {
    const int d = std::abs(ticks - c.ticks);
    if (d < bestDiff) {
      bestDiff = d;
      bestType = c.type;
      bestDots = c.dots;
    }
  }
  typeOut = bestType;
  dotsOut = bestDots;
}

int fifthsForTonic(const int letter, const int acc) {
  // C=0, G=1, D=2, A=3, E=4, B=5, F=-1
  static constexpr int kBase[7] = {0, 2, 4, -1, 1, 3, 5};
  return kBase[letter] + acc * 7;
}

int modeOffset(const std::string& modeLower) {
  if (modeLower.empty() || modeLower.rfind("maj", 0) == 0 || modeLower.rfind("ion", 0) == 0) return 0;
  if (modeLower == "m" || modeLower.rfind("min", 0) == 0 || modeLower.rfind("aeo", 0) == 0) return -3;
  if (modeLower.rfind("mix", 0) == 0) return -1;
  if (modeLower.rfind("dor", 0) == 0) return -2;
  if (modeLower.rfind("phr", 0) == 0) return -4;
  if (modeLower.rfind("loc", 0) == 0) return -5;
  if (modeLower.rfind("lyd", 0) == 0) return 1;
  return 0;
}

void fillLetterAccFromFifths(KeySig& ks) {
  for (int i = 0; i < 7; ++i) ks.letterAcc[i] = 0;
  if (ks.fifths > 0) {
    const int n = std::min<int>(ks.fifths, 7);
    for (int i = 0; i < n; ++i) ks.letterAcc[kSharpOrder[i]] = 1;
  } else if (ks.fifths < 0) {
    const int n = std::min<int>(-ks.fifths, 7);
    for (int i = 0; i < n; ++i) ks.letterAcc[kFlatOrder[i]] = -1;
  }
}

void copyTrunc(char* dst, const size_t cap, const std::string& src) {
  if (cap == 0) return;
  const size_t n = std::min(src.size(), cap - 1);
  std::memcpy(dst, src.data(), n);
  dst[n] = '\0';
}

// Reads an ABC duration fraction (e.g., "2", "/2", "/", "//", "3/2") starting at `pos`.
// Returns multiplier num/den relative to unit length.
void parseDurationMultiplier(const std::string& s, size_t& pos, int& mulNum, int& mulDen) {
  mulNum = 1;
  mulDen = 1;
  if (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
    int v = 0;
    while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
      v = v * 10 + (s[pos++] - '0');
    }
    if (v > 0) mulNum = v;
  }
  while (pos < s.size() && s[pos] == '/') {
    ++pos;
    if (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
      int v = 0;
      while (pos < s.size() && std::isdigit(static_cast<unsigned char>(s[pos]))) {
        v = v * 10 + (s[pos++] - '0');
      }
      if (v > 0) mulDen *= v;
    } else {
      mulDen *= 2;
    }
  }
}

bool parseFraction(const std::string& raw, int& num, int& den) {
  const std::string s = trim(stripComment(raw));
  const size_t slash = s.find('/');
  if (slash == std::string::npos) return false;
  num = std::atoi(s.substr(0, slash).c_str());
  den = std::atoi(s.substr(slash + 1).c_str());
  return num > 0 && den > 0;
}

void applyBrokenRhythm(Item& prev, Item& curr, const int brokenDir) {
  // brokenDir > 0: prev longer (> or >>), brokenDir < 0: prev shorter (< or <<)
  const int steps = std::abs(brokenDir);
  // 1 step (>): 3/2 and 1/2; 2 steps (>>): 7/4 and 1/4
  const int numLong = (steps == 1) ? 3 : 7;
  const int numShort = 1;
  const int denom = (steps == 1) ? 2 : 4;
  if (brokenDir > 0) {
    prev.durTicks = static_cast<uint16_t>(std::max(15, static_cast<int>(prev.durTicks) * numLong / denom));
    curr.durTicks = static_cast<uint16_t>(std::max(15, static_cast<int>(curr.durTicks) * numShort / denom));
  } else {
    prev.durTicks = static_cast<uint16_t>(std::max(15, static_cast<int>(prev.durTicks) * numShort / denom));
    curr.durTicks = static_cast<uint16_t>(std::max(15, static_cast<int>(curr.durTicks) * numLong / denom));
  }
  classifyDuration(prev.durTicks, prev.noteType, prev.dots);
  classifyDuration(curr.durTicks, curr.noteType, curr.dots);
}

// Transposes a single pitch token inside a chord symbol (e.g. "F#", "Bb") by `semitones`.
std::string transposeChordRoot(const std::string& root, const int semitones, const bool preferFlats) {
  if (root.empty()) return root;
  const int li = letterIndex(root[0]);
  if (li < 0) return root;
  int pc = kNaturalSemitones[li];
  if (root.size() > 1) {
    if (root[1] == '#') pc += 1;
    else if (root[1] == 'b') pc -= 1;
  }
  pc = ((pc + semitones) % 12 + 12) % 12;
  static constexpr const char* kSharps[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  static constexpr const char* kFlats[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
  return preferFlats ? kFlats[pc] : kSharps[pc];
}

void transposeChordSymbol(char* chord, const size_t cap, const int semitones, const bool preferFlats) {
  if (chord[0] == '\0' || semitones == 0) return;
  const std::string s(chord);
  // Skip non-chord annotations like "^B", "_fine", "D.C."
  if (s[0] < 'A' || s[0] > 'G') return;
  size_t rEnd = 1;
  if (rEnd < s.size() && (s[rEnd] == '#' || s[rEnd] == 'b')) ++rEnd;
  std::string out = transposeChordRoot(s.substr(0, rEnd), semitones, preferFlats);

  const size_t slash = s.find('/', rEnd);
  if (slash == std::string::npos) {
    out += s.substr(rEnd);
  } else {
    out += s.substr(rEnd, slash - rEnd + 1);
    const size_t bStart = slash + 1;
    if (bStart < s.size() && s[bStart] >= 'A' && s[bStart] <= 'G') {
      size_t bEnd = bStart + 1;
      if (bEnd < s.size() && (s[bEnd] == '#' || s[bEnd] == 'b')) ++bEnd;
      out += transposeChordRoot(s.substr(bStart, bEnd - bStart), semitones, preferFlats);
      out += s.substr(bEnd);
    } else {
      out += s.substr(bStart);
    }
  }
  copyTrunc(chord, cap, out);
}

void keyLabelFromFifths(const int fifths, const bool minor, char* buf, const size_t cap) {
  static constexpr const char* kMaj[15] = {"Cb", "Gb", "Db", "Ab", "Eb", "Bb", "F", "C",
                                           "G",  "D",  "A",  "E",  "B",  "F#", "C#"};
  static constexpr const char* kMin[15] = {"Abm", "Ebm", "Bbm", "Fm",  "Cm",  "Gm",  "Dm", "Am",
                                           "Em",  "Bm",  "F#m", "C#m", "G#m", "D#m", "A#m"};
  const int idx = std::max(0, std::min(14, fifths + 7));
  copyTrunc(buf, cap, minor ? kMin[idx] : kMaj[idx]);
}

}  // namespace

KeySig parseKeySpec(const std::string& raw) {
  KeySig ks{};
  std::string s = trim(stripComment(raw));
  if (s.empty() || s == "none" || s == "HP" || s == "Hp") {
    copyTrunc(ks.label, sizeof(ks.label), s.empty() ? "C" : s);
    return ks;
  }

  size_t pos = 0;
  const char tonicChar = static_cast<char>(std::toupper(static_cast<unsigned char>(s[pos])));
  const int tonicLi = letterIndex(tonicChar);
  if (tonicLi < 0) {
    copyTrunc(ks.label, sizeof(ks.label), "C");
    return ks;
  }
  ++pos;

  int tonicAcc = 0;
  if (pos < s.size() && (s[pos] == '#' || s[pos] == 'b')) {
    tonicAcc = (s[pos] == '#') ? 1 : -1;
    ++pos;
  }

  while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;

  // Read optional mode token (maj, min, m, dor, phr, lyd, mix, loc, aeo, ion).
  std::string modeToken;
  const size_t modeStart = pos;
  while (pos < s.size() && std::isalpha(static_cast<unsigned char>(s[pos]))) {
    modeToken.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(s[pos]))));
    ++pos;
  }
  bool explicitOnly = false;
  if (modeToken == "exp") {
    explicitOnly = true;
    modeToken.clear();
  } else {
    // Check if the token is actually a recognized mode; otherwise rewind.
    const bool knownMode =
        modeToken.empty() || modeToken == "m" || modeToken.rfind("maj", 0) == 0 || modeToken.rfind("min", 0) == 0 ||
        modeToken.rfind("ion", 0) == 0 || modeToken.rfind("aeo", 0) == 0 || modeToken.rfind("dor", 0) == 0 ||
        modeToken.rfind("phr", 0) == 0 || modeToken.rfind("lyd", 0) == 0 || modeToken.rfind("mix", 0) == 0 ||
        modeToken.rfind("loc", 0) == 0;
    if (!knownMode) {
      pos = modeStart;
      modeToken.clear();
    }
  }

  if (!explicitOnly) {
    int f = fifthsForTonic(tonicLi, tonicAcc) + modeOffset(modeToken);
    if (f > 7) f -= 12;
    if (f < -7) f += 12;
    ks.fifths = static_cast<int8_t>(std::max(-7, std::min(7, f)));
    fillLetterAccFromFifths(ks);
  }

  // Parse optional "exp" and explicit accidentals like "^f", "_b", "=b", "^F".
  while (pos < s.size()) {
    while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;
    if (pos >= s.size()) break;
    if (s.compare(pos, 3, "exp") == 0 && (pos + 3 >= s.size() || std::isspace(static_cast<unsigned char>(s[pos + 3])))) {
      ks.fifths = 0;
      for (int i = 0; i < 7; ++i) ks.letterAcc[i] = 0;
      ks.hasExplicitExtras = true;
      pos += 3;
      continue;
    }
    int acc = 99;
    if (s[pos] == '^') {
      acc = 1;
      ++pos;
      if (pos < s.size() && s[pos] == '^') {
        acc = 2;
        ++pos;
      }
    } else if (s[pos] == '_') {
      acc = -1;
      ++pos;
      if (pos < s.size() && s[pos] == '_') {
        acc = -2;
        ++pos;
      }
    } else if (s[pos] == '=') {
      acc = 0;
      ++pos;
    }
    if (acc != 99 && pos < s.size()) {
      const int li = letterIndex(s[pos]);
      if (li >= 0) {
        ks.letterAcc[li] = static_cast<int8_t>(acc);
        ks.hasExplicitExtras = true;
        ++pos;
        continue;
      }
    }
    // Stop at unknown tokens (e.g. clef=treble, transpose=..., stray notes on broken lines).
    break;
  }

  // Build concise display label (stop before stray barlines).
  std::string cleanLabel;
  for (size_t i = 0; i < s.size() && i < 16; ++i) {
    if (s[i] == '|') break;
    cleanLabel.push_back(s[i]);
  }
  cleanLabel = trim(cleanLabel);
  copyTrunc(ks.label, sizeof(ks.label), cleanLabel.empty() ? "C" : cleanLabel);
  return ks;
}

Meter parseMeterSpec(const std::string& raw) {
  Meter m{};
  const std::string s = trim(stripComment(raw));
  if (s.empty() || s == "none") {
    m.freeMeter = true;
    m.num = 4;
    m.den = 4;
    return m;
  }
  if (s == "C") {
    m.num = 4;
    m.den = 4;
    m.commonTime = true;
    return m;
  }
  if (s == "C|") {
    m.num = 2;
    m.den = 2;
    m.cutTime = true;
    return m;
  }
  int num = 4;
  int den = 4;
  if (parseFraction(s, num, den)) {
    m.num = static_cast<uint8_t>(std::max(1, std::min(32, num)));
    m.den = static_cast<uint8_t>(std::max(1, std::min(32, den)));
  }
  return m;
}

std::vector<TuneHeaderEntry> listTunesInAbc(const std::string& abcText, const int maxTunes) {
  std::vector<TuneHeaderEntry> result;
  size_t pos = 0;
  int currentIndex = -1;
  bool gotTitle = false;

  while (pos < abcText.size()) {
    size_t nl = abcText.find('\n', pos);
    if (nl == std::string::npos) nl = abcText.size();
    std::string line = abcText.substr(pos, nl - pos);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    pos = (nl < abcText.size()) ? nl + 1 : abcText.size();

    const std::string s = trim(line);
    if (s.size() >= 2 && s[0] == 'X' && s[1] == ':') {
      if (static_cast<int>(result.size()) >= maxTunes) break;
      ++currentIndex;
      gotTitle = false;
      TuneHeaderEntry e;
      e.tuneIndex = currentIndex;
      e.xNumber = trim(s.substr(2));
      result.push_back(std::move(e));
    } else if (s.size() >= 2 && s[0] == 'T' && s[1] == ':' && currentIndex >= 0 && !gotTitle) {
      result.back().title = trim(s.substr(2));
      gotTitle = true;
    }
  }
  if (result.empty()) {
    TuneHeaderEntry e;
    e.tuneIndex = 0;
    e.xNumber = "1";
    result.push_back(std::move(e));
  }
  return result;
}

bool parseAbc(const std::string& abcText, Tune& out, const int tuneIndex) {
  out = Tune{};
  out.meter = parseMeterSpec("4/4");
  out.key = parseKeySpec("C");

  // Locate start/end lines for `tuneIndex`.
  std::vector<std::string> lines;
  {
    int curX = -1;
    bool seenAnyX = false;
    size_t pos = 0;
    while (pos < abcText.size()) {
      size_t nl = abcText.find('\n', pos);
      if (nl == std::string::npos) nl = abcText.size();
      std::string line = abcText.substr(pos, nl - pos);
      if (!line.empty() && line.back() == '\r') line.pop_back();
      pos = (nl < abcText.size()) ? nl + 1 : abcText.size();

      const std::string st = trim(line);
      if (st.size() >= 2 && st[0] == 'X' && st[1] == ':') {
        seenAnyX = true;
        ++curX;
        if (curX > tuneIndex) break;
      }
      if (!seenAnyX && tuneIndex == 0) {
        lines.push_back(std::move(line));
      } else if (curX == tuneIndex) {
        lines.push_back(std::move(line));
      }
    }
  }

  if (lines.empty()) return false;

  int unitNum = 1;
  int unitDen = 8;
  bool unitExplicit = false;
  bool inBody = false;

  // Active musical state across the body.
  KeySig activeKey = out.key;
  Meter activeMeter = out.meter;
  std::string activeVoice;
  std::string primaryVoice;

  // Bar accidental state: indexed by absDiatonic (0..83, octave*7 + letter).
  constexpr int kMaxDiatonic = 96;
  int8_t barAcc[kMaxDiatonic];
  bool barHasAcc[kMaxDiatonic];
  bool tiedCarried[kMaxDiatonic];
  int8_t tiedAcc[kMaxDiatonic];
  auto resetBar = [&]() {
    std::memset(barHasAcc, 0, sizeof(barHasAcc));
    std::memset(barAcc, 0, sizeof(barAcc));
  };
  resetBar();
  std::memset(tiedCarried, 0, sizeof(tiedCarried));
  std::memset(tiedAcc, 0, sizeof(tiedAcc));

  bool pendingTieFromPrev = false;
  int pendingTieMidi = -1;
  int brokenDir = 0;  // >0 for >, <0 for <
  bool pendingSlurStart = false;
  bool pendingStaccato = false;
  bool pendingFermata = false;
  std::string pendingChord;

  // Active tuplet state: next `tupletRem` notes scaled by tupletQ / tupletP.
  int tupletP = 1;
  int tupletQ = 1;
  int tupletRem = 0;
  int tupletStartNum = 0;
  int tupletStartCount = 0;

  int playableIdx = 0;

  auto unitTicks = [&]() -> int {
    const int t = kWholeTicks * unitNum / std::max(1, unitDen);
    return std::max(15, t);
  };

  auto applyKeySig = [&](const KeySig& ks, const bool emitItem) {
    activeKey = ks;
    resetBar();
    if (emitItem && !out.items.empty()) {
      Item it{};
      it.kind = ItemKind::KeyChange;
      it.keyChange = ks;
      out.items.push_back(it);
    }
  };

  auto applyMeter = [&](const Meter& m, const bool emitItem) {
    activeMeter = m;
    if (!unitExplicit) {
      // ABC 2.1 default: 1/8 when meter >= 3/4, else 1/16.
      if (m.freeMeter || static_cast<int>(m.num) * 4 >= static_cast<int>(m.den) * 3) {
        unitNum = 1;
        unitDen = 8;
      } else {
        unitNum = 1;
        unitDen = 16;
      }
    }
    if (emitItem && !out.items.empty()) {
      Item it{};
      it.kind = ItemKind::MeterChange;
      it.meterChange = m;
      out.items.push_back(it);
    }
  };

  auto parseSinglePitch = [&](const std::string& s, size_t& pos, int& absDiatonicOut, int& midiOut,
                              Accidental& dispAccOut) -> bool {
    const size_t save = pos;
    bool hasExplicitAcc = false;
    int explicitAcc = 0;
    if (pos < s.size() && (s[pos] == '^' || s[pos] == '_' || s[pos] == '=')) {
      hasExplicitAcc = true;
      if (s[pos] == '^') {
        explicitAcc = 1;
        ++pos;
        if (pos < s.size() && s[pos] == '^') {
          explicitAcc = 2;
          ++pos;
        }
      } else if (s[pos] == '_') {
        explicitAcc = -1;
        ++pos;
        if (pos < s.size() && s[pos] == '_') {
          explicitAcc = -2;
          ++pos;
        }
      } else {
        explicitAcc = 0;
        ++pos;
      }
    }

    if (pos >= s.size() || !((s[pos] >= 'A' && s[pos] <= 'G') || (s[pos] >= 'a' && s[pos] <= 'g'))) {
      pos = save;
      return false;
    }

    const char ch = s[pos++];
    const bool lower = (ch >= 'a' && ch <= 'g');
    const int li = letterIndex(ch);
    int oct = lower ? 5 : 4;
    while (pos < s.size() && (s[pos] == '\'' || s[pos] == ',')) {
      if (s[pos] == '\'') ++oct;
      else --oct;
      ++pos;
    }
    const int absD = std::max(0, std::min(kMaxDiatonic - 1, oct * 7 + li));

    int soundingAcc = activeKey.letterAcc[li];
    if (hasExplicitAcc) {
      soundingAcc = explicitAcc;
      if (!tiedCarried[absD]) {
        barHasAcc[absD] = true;
        barAcc[absD] = static_cast<int8_t>(explicitAcc);
      }
      if (explicitAcc == 0) dispAccOut = Accidental::Natural;
      else if (explicitAcc == 1) dispAccOut = Accidental::Sharp;
      else if (explicitAcc == 2) dispAccOut = Accidental::DoubleSharp;
      else if (explicitAcc == -1) dispAccOut = Accidental::Flat;
      else dispAccOut = Accidental::DoubleFlat;
    } else if (tiedCarried[absD]) {
      soundingAcc = tiedAcc[absD];
      dispAccOut = Accidental::None;
    } else if (barHasAcc[absD]) {
      soundingAcc = barAcc[absD];
      dispAccOut = Accidental::None;
    } else {
      dispAccOut = Accidental::None;
    }

    absDiatonicOut = absD;
    midiOut = (oct + 1) * 12 + kNaturalSemitones[li] + soundingAcc;
    return true;
  };

  for (const std::string& rawLine : lines) {
    const std::string trimmed = trim(rawLine);
    if (trimmed.empty() || trimmed[0] == '%') continue;

    // Header or body info field? (e.g. "T:...", "K:...", "w:...", NOT ":|")
    if (trimmed.size() >= 2 && std::isalpha(static_cast<unsigned char>(trimmed[0])) && trimmed[1] == ':' &&
        (trimmed.size() < 3 || (trimmed[2] != '|' && trimmed[2] != ':'))) {
      const char field = trimmed[0];
      const std::string val = trim(stripComment(trimmed.substr(2)));

      if (field == 'T') {
        if (out.title.empty()) out.title = val;
      } else if (field == 'C') {
        if (out.composer.empty()) out.composer = val;
      } else if (field == 'O') {
        if (out.origin.empty()) out.origin = val;
      } else if (field == 'R') {
        if (out.rhythm.empty()) out.rhythm = val;
      } else if (field == 'Q') {
        if (out.tempoText.empty()) out.tempoText = val;
      } else if (field == 'M') {
        const Meter m = parseMeterSpec(val);
        if (!inBody) out.meter = m;
        applyMeter(m, inBody);
      } else if (field == 'L') {
        int n = 1, d = 8;
        if (parseFraction(val, n, d)) {
          unitNum = n;
          unitDen = d;
          unitExplicit = true;
        }
      } else if (field == 'K') {
        const KeySig ks = parseKeySpec(val);
        if (!inBody) {
          out.key = ks;
          inBody = true;
        }
        applyKeySig(ks, out.items.size() > 0);
        // Handle rare broken files where notes appear on the K: line after a '|'
        const size_t pipePos = trimmed.find('|', 2);
        if (pipePos == std::string::npos) continue;
        // Fall through to parse notes after pipe if present (rare edge case)
      } else if (field == 'V') {
        // Extract voice ID (first token)
        std::string vid;
        for (char c : val) {
          if (std::isspace(static_cast<unsigned char>(c))) break;
          vid.push_back(c);
        }
        if (primaryVoice.empty()) primaryVoice = vid;
        activeVoice = vid;
        resetBar();
        continue;
      } else {
        // Skip w:, W:, N:, S:, Z:, P:, X:, etc.
        continue;
      }
      continue;
    }

    if (!inBody) continue;
    // If multi-voice tune, only engrave the primary (first) melody voice.
    if (!primaryVoice.empty() && !activeVoice.empty() && activeVoice != primaryVoice) continue;

    // Parse music line body.
    const std::string line = stripComment(rawLine);
    size_t pos = 0;
    const size_t startItemCount = out.items.size();

    while (pos < line.size()) {
      const char c = line[pos];

      // Whitespace breaks beaming!
      if (std::isspace(static_cast<unsigned char>(c))) {
        if (!out.items.empty() && out.items.back().kind == ItemKind::Note) {
          out.items.back().beamBreakAfter = true;
        }
        ++pos;
        continue;
      }

      // Chord symbol / text annotation "..."
      if (c == '"') {
        const size_t end = line.find('"', pos + 1);
        if (end == std::string::npos) break;
        const std::string sym = trim(line.substr(pos + 1, end - pos - 1));
        if (!sym.empty() && sym[0] != '_' && sym[0] != '<' && sym[0] != '>' && sym[0] != '@') {
          if (sym[0] == '^') {
            // Keep short section labels like "^A" / "^B" only if no chord pending.
            if (pendingChord.empty() && sym.size() <= 8) pendingChord = sym.substr(1);
          } else {
            pendingChord = sym;
          }
        }
        pos = end + 1;
        continue;
      }

      // Decoration !...! or +...+
      if (c == '!' || c == '+') {
        const size_t end = line.find(c, pos + 1);
        if (end == std::string::npos) {
          ++pos;
          continue;
        }
        const std::string dec = line.substr(pos + 1, end - pos - 1);
        if (dec == "fermata" || dec == "invertedfermata") pendingFermata = true;
        pos = end + 1;
        continue;
      }

      // Grace notes {...} — skip cleanly.
      if (c == '{') {
        const size_t end = line.find('}', pos + 1);
        pos = (end == std::string::npos) ? line.size() : end + 1;
        continue;
      }

      // Tuplet (3, (5:4:5 or Slur (
      if (c == '(') {
        if (pos + 1 < line.size() && std::isdigit(static_cast<unsigned char>(line[pos + 1]))) {
          ++pos;
          int p = 0;
          while (pos < line.size() && std::isdigit(static_cast<unsigned char>(line[pos]))) {
            p = p * 10 + (line[pos++] - '0');
          }
          int q = 0;
          int r = 0;
          if (pos < line.size() && line[pos] == ':') {
            ++pos;
            while (pos < line.size() && std::isdigit(static_cast<unsigned char>(line[pos]))) {
              q = q * 10 + (line[pos++] - '0');
            }
            if (pos < line.size() && line[pos] == ':') {
              ++pos;
              while (pos < line.size() && std::isdigit(static_cast<unsigned char>(line[pos]))) {
                r = r * 10 + (line[pos++] - '0');
              }
            }
          }
          if (p >= 2) {
            if (q <= 0) {
              // ABC standard default q for compound vs simple meters
              const bool compound = (activeMeter.den == 8 && (activeMeter.num == 6 || activeMeter.num == 9 ||
                                                              activeMeter.num == 12));
              if (p == 2) q = 3;
              else if (p == 3) q = 2;
              else if (p == 4) q = 3;
              else if (p == 6) q = 2;
              else q = compound ? 3 : 2;
            }
            if (r <= 0) r = p;
            tupletP = p;
            tupletQ = q;
            tupletRem = r;
            tupletStartNum = p;
            tupletStartCount = r;
          }
        } else {
          pendingSlurStart = true;
          ++pos;
        }
        continue;
      }

      if (c == ')') {
        if (!out.items.empty() && out.items.back().kind == ItemKind::Note) {
          out.items.back().slurEnd = true;
        }
        ++pos;
        continue;
      }

      // Tie '-'
      if (c == '-') {
        if (!out.items.empty() && out.items.back().kind == ItemKind::Note) {
          out.items.back().tiedToNext = true;
          pendingTieFromPrev = true;
          pendingTieMidi = out.items.back().midiPitch;
        }
        ++pos;
        continue;
      }

      // Broken rhythm '>' / '<'
      if (c == '>' || c == '<') {
        int count = 0;
        while (pos < line.size() && line[pos] == c) {
          ++count;
          ++pos;
        }
        brokenDir = (c == '>') ? std::min(count, 2) : -std::min(count, 2);
        continue;
      }

      // Short decorations: '.' staccato, 'H' fermata, others ignored.
      if (c == '.') {
        pendingStaccato = true;
        ++pos;
        continue;
      }
      if (c == 'H') {
        pendingFermata = true;
        ++pos;
        continue;
      }
      if (c == '~' || c == 'L' || c == 'M' || c == 'O' || c == 'P' || c == 'S' || c == 'T' || c == 'u' || c == 'v' ||
          c == '\\' || c == '`') {
        ++pos;
        continue;
      }

      // Inline field [K:...], [M:...], [L:...], etc.
      if (c == '[' && pos + 2 < line.size() && std::isalpha(static_cast<unsigned char>(line[pos + 1])) &&
          line[pos + 2] == ':') {
        const size_t end = line.find(']', pos + 3);
        const char f = line[pos + 1];
        const std::string val =
            (end == std::string::npos) ? trim(line.substr(pos + 3)) : trim(line.substr(pos + 3, end - (pos + 3)));
        if (f == 'K') {
          applyKeySig(parseKeySpec(val), true);
        } else if (f == 'M') {
          applyMeter(parseMeterSpec(val), true);
        } else if (f == 'L') {
          int n = 1, d = 8;
          if (parseFraction(val, n, d)) {
            unitNum = n;
            unitDen = d;
            unitExplicit = true;
          }
        }
        pos = (end == std::string::npos) ? line.size() : end + 1;
        continue;
      }

      // Volta shorthand "[1" or "[2" (without preceding '|')
      if (c == '[' && pos + 1 < line.size() && (line[pos + 1] == '1' || line[pos + 1] == '2')) {
        const uint8_t v = static_cast<uint8_t>(line[pos + 1] - '0');
        pos += 2;
        if (!out.items.empty() && out.items.back().kind == ItemKind::Bar) {
          out.items.back().volta = v;
        } else {
          Item b{};
          b.kind = ItemKind::Bar;
          b.barKind = BarKind::Single;
          b.volta = v;
          out.items.push_back(b);
          resetBar();
        }
        continue;
      }

      // Barlines: |, ||, |], [|, |:, :|, ::, :|:
      if (c == '|' || c == ':' || (c == '[' && pos + 1 < line.size() && line[pos + 1] == '|')) {
        if (!out.items.empty() && out.items.back().kind == ItemKind::Note) {
          out.items.back().beamBreakAfter = true;
        }
        BarKind bk = BarKind::Single;
        if (line.compare(pos, 3, ":|:") == 0) {
          bk = BarKind::RepeatBoth;
          pos += 3;
        } else if (line.compare(pos, 2, "::") == 0) {
          bk = BarKind::RepeatBoth;
          pos += 2;
        } else if (line.compare(pos, 2, "|:") == 0) {
          bk = BarKind::RepeatStart;
          pos += 2;
        } else if (line.compare(pos, 2, ":|") == 0) {
          bk = BarKind::RepeatEnd;
          pos += 2;
        } else if (line.compare(pos, 2, "||") == 0) {
          bk = BarKind::Double;
          pos += 2;
        } else if (line.compare(pos, 2, "|]") == 0) {
          bk = BarKind::End;
          pos += 2;
        } else if (line.compare(pos, 2, "[|") == 0) {
          bk = BarKind::Start;
          pos += 2;
        } else if (c == '|') {
          bk = BarKind::Single;
          ++pos;
        } else {
          ++pos;
          continue;
        }

        uint8_t volta = 0;
        if (pos < line.size() && (line[pos] == '1' || line[pos] == '2')) {
          volta = static_cast<uint8_t>(line[pos++] - '0');
        } else if (pos + 1 < line.size() && line[pos] == '[' && (line[pos + 1] == '1' || line[pos + 1] == '2')) {
          volta = static_cast<uint8_t>(line[pos + 1] - '0');
          pos += 2;
        }

        // Preserve tied accidental across barline, clear all others.
        std::memset(tiedCarried, 0, sizeof(tiedCarried));
        if (pendingTieFromPrev && !out.items.empty() && out.items.back().kind == ItemKind::Note) {
          const int absD = out.items.back().diatonicStep + (4 * 7 + 2);
          if (absD >= 0 && absD < kMaxDiatonic && barHasAcc[absD]) {
            tiedCarried[absD] = true;
            tiedAcc[absD] = barAcc[absD];
          }
        }
        resetBar();

        Item b{};
        b.kind = ItemKind::Bar;
        b.barKind = bk;
        b.volta = volta;
        out.items.push_back(b);
        continue;
      }

      // Rests: z, Z, x
      if (c == 'z' || c == 'Z' || c == 'x') {
        ++pos;
        if (!out.items.empty() && out.items.back().kind == ItemKind::Note) {
          out.items.back().beamBreakAfter = true;
        }
        int mNum = 1, mDen = 1;
        parseDurationMultiplier(line, pos, mNum, mDen);
        Item r{};
        r.kind = ItemKind::Rest;
        r.invisibleRest = (c == 'x');
        if (c == 'Z') {
          r.multiBarRest = static_cast<uint8_t>(std::max(1, std::min(99, mNum)));
          r.durTicks = static_cast<uint16_t>(kWholeTicks);
          r.noteType = NoteType::Whole;
        } else {
          int ticks = unitTicks() * mNum / std::max(1, mDen);
          if (tupletRem > 0) {
            ticks = ticks * tupletQ / std::max(1, tupletP);
            --tupletRem;
          }
          r.durTicks = static_cast<uint16_t>(std::max(15, ticks));
          classifyDuration(r.durTicks, r.noteType, r.dots);
        }
        if (!pendingChord.empty()) {
          copyTrunc(r.chord, sizeof(r.chord), pendingChord);
          pendingChord.clear();
        }
        if (brokenDir != 0 && !out.items.empty() &&
            (out.items.back().kind == ItemKind::Note || out.items.back().kind == ItemKind::Rest)) {
          applyBrokenRhythm(out.items.back(), r, brokenDir);
          brokenDir = 0;
        }
        out.items.push_back(r);
        continue;
      }

      // Note chord [...] (e.g. [Acf]2)
      if (c == '[') {
        ++pos;
        struct ChordTone {
          int absD;
          int midi;
          Accidental acc;
        };
        ChordTone tones[8];
        int toneCount = 0;
        int innerNum = 1, innerDen = 1;
        bool gotInnerDur = false;

        while (pos < line.size() && line[pos] != ']') {
          int absD = 0, midi = 60;
          Accidental acc = Accidental::None;
          if (parseSinglePitch(line, pos, absD, midi, acc)) {
            int n = 1, d = 1;
            parseDurationMultiplier(line, pos, n, d);
            if (!gotInnerDur && (n != 1 || d != 1)) {
              innerNum = n;
              innerDen = d;
              gotInnerDur = true;
            }
            if (pos < line.size() && line[pos] == '-') ++pos;
            if (toneCount < 8) tones[toneCount++] = {absD, midi, acc};
          } else {
            ++pos;
          }
        }
        if (pos < line.size() && line[pos] == ']') ++pos;
        int outerNum = 1, outerDen = 1;
        parseDurationMultiplier(line, pos, outerNum, outerDen);

        if (toneCount > 0) {
          // Pick highest pitch as melody note (for recorder fingering).
          int best = 0;
          for (int i = 1; i < toneCount; ++i) {
            if (tones[i].midi > tones[best].midi) best = i;
          }
          Item it{};
          it.kind = ItemKind::Note;
          it.diatonicStep = diatonicToStaffStep(tones[best].absD);
          it.midiPitch = static_cast<int8_t>(tones[best].midi);
          it.displayedAcc = tones[best].acc;
          for (int i = 0; i < toneCount && it.chordExtraCount < 3; ++i) {
            if (i == best) continue;
            it.chordExtraSteps[it.chordExtraCount++] = diatonicToStaffStep(tones[i].absD);
          }

          int ticks = unitTicks() * (gotInnerDur ? innerNum : outerNum) /
                      std::max(1, gotInnerDur ? innerDen : outerDen);
          if (gotInnerDur && (outerNum != 1 || outerDen != 1)) {
            ticks = ticks * outerNum / std::max(1, outerDen);
          }
          if (tupletRem > 0) {
            if (tupletStartNum > 0) {
              it.tupletNum = static_cast<uint8_t>(tupletStartNum);
              it.tupletGroupLen = static_cast<uint8_t>(tupletStartCount);
              tupletStartNum = 0;
            }
            ticks = ticks * tupletQ / std::max(1, tupletP);
            --tupletRem;
          }
          it.durTicks = static_cast<uint16_t>(std::max(15, ticks));
          classifyDuration(it.durTicks, it.noteType, it.dots);
          it.noteIndex = static_cast<int16_t>(playableIdx++);
          it.slurStart = pendingSlurStart;
          pendingSlurStart = false;
          it.staccato = pendingStaccato;
          pendingStaccato = false;
          it.fermata = pendingFermata;
          pendingFermata = false;
          if (!pendingChord.empty()) {
            copyTrunc(it.chord, sizeof(it.chord), pendingChord);
            pendingChord.clear();
          }
          if (pendingTieFromPrev && it.midiPitch == pendingTieMidi) {
            it.tiedFromPrev = true;
          }
          pendingTieFromPrev = false;
          std::memset(tiedCarried, 0, sizeof(tiedCarried));
          if (brokenDir != 0 && !out.items.empty() &&
              (out.items.back().kind == ItemKind::Note || out.items.back().kind == ItemKind::Rest)) {
            applyBrokenRhythm(out.items.back(), it, brokenDir);
            brokenDir = 0;
          }
          out.items.push_back(it);
        }
        continue;
      }

      // Single note
      int absD = 0, midi = 60;
      Accidental dispAcc = Accidental::None;
      if (parseSinglePitch(line, pos, absD, midi, dispAcc)) {
        int mNum = 1, mDen = 1;
        parseDurationMultiplier(line, pos, mNum, mDen);

        Item it{};
        it.kind = ItemKind::Note;
        it.diatonicStep = diatonicToStaffStep(absD);
        it.midiPitch = static_cast<int8_t>(midi);
        it.displayedAcc = dispAcc;

        int ticks = unitTicks() * mNum / std::max(1, mDen);
        if (tupletRem > 0) {
          if (tupletStartNum > 0) {
            it.tupletNum = static_cast<uint8_t>(tupletStartNum);
            it.tupletGroupLen = static_cast<uint8_t>(tupletStartCount);
            tupletStartNum = 0;
          }
          ticks = ticks * tupletQ / std::max(1, tupletP);
          --tupletRem;
        }
        it.durTicks = static_cast<uint16_t>(std::max(15, ticks));
        classifyDuration(it.durTicks, it.noteType, it.dots);
        it.noteIndex = static_cast<int16_t>(playableIdx++);
        it.slurStart = pendingSlurStart;
        pendingSlurStart = false;
        it.staccato = pendingStaccato;
        pendingStaccato = false;
        it.fermata = pendingFermata;
        pendingFermata = false;
        if (!pendingChord.empty()) {
          copyTrunc(it.chord, sizeof(it.chord), pendingChord);
          pendingChord.clear();
        }
        if (pendingTieFromPrev && it.midiPitch == pendingTieMidi) {
          it.tiedFromPrev = true;
        }
        pendingTieFromPrev = false;
        std::memset(tiedCarried, 0, sizeof(tiedCarried));

        if (brokenDir != 0 && !out.items.empty() &&
            (out.items.back().kind == ItemKind::Note || out.items.back().kind == ItemKind::Rest)) {
          applyBrokenRhythm(out.items.back(), it, brokenDir);
          brokenDir = 0;
        }
        out.items.push_back(it);
        continue;
      }

      // Unrecognized token: skip one byte safely.
      ++pos;
    }

    if (out.items.size() > startItemCount) {
      out.items.back().beamBreakAfter = true;
      out.items.back().lineBreakAfter = true;
    }
  }

  out.playableNoteCount = playableIdx;
  return !out.items.empty();
}

void transposeTune(Tune& tune, const int semitones) {
  if (semitones == 0) return;

  // Choose circle-of-fifths move for `semitones` keeping key signature minimal.
  const int baseFifthsMove = ((7 * semitones) % 12 + 12) % 12;  // 0..11
  const int altA = baseFifthsMove;                               // sharps direction
  const int altB = baseFifthsMove - 12;                          // flats direction

  const int newFA = static_cast<int>(tune.key.fifths) + altA;
  const int newFB = static_cast<int>(tune.key.fifths) + altB;
  int deltaFifths = altA;
  if (std::abs(newFB) <= std::abs(newFA) && newFB >= -7 && newFB <= 7) {
    deltaFifths = altB;
  } else if (newFA < -7 || newFA > 7) {
    deltaFifths = altB;
  }

  auto shiftKey = [&](KeySig& ks) {
    int nf = static_cast<int>(ks.fifths) + deltaFifths;
    if (nf > 7) nf -= 12;
    if (nf < -7) nf += 12;
    const bool isMinor = std::strchr(ks.label, 'm') != nullptr && std::strstr(ks.label, "maj") == nullptr &&
                         std::strstr(ks.label, "mix") == nullptr;
    ks.fifths = static_cast<int8_t>(nf);
    ks.hasExplicitExtras = false;
    fillLetterAccFromFifths(ks);
    keyLabelFromFifths(nf, isMinor, ks.label, sizeof(ks.label));
  };

  shiftKey(tune.key);
  tune.transposeSemitones += semitones;

  const bool preferFlats = tune.key.fifths < 0;

  // Pitch-class to (letter 0..6, acc -1..+1) respecting target key signature.
  KeySig activeKey = tune.key;
  constexpr int kMaxDiatonic = 96;
  int8_t barAcc[kMaxDiatonic];
  bool barHasAcc[kMaxDiatonic];
  auto resetBar = [&]() {
    std::memset(barHasAcc, 0, sizeof(barHasAcc));
    std::memset(barAcc, 0, sizeof(barAcc));
  };
  resetBar();

  auto spellMidi = [&](const int midi, int& absDOut, Accidental& dispOut) {
    const int pc = ((midi % 12) + 12) % 12;
    const int oct = (midi - pc) / 12 - 1;
    // First check if `pc` is a diatonic pitch of the active key signature.
    int bestLetter = -1;
    int bestAcc = 0;
    int bestOct = oct;
    for (int l = 0; l < 7; ++l) {
      const int kpc = ((kNaturalSemitones[l] + activeKey.letterAcc[l]) % 12 + 12) % 12;
      if (kpc == pc) {
        bestLetter = l;
        bestAcc = activeKey.letterAcc[l];
        // Handle Cb/B# octave wrap
        if (l == 0 && bestAcc == -1 && pc == 11) bestOct = oct + 1;
        else if (l == 6 && bestAcc == 1 && pc == 0) bestOct = oct - 1;
        break;
      }
    }
    if (bestLetter < 0) {
      // Chromatic pitch: prefer sharp or flat according to key signature.
      static constexpr int kSharpLetter[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6};
      static constexpr int kSharpAcc[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};
      static constexpr int kFlatLetter[12] = {0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6};
      static constexpr int kFlatAcc[12] = {0, -1, 0, -1, 0, 0, -1, 0, -1, 0, -1, 0};
      const bool useFlat = activeKey.fifths < 0;
      bestLetter = useFlat ? kFlatLetter[pc] : kSharpLetter[pc];
      bestAcc = useFlat ? kFlatAcc[pc] : kSharpAcc[pc];
    }

    absDOut = std::max(0, std::min(kMaxDiatonic - 1, bestOct * 7 + bestLetter));
    const int currentAcc = barHasAcc[absDOut] ? barAcc[absDOut] : activeKey.letterAcc[bestLetter];
    if (bestAcc != currentAcc) {
      barHasAcc[absDOut] = true;
      barAcc[absDOut] = static_cast<int8_t>(bestAcc);
      if (bestAcc == 0) dispOut = Accidental::Natural;
      else if (bestAcc > 0) dispOut = Accidental::Sharp;
      else dispOut = Accidental::Flat;
    } else {
      dispOut = Accidental::None;
    }
  };

  for (Item& it : tune.items) {
    if (it.kind == ItemKind::Bar) {
      resetBar();
    } else if (it.kind == ItemKind::KeyChange) {
      shiftKey(it.keyChange);
      activeKey = it.keyChange;
      resetBar();
    } else if (it.kind == ItemKind::Rest) {
      transposeChordSymbol(it.chord, sizeof(it.chord), semitones, activeKey.fifths < 0 || preferFlats);
    } else if (it.kind == ItemKind::Note) {
      const int oldStep = it.diatonicStep;
      const int newMidi = std::max(36, std::min(108, static_cast<int>(it.midiPitch) + semitones));
      int absD = 0;
      Accidental disp = Accidental::None;
      spellMidi(newMidi, absD, disp);
      const int newStep = diatonicToStaffStep(absD);
      const int stepDelta = newStep - oldStep;
      it.midiPitch = static_cast<int8_t>(newMidi);
      it.diatonicStep = static_cast<int8_t>(newStep);
      it.displayedAcc = it.tiedFromPrev ? Accidental::None : disp;
      for (uint8_t i = 0; i < it.chordExtraCount; ++i) {
        it.chordExtraSteps[i] = static_cast<int8_t>(it.chordExtraSteps[i] + stepDelta);
      }
      transposeChordSymbol(it.chord, sizeof(it.chord), semitones, activeKey.fifths < 0 || preferFlats);
    }
  }
}

std::vector<int> uniquePitchesSorted(const Tune& tune) {
  std::vector<int> pitches;
  for (const Item& it : tune.items) {
    if (it.kind != ItemKind::Note) continue;
    const int p = it.midiPitch;
    if (std::find(pitches.begin(), pitches.end(), p) == pitches.end()) {
      pitches.push_back(p);
    }
  }
  std::sort(pitches.begin(), pitches.end());
  return pitches;
}

}  // namespace recorder
