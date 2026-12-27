#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace recorder {

// Ticks per whole note: divisible by 2, 3, 4, 5, 6, 8, 12, 16, 32.
// Whole=960, Half=480, Quarter=240, Eighth=120, 16th=60, 32nd=30.
// Triplet eighth=80, quintuplet 16th=48.
constexpr int kWholeTicks = 960;

enum class BarKind : uint8_t {
  Single = 0,       // |
  Double,           // ||
  End,              // |]
  Start,            // [|
  RepeatStart,      // |:
  RepeatEnd,        // :|
  RepeatBoth,       // :: or :|:
};

enum class Accidental : int8_t {
  DoubleFlat = -2,
  Flat = -1,
  None = 0,
  Sharp = 1,
  DoubleSharp = 2,
  Natural = 3,
};

// Notehead / rhythm duration class (before dots or tuplet scaling).
enum class NoteType : uint8_t {
  Whole = 0,
  Half = 1,
  Quarter = 2,
  Eighth = 3,
  Sixteenth = 4,
  ThirtySecond = 5,
};

struct KeySig {
  // Standard fifths (-7..+7) for clef key signature display.
  int8_t fifths = 0;
  // Per-letter accidental (0=C, 1=D, 2=E, 3=F, 4=G, 5=A, 6=B): -2..+2.
  // Supports modal keys with explicit accidentals (e.g. Dphr ^f, Aphr ^c).
  int8_t letterAcc[7] = {0, 0, 0, 0, 0, 0, 0};
  // True if explicit non-standard accidentals are present beyond `fifths`.
  bool hasExplicitExtras = false;
  char label[20] = "C";
};

struct Meter {
  uint8_t num = 4;
  uint8_t den = 4;
  bool commonTime = false;
  bool cutTime = false;
  bool freeMeter = false;
};

enum class ItemKind : uint8_t {
  Note = 0,
  Rest,
  Bar,
  KeyChange,
  MeterChange,
};

struct Item {
  ItemKind kind = ItemKind::Note;

  // Pitch / vertical staff position (treble clef: E4 = 0 bottom line, F4 = 1, ..., F5 = 8 top line).
  int8_t diatonicStep = 0;
  int8_t midiPitch = 60;
  Accidental displayedAcc = Accidental::None;

  // Rhythm.
  uint16_t durTicks = 120;
  NoteType noteType = NoteType::Eighth;
  uint8_t dots = 0;

  // Note extras (stacked chords like [Acf], where primary is melody/top note).
  int8_t chordExtraSteps[3] = {0, 0, 0};
  uint8_t chordExtraCount = 0;

  // Articulations & phrasing.
  bool tiedFromPrev = false;
  bool tiedToNext = false;
  bool slurStart = false;
  bool slurEnd = false;
  bool staccato = false;
  bool fermata = false;
  bool beamBreakAfter = false;
  bool lineBreakAfter = false;  // Explicit ABC line end hint (soft)

  // Tuplet annotation (tupletNum > 0 on first note of a tuplet group).
  uint8_t tupletNum = 0;
  uint8_t tupletGroupLen = 0;

  // Rest specifics.
  bool invisibleRest = false;
  uint8_t multiBarRest = 0;

  // Bar specifics.
  BarKind barKind = BarKind::Single;
  uint8_t volta = 0;  // 0 = none, 1 = [1, 2 = [2

  // Inline key/meter change payload.
  KeySig keyChange{};
  Meter meterChange{};

  // Playable note ordinal (0..N-1) matching Recorder's data-note-index for marks.
  int16_t noteIndex = -1;

  // Attached chord symbol ("Am", "E7") and optional short annotation.
  char chord[16] = {};
};

struct Tune {
  std::string title;
  std::string composer;
  std::string origin;
  std::string rhythm;
  std::string tempoText;
  KeySig key{};
  Meter meter{};
  int transposeSemitones = 0;
  int playableNoteCount = 0;
  std::vector<Item> items;
};

struct TuneHeaderEntry {
  int tuneIndex = 0;
  std::string xNumber;
  std::string title;
};

// Parses a key string like "C", "Am", "Bb", "Ddor", "Aphr ^c", "Dphr^F", "Gphr =b".
KeySig parseKeySpec(const std::string& raw);

// Parses a meter string like "4/4", "6/8", "C", "C|", "none".
Meter parseMeterSpec(const std::string& raw);

// Lists tune headers in a (possibly multi-tune) ABC file.
std::vector<TuneHeaderEntry> listTunesInAbc(const std::string& abcText, int maxTunes = 128);

// Parses tune `tuneIndex` (0-based) from ABC text into a structured Tune.
bool parseAbc(const std::string& abcText, Tune& out, int tuneIndex = 0);

// Transposes an already-parsed Tune in-place by `semitones` (-12..+12),
// choosing clean circle-of-fifths key spelling and transposing chord symbols.
void transposeTune(Tune& tune, int semitones);

// Collects distinct MIDI pitches in `tune` sorted low-to-high (for Reference Row).
std::vector<int> uniquePitchesSorted(const Tune& tune);

}  // namespace recorder
