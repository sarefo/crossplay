#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "RecorderAbc.h"
#include "RecorderFingering.h"
#include "RecorderLayout.h"

using namespace recorder;

static void testFingeringTables() {
  Fingering g{}, b{}, d{};

  // C4 (MIDI 60): all closed in both Baroque and German.
  assert(lookupFingering(FingeringSystem::Baroque, 60, b));
  assert(lookupFingering(FingeringSystem::German, 60, g));
  assert(b.holesPerHand == 4 && b.hasThumb);
  for (int i = 0; i < 4; ++i) {
    assert(b.left[i] == HoleState::Closed && b.right[i] == HoleState::Closed);
    assert(g.left[i] == HoleState::Closed && g.right[i] == HoleState::Closed);
  }
  assert(!differsBaroqueGerman(60));

  // F4 (MIDI 65): differs between Baroque (C O C C) and German (C O O O).
  assert(differsBaroqueGerman(65));
  assert(lookupFingering(FingeringSystem::Baroque, 65, b));
  assert(lookupFingering(FingeringSystem::German, 65, g));
  assert(b.right[0] == HoleState::Closed && b.right[1] == HoleState::Open && b.right[2] == HoleState::Closed &&
         b.right[3] == HoleState::Closed);
  assert(g.right[0] == HoleState::Closed && g.right[1] == HoleState::Open && g.right[2] == HoleState::Open &&
         g.right[3] == HoleState::Open);

  // Verify all 6 differing pitches.
  const int diffs[6] = {65, 66, 73, 77, 78, 80};
  for (int p : diffs) {
    assert(differsBaroqueGerman(p));
    assert(lookupFingering(FingeringSystem::Baroque, p, b));
    assert(lookupFingering(FingeringSystem::German, p, g));
    bool same = true;
    for (int i = 0; i < 4; ++i) {
      if (b.left[i] != g.left[i] || b.right[i] != g.right[i]) same = false;
    }
    assert(!same);
  }

  // Dizi D extends down to A3 (MIDI 57) with 3 holes per hand and no thumb hole.
  assert(!lookupFingering(FingeringSystem::German, 57, g));
  assert(lookupFingering(FingeringSystem::DiziD, 57, d));
  assert(d.holesPerHand == 3 && !d.hasThumb);
  assert(!lookupFingering(FingeringSystem::DiziD, 87, d));

  char buf[8];
  formatPitchName(66, buf, sizeof(buf), false);
  assert(std::strcmp(buf, "F#4") == 0);
  formatPitchName(70, buf, sizeof(buf), true);
  assert(std::strcmp(buf, "Bb4") == 0);
}

static void testKeyAndMeterParsing() {
  const KeySig dm = parseKeySpec("Dm");
  assert(dm.fifths == -1);
  assert(dm.letterAcc[6] == -1);  // Bb

  const KeySig ddor = parseKeySpec("Ddor");
  assert(ddor.fifths == 0);

  const KeySig aphr = parseKeySpec("Aphr ^c");
  assert(aphr.fifths == -1);      // Bb from A Phrygian
  assert(aphr.letterAcc[6] == -1);
  assert(aphr.letterAcc[0] == 1);  // Explicit ^C
  assert(aphr.hasExplicitExtras);

  const KeySig dphr = parseKeySpec("Dphr^F");
  assert(dphr.fifths == -2);       // Bb, Eb
  assert(dphr.letterAcc[3] == 1);  // Explicit ^F

  const Meter m68 = parseMeterSpec("6/8");
  assert(m68.num == 6 && m68.den == 8 && !m68.freeMeter);

  const Meter mc = parseMeterSpec("C|");
  assert(mc.cutTime && mc.num == 2 && mc.den == 2);
}

static void testAbcParserAndTransposition() {
  const std::string jarnana =
      "X:1\n"
      "T:Jarnana\n"
      "O:Albania\n"
      "M:4/4\n"
      "L:1/8\n"
      "K:Dm\n"
      "|:\"Dm\"F2 A2 A2 A2 |\"Gm\"G2 D2 D2 F2 |\"Gm\"G4 GAGF |\"Dm\"D8 :|\n";

  Tune tune{};
  assert(parseAbc(jarnana, tune));
  assert(tune.title == "Jarnana");
  assert(tune.key.fifths == -1);
  assert(tune.playableNoteCount == 14);

  // Verify chord symbol attached to first note F4 (MIDI 65).
  int firstNoteIdx = -1;
  for (int i = 0; i < static_cast<int>(tune.items.size()); ++i) {
    if (tune.items[i].kind == ItemKind::Note) {
      firstNoteIdx = i;
      break;
    }
  }
  assert(firstNoteIdx >= 0);
  assert(tune.items[firstNoteIdx].midiPitch == 65);
  assert(std::strcmp(tune.items[firstNoteIdx].chord, "Dm") == 0);

  // Transpose up +2 semitones: Dm -> Em, F4 (65) -> G4 (67).
  transposeTune(tune, 2);
  assert(tune.key.fifths == 1);
  assert(tune.items[firstNoteIdx].midiPitch == 67);
  assert(std::strcmp(tune.items[firstNoteIdx].chord, "Em") == 0);

  // Test tuplets, broken rhythm, ties, and chords.
  const std::string tricky =
      "X:1\nT:Tricky\nM:4/4\nL:1/8\nK:C\n"
      "(3cde ^f2- | f2 B>c [Acf]2 z2 |]\n";
  Tune t2{};
  assert(parseAbc(tricky, t2));
  assert(t2.playableNoteCount == 8);
  // Check tied F# across barline keeps MIDI 78 and tiedFromPrev=true.
  int tiedCount = 0;
  for (const Item& it : t2.items) {
    if (it.kind == ItemKind::Note && it.tiedFromPrev) {
      assert(it.midiPitch == 78);
      ++tiedCount;
    }
  }
  assert(tiedCount == 1);
}

static void testScoreLayoutAndHitTest() {
  const std::string abc =
      "X:1\nT:March\nM:6/8\nL:1/8\nK:Am\n"
      "E | \"Am\"EAA A2 B | \"Am\"c2 B c2 A | \"C\"G4- GE | \"C\"G4- GA |\n"
      "\"Am\"EAA A2 B | \"Am\"c2 B c2 d | \"C\"e4- ec | \"E7\"e4- ec |\n";

  Tune tune{};
  assert(parseAbc(abc, tune));

  RenderOptions opts{};
  opts.system = FingeringSystem::German;
  opts.fingeringMode = FingeringMode::Marked;
  opts.diffHints = true;
  opts.showChords = true;
  opts.showRefRow = true;

  std::vector<int16_t> marks = {0, 4};
  ScoreLayout lay = computeScoreLayout(tune, 0, 38, 800, 442, opts, marks);
  assert(lay.pageCount >= 1);
  assert(!lay.staves.empty());
  assert(static_cast<int>(lay.hits.size()) == tune.playableNoteCount);

  // Hit-testing center of every note on page 0 must return that note.
  for (int i = 0; i < static_cast<int>(lay.hits.size()); ++i) {
    const NoteHit& h = lay.hits[i];
    if (h.pageIndex != 0) continue;
    const int got = hitTestNote(lay, 0, h.cx, h.cy);
    assert(got == i);
  }
}

int main() {
  testFingeringTables();
  testKeyAndMeterParsing();
  testAbcParserAndTransposition();
  testScoreLayoutAndHitTest();
  std::printf("All Recorder host tests passed!\n");
  return 0;
}
