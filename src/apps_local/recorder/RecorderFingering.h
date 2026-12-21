#pragma once

#include <cstdint>

namespace recorder {

enum class FingeringSystem : uint8_t {
  German = 0,
  Baroque = 1,
  DiziD = 2,
};

enum class FingeringMode : uint8_t {
  Off = 0,
  Marked = 1,
  Full = 2,
};

enum class HoleState : uint8_t {
  Open = 0,
  Half = 1,
  Closed = 2,
};

struct Fingering {
  uint8_t holesPerHand = 4;  // 4 for recorder (left thumb + 3, right 4), 3 for Dizi D
  bool hasThumb = true;      // true for recorder (left[0] is thumb hole), false for Dizi D
  HoleState left[4] = {HoleState::Open, HoleState::Open, HoleState::Open, HoleState::Open};
  HoleState right[4] = {HoleState::Open, HoleState::Open, HoleState::Open, HoleState::Open};
};

inline const char* systemShortName(const FingeringSystem sys) {
  switch (sys) {
    case FingeringSystem::German:
      return "GER";
    case FingeringSystem::Baroque:
      return "BAR";
    case FingeringSystem::DiziD:
      return "DIZI";
  }
  return "GER";
}

inline const char* systemLongName(const FingeringSystem sys) {
  switch (sys) {
    case FingeringSystem::German:
      return "GERMAN";
    case FingeringSystem::Baroque:
      return "BAROQUE";
    case FingeringSystem::DiziD:
      return "DIZI D";
  }
  return "GERMAN";
}

inline const char* fingeringModeShortName(const FingeringMode mode) {
  switch (mode) {
    case FingeringMode::Off:
      return "OFF";
    case FingeringMode::Marked:
      return "MARKED";
    case FingeringMode::Full:
      return "FULL";
  }
  return "OFF";
}

namespace detail {

constexpr HoleState O = HoleState::Open;
constexpr HoleState P = HoleState::Half;
constexpr HoleState C = HoleState::Closed;

struct Compact4 {
  HoleState l[4];
  HoleState r[4];
};

struct Compact3 {
  HoleState l[3];
  HoleState r[3];
};

// Recorder Baroque fingerings: MIDI 60 (C4 / ABC 'C') through MIDI 86 (D6 / ABC "d'").
// Ported verbatim from Recorder/js/fingering/fingering-manager.js.
constexpr int kRecMinMidi = 60;
constexpr int kRecMaxMidi = 86;
constexpr Compact4 kBaroque[kRecMaxMidi - kRecMinMidi + 1] = {
    {{C, C, C, C}, {C, C, C, C}},  // 60 C
    {{C, C, C, C}, {C, C, C, P}},  // 61 ^C
    {{C, C, C, C}, {C, C, C, O}},  // 62 D
    {{C, C, C, C}, {C, C, P, O}},  // 63 ^D
    {{C, C, C, C}, {C, C, O, O}},  // 64 E
    {{C, C, C, C}, {C, O, C, C}},  // 65 F
    {{C, C, C, C}, {O, C, C, O}},  // 66 ^F
    {{C, C, C, C}, {O, O, O, O}},  // 67 G
    {{C, C, C, O}, {C, C, O, O}},  // 68 ^G
    {{C, C, C, O}, {O, O, O, O}},  // 69 A
    {{C, C, O, C}, {C, O, O, O}},  // 70 ^A
    {{C, C, O, O}, {O, O, O, O}},  // 71 B
    {{C, O, C, O}, {O, O, O, O}},  // 72 c
    {{O, C, C, O}, {O, O, O, O}},  // 73 ^c
    {{O, O, C, O}, {O, O, O, O}},  // 74 d
    {{O, O, C, C}, {C, C, C, O}},  // 75 ^d
    {{P, C, C, C}, {C, C, O, O}},  // 76 e
    {{P, C, C, C}, {C, O, C, O}},  // 77 f
    {{P, C, C, C}, {O, C, O, O}},  // 78 ^f
    {{P, C, C, C}, {O, O, O, O}},  // 79 g
    {{P, C, C, O}, {C, O, O, O}},  // 80 ^g
    {{P, C, C, O}, {O, O, O, O}},  // 81 a
    {{P, C, C, O}, {C, C, C, O}},  // 82 ^a
    {{P, C, C, O}, {C, C, O, O}},  // 83 b
    {{P, C, O, O}, {C, C, O, O}},  // 84 c'
    {{P, C, P, C}, {C, O, C, C}},  // 85 ^c'
    {{P, C, O, C}, {C, O, C, P}},  // 86 d'
};

// Dizi D fingerings: MIDI 57 (A3 / ABC 'A,') through MIDI 86 (D6 / ABC "d'").
constexpr int kDiziMinMidi = 57;
constexpr int kDiziMaxMidi = 86;
constexpr Compact3 kDiziD[kDiziMaxMidi - kDiziMinMidi + 1] = {
    {{C, C, C}, {C, C, C}},  // 57 A,
    {{C, C, C}, {C, C, P}},  // 58 ^A,
    {{C, C, C}, {C, C, O}},  // 59 B,
    {{C, C, C}, {C, P, O}},  // 60 C
    {{C, C, C}, {C, O, O}},  // 61 ^C
    {{C, C, C}, {O, O, O}},  // 62 D
    {{C, C, P}, {O, O, O}},  // 63 ^D
    {{C, C, O}, {O, O, O}},  // 64 E
    {{C, O, C}, {C, O, O}},  // 65 F
    {{C, O, O}, {O, O, O}},  // 66 ^F
    {{O, C, C}, {O, O, O}},  // 67 G
    {{O, O, O}, {O, O, O}},  // 68 ^G
    {{O, C, C}, {C, C, C}},  // 69 A
    {{C, C, C}, {C, C, P}},  // 70 ^A
    {{C, C, C}, {C, C, O}},  // 71 B
    {{C, C, C}, {C, P, O}},  // 72 c
    {{C, C, C}, {C, O, O}},  // 73 ^c
    {{C, C, C}, {O, O, O}},  // 74 d
    {{C, C, P}, {O, O, O}},  // 75 ^d
    {{C, C, O}, {O, O, O}},  // 76 e
    {{C, P, O}, {O, O, O}},  // 77 f
    {{C, O, O}, {O, O, O}},  // 78 ^f
    {{O, C, C}, {C, C, O}},  // 79 g
    {{O, O, O}, {C, P, O}},  // 80 ^g
    {{O, C, C}, {C, C, C}},  // 81 a
    {{C, C, P}, {C, C, P}},  // 82 ^a
    {{C, C, O}, {C, C, O}},  // 83 b
    {{C, P, O}, {C, P, O}},  // 84 c'
    {{C, O, C}, {C, O, C}},  // 85 ^c'
    {{C, O, C}, {O, O, O}},  // 86 d'
};

}  // namespace detail

// True for the 6 pitches whose German and Baroque fingerings differ.
inline bool differsBaroqueGerman(const int midiPitch) {
  return midiPitch == 65 || midiPitch == 66 || midiPitch == 73 || midiPitch == 77 || midiPitch == 78 || midiPitch == 80;
}

inline bool lookupFingering(const FingeringSystem sys, const int midiPitch, Fingering& out) {
  if (sys == FingeringSystem::DiziD) {
    if (midiPitch < detail::kDiziMinMidi || midiPitch > detail::kDiziMaxMidi) return false;
    const auto& d = detail::kDiziD[midiPitch - detail::kDiziMinMidi];
    out.holesPerHand = 3;
    out.hasThumb = false;
    for (int i = 0; i < 3; ++i) {
      out.left[i] = d.l[i];
      out.right[i] = d.r[i];
    }
    out.left[3] = HoleState::Open;
    out.right[3] = HoleState::Open;
    return true;
  }

  if (midiPitch < detail::kRecMinMidi || midiPitch > detail::kRecMaxMidi) return false;
  out.holesPerHand = 4;
  out.hasThumb = true;

  if (sys == FingeringSystem::German) {
    using detail::C;
    using detail::O;
    using detail::P;
    detail::Compact4 g{};
    bool matched = true;
    switch (midiPitch) {
      case 65:  // F
        g = {{C, C, C, C}, {C, O, O, O}};
        break;
      case 66:  // ^F
        g = {{C, C, C, C}, {O, C, C, C}};
        break;
      case 73:  // ^c
        g = {{C, O, O, O}, {O, O, O, O}};
        break;
      case 77:  // f
        g = {{P, C, C, C}, {C, O, O, O}};
        break;
      case 78:  // ^f
        g = {{P, C, C, C}, {O, C, O, C}};
        break;
      case 80:  // ^g
        g = {{P, C, C, C}, {O, C, C, C}};
        break;
      default:
        matched = false;
        break;
    }
    if (matched) {
      for (int i = 0; i < 4; ++i) {
        out.left[i] = g.l[i];
        out.right[i] = g.r[i];
      }
      return true;
    }
  }

  const auto& b = detail::kBaroque[midiPitch - detail::kRecMinMidi];
  for (int i = 0; i < 4; ++i) {
    out.left[i] = b.l[i];
    out.right[i] = b.r[i];
  }
  return true;
}

// Formats a MIDI pitch as compact scientific notation, e.g. "C4", "F#4", "D6".
inline void formatPitchName(const int midiPitch, char* buf, const int cap, const bool preferFlats = false) {
  static constexpr const char* kSharps[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  static constexpr const char* kFlats[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
  if (cap < 5) {
    if (cap > 0) buf[0] = '\0';
    return;
  }
  int pc = midiPitch % 12;
  if (pc < 0) pc += 12;
  const int oct = (midiPitch - pc) / 12 - 1;
  const char* name = preferFlats ? kFlats[pc] : kSharps[pc];
  int i = 0;
  while (name[i] != '\0' && i + 2 < cap) {
    buf[i] = name[i];
    ++i;
  }
  if (oct < 0 && i + 2 < cap) {
    buf[i++] = '-';
    buf[i++] = static_cast<char>('0' + (-oct % 10));
  } else if (i + 1 < cap) {
    buf[i++] = static_cast<char>('0' + (oct % 10));
  }
  buf[i] = '\0';
}

}  // namespace recorder
