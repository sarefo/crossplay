#include <cassert>
#include <cstdio>
#include <cstring>

#include "MahjongCore.h"

namespace {

using namespace mahjong;

void testLayoutsHaveExactCountsAndNoSameLayerOverlaps() {
  for (uint8_t l = 0; l < static_cast<uint8_t>(LayoutId::Count); ++l) {
    const LayoutId id = static_cast<LayoutId>(l);
    const LayoutInfo info = layoutInfo(id);
    Slot slots[kMaxTiles];
    const int n = fillLayoutSlots(id, slots, kMaxTiles);
    assert(n == info.tileCount);
    assert(n > 0 && (n % 2) == 0);

    for (int i = 0; i < n; ++i) {
      assert(slots[i].x + 2 <= info.spanX);
      assert(slots[i].y + 2 <= info.spanY);
      assert(slots[i].z < info.layers);
      for (int j = i + 1; j < n; ++j) {
        if (slots[i].z != slots[j].z) continue;
        const int dx = slots[i].x >= slots[j].x ? (slots[i].x - slots[j].x) : (slots[j].x - slots[i].x);
        const int dy = slots[i].y >= slots[j].y ? (slots[i].y - slots[j].y) : (slots[j].y - slots[i].y);
        assert(dx >= 2 || dy >= 2);
      }
    }
  }
}

void testMatchingRules() {
  // Standard tiles only match themselves.
  for (uint8_t a = 0; a < 34; ++a) {
    assert(tilesMatch(a, a));
    assert(!tilesMatch(a, static_cast<uint8_t>((a + 1) % 34)));
  }
  // Flowers 34..37 all match each other, never seasons.
  for (uint8_t a = 34; a < 38; ++a) {
    for (uint8_t b = 34; b < 38; ++b) assert(tilesMatch(a, b));
    for (uint8_t b = 38; b < 42; ++b) assert(!tilesMatch(a, b));
  }
  // Seasons 38..41 all match each other.
  for (uint8_t a = 38; a < 42; ++a) {
    for (uint8_t b = 38; b < 42; ++b) assert(tilesMatch(a, b));
  }
  assert(!tilesMatch(kNoTile, 0));
}

void testDealsHaveValidDeckAndOpenPairs() {
  for (uint8_t l = 0; l < static_cast<uint8_t>(LayoutId::Count); ++l) {
    const LayoutId id = static_cast<LayoutId>(l);
    for (uint32_t seed = 1; seed <= 25; ++seed) {
      Game g;
      g.deal(id, seed * 7919u);
      const LayoutInfo info = layoutInfo(id);
      assert(g.tileCount() == info.tileCount);
      assert(g.remaining() == info.tileCount);
      assert(!g.won());
      assert(g.openPairCount() > 0);
      assert(!g.stuck());

      // Every match group must appear an even number of times.
      int counts[36] = {};
      for (int i = 0; i < g.tileCount(); ++i) {
        assert(g.isPresent(i));
        assert(g.tile(i) < kTileKinds);
        counts[matchGroup(g.tile(i))]++;
      }
      for (int c = 0; c < 36; ++c) {
        assert((counts[c] % 2) == 0);
      }

      // No two matching tiles may overlap vertically, so a 2-tile vertical
      // deadlock is impossible on any fresh deal.
      for (int i = 0; i < g.tileCount(); ++i) {
        for (int j = i + 1; j < g.tileCount(); ++j) {
          if (!tilesMatch(g.tile(i), g.tile(j))) continue;
          const Slot& a = g.slot(i);
          const Slot& b = g.slot(j);
          const int dx = a.x >= b.x ? (a.x - b.x) : (b.x - a.x);
          const int dy = a.y >= b.y ? (a.y - b.y) : (b.y - a.y);
          assert(dx >= 2 || dy >= 2);
        }
      }
    }
  }
}

void testPlayUndoHintAndSaveRestore() {
  Game g;
  g.deal(LayoutId::Mini, 42u);
  const int initial = g.remaining();
  assert(initial == 64);

  const Pair hint = g.findHint(0);
  assert(hint.valid());
  assert(g.isFree(hint.a));
  assert(g.isFree(hint.b));
  assert(tilesMatch(g.tile(hint.a), g.tile(hint.b)));

  assert(g.removePair(hint.a, hint.b));
  assert(g.remaining() == initial - 2);
  assert(g.moveCount() == 1);
  assert(g.canUndo());

  // Save and restore mid-game.
  Game::Save saved;
  g.save(saved);
  Game restored;
  assert(restored.restore(saved));
  assert(restored.layout() == LayoutId::Mini);
  assert(restored.remaining() == initial - 2);
  assert(restored.moveCount() == 1);
  assert(!restored.isPresent(hint.a));
  assert(!restored.isPresent(hint.b));

  // Undo restores both tiles cleanly.
  assert(restored.undo());
  assert(restored.remaining() == initial);
  assert(restored.moveCount() == 0);
  assert(restored.isPresent(hint.a));
  assert(restored.isPresent(hint.b));

  // Corrupted save is rejected.
  saved.tiles[0] = kTileKinds;
  assert(!restored.restore(saved));
}

void testReshufflePreservesTilesAndOpensMoves() {
  Game g;
  g.deal(LayoutId::Turtle, 12345u);
  for (int step = 0; step < 10; ++step) {
    const Pair p = g.findHint(0);
    if (!p.valid()) break;
    assert(g.removePair(p.a, p.b));
  }
  const int remBefore = g.remaining();
  int groupsBefore[36] = {};
  for (int i = 0; i < g.tileCount(); ++i) {
    if (g.isPresent(i)) groupsBefore[matchGroup(g.tile(i))]++;
  }

  assert(g.reshuffle(999u));
  assert(g.remaining() == remBefore);
  assert(g.openPairCount() > 0);
  assert(g.shuffleCount() == 1);
  assert(!g.canUndo());

  int groupsAfter[36] = {};
  for (int i = 0; i < g.tileCount(); ++i) {
    if (g.isPresent(i)) groupsAfter[matchGroup(g.tile(i))]++;
  }
  assert(std::memcmp(groupsBefore, groupsAfter, sizeof(groupsBefore)) == 0);
}

void testReshuffleFlattensVerticalDeadlock() {
  Game base;
  base.deal(LayoutId::Mini, 101u);

  // Pick a z=1 tile and a z=0 tile directly underneath it.
  int top = -1;
  int bottom = -1;
  for (int i = 0; i < base.tileCount() && top < 0; ++i) {
    if (base.slot(i).z != 1) continue;
    const Slot& a = base.slot(i);
    for (int j = 0; j < base.tileCount(); ++j) {
      const Slot& b = base.slot(j);
      if (b.z != 0) continue;
      const int dx = a.x >= b.x ? (a.x - b.x) : (b.x - a.x);
      const int dy = a.y >= b.y ? (a.y - b.y) : (b.y - a.y);
      if (dx < 2 && dy < 2) {
        top = i;
        bottom = j;
        break;
      }
    }
  }
  assert(top >= 0 && bottom >= 0);

  Game::Save s{};
  base.save(s);
  std::memset(s.present, 0, sizeof(s.present));
  s.moveCount = 0;
  s.present[top] = 1;
  s.present[bottom] = 1;
  s.tiles[top] = 0;
  s.tiles[bottom] = 0;

  Game g;
  assert(g.restore(s));
  assert(g.remaining() == 2);
  assert(g.stuck());
  assert(g.openPairCount() == 0);

  assert(g.reshuffle(77u));
  assert(g.remaining() == 2);
  assert(!g.stuck());
  assert(g.openPairCount() == 1);

  // Save/restore must still succeed after flattening.
  Game::Save after{};
  g.save(after);
  Game restored;
  assert(restored.restore(after));
  const Pair p = restored.findHint(0);
  assert(p.valid());
  assert(restored.removePair(p.a, p.b));
  assert(restored.won());
}

void testDrawOrderIsMonotonic() {
  Game g;
  g.deal(LayoutId::Turtle, 7u);
  uint8_t order[kMaxTiles];
  const int n = g.drawOrder(order, kMaxTiles);
  assert(n == 144);
  for (int i = 1; i < n; ++i) {
    const Slot& prev = g.slot(order[i - 1]);
    const Slot& cur = g.slot(order[i]);
    assert(prev.z < cur.z || (prev.z == cur.z && prev.y < cur.y) ||
           (prev.z == cur.z && prev.y == cur.y && prev.x <= cur.x));
  }
}

}  // namespace

int main() {
  testLayoutsHaveExactCountsAndNoSameLayerOverlaps();
  testMatchingRules();
  testDealsHaveValidDeckAndOpenPairs();
  testPlayUndoHintAndSaveRestore();
  testReshufflePreservesTilesAndOpensMoves();
  testReshuffleFlattensVerticalDeadlock();
  testDrawOrderIsMonotonic();
  std::puts("mahjong tests passed");
  return 0;
}
