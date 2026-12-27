#include <cassert>
#include <cstdio>
#include <cstring>

#include "Game2048Core.h"

namespace {

using namespace game2048;

int countNonZero(const Game& g) {
  int n = 0;
  for (int i = 0; i < kCellCount; ++i) {
    if (g.cell(i) != 0) n++;
  }
  return n;
}

void testStartNew() {
  Game g;
  g.startNew(42u, 1000u);
  assert(countNonZero(g) == 2);
  assert(g.score() == 0u);
  assert(g.bestScore() == 1000u);
  assert(g.moveCount() == 0u);
  assert(!g.canUndo());
  assert(!g.over());
  for (int i = 0; i < kCellCount; ++i) {
    assert(g.cell(i) == 0 || g.cell(i) == 1 || g.cell(i) == 2);
  }
}

void testSingleMergePerTile() {
  // Row 0: [2, 2, 2, 2] -> slide Left -> [4, 4, 0, 0] (+8 points), NOT [8, 0, 0, 0].
  uint8_t grid[kCellCount] = {
      1, 1, 1, 1,
      0, 0, 0, 0,
      0, 0, 0, 0,
      0, 0, 0, 0,
  };
  Game g;
  g.loadGridForTest(grid, 7u);
  const MoveOutcome out = g.move(Dir::Left);
  assert(out.moved);
  assert(out.scoreGained == 8u);
  assert(g.score() == 8u);
  assert(g.bestScore() == 8u);
  assert(g.cell(0, 0) == 2);
  assert(g.cell(0, 1) == 2);
  assert(g.wasMerged(0));
  assert(g.wasMerged(1));
  assert(!g.wasMerged(2));
  assert(out.spawnedIndex >= 2);
  assert(countNonZero(g) == 3);
}

void testNoChainMerge() {
  // Row 0: [2, 2, 4, 0] -> slide Left -> [4, 4, 0, 0] (+4 points).
  uint8_t grid[kCellCount] = {
      1, 1, 2, 0,
      0, 0, 0, 0,
      0, 0, 0, 0,
      0, 0, 0, 0,
  };
  Game g;
  g.loadGridForTest(grid, 11u);
  const MoveOutcome out = g.move(Dir::Left);
  assert(out.moved);
  assert(out.scoreGained == 4u);
  assert(g.cell(0, 0) == 2);
  assert(g.cell(0, 1) == 2);
  assert(g.wasMerged(0));
  assert(!g.wasMerged(1));
}

void testRightAndDownDirections() {
  // Slide Right on [2, 0, 2, 4] -> [0, 0, 4, 4] (+4).
  uint8_t grid[kCellCount] = {
      1, 0, 1, 2,
      3, 0, 0, 0,
      3, 0, 0, 0,
      0, 0, 0, 0,
  };
  Game g;
  g.loadGridForTest(grid, 19u);
  const MoveOutcome r = g.move(Dir::Right);
  assert(r.moved);
  assert(r.scoreGained == 4u);
  assert(g.cell(0, 2) == 2);
  assert(g.cell(0, 3) == 2);

  // Now slide Down: the two 8s in col 3 (rows 1 and 2) merge to 16 at (3, 3).
  uint8_t grid2[kCellCount] = {
      0, 0, 0, 0,
      0, 0, 0, 3,
      0, 0, 0, 3,
      0, 0, 0, 0,
  };
  g.loadGridForTest(grid2, 23u);
  const MoveOutcome d = g.move(Dir::Down);
  assert(d.moved);
  assert(d.scoreGained == 16u);
  assert(g.cell(3, 3) == 4);
  assert(g.wasMerged(15));
}

void testNoOpMoveDoesNotSpawnOrPushUndo() {
  uint8_t grid[kCellCount] = {
      1, 2, 0, 0,
      0, 0, 0, 0,
      0, 0, 0, 0,
      0, 0, 0, 0,
  };
  Game g;
  g.loadGridForTest(grid, 5u);
  const MoveOutcome up = g.move(Dir::Up);
  assert(!up.moved);
  assert(g.moveCount() == 0u);
  assert(!g.canUndo());
  assert(countNonZero(g) == 2);

  const MoveOutcome left = g.move(Dir::Left);
  assert(!left.moved);
  assert(!g.canUndo());
}

void testWinMilestoneAndEndless() {
  uint8_t grid[kCellCount] = {
      10, 10, 0, 0,  // 1024 + 1024 -> 2048
      0,  0,  0, 0,
      0,  0,  0, 0,
      0,  0,  0, 0,
  };
  Game g;
  g.loadGridForTest(grid, 99u);
  assert(!g.wonReached());
  const MoveOutcome out = g.move(Dir::Left);
  assert(out.moved);
  assert(out.reachedWinNow);
  assert(g.wonReached());
  assert(g.maxTile() == 2048u);
  assert(g.score() == 2048u);

  g.continueEndless();
  assert(g.endless());

  // Undo across win resets wonReached and endless, but keeps bestScore.
  assert(g.undo());
  assert(!g.wonReached());
  assert(!g.endless());
  assert(g.score() == 0u);
  assert(g.bestScore() == 2048u);
}

void testGameOverDetection() {
  // Full checkerboard of distinct neighbors -> no legal moves.
  uint8_t grid[kCellCount] = {
      1, 2, 3, 4,
      2, 3, 4, 5,
      3, 4, 5, 6,
      4, 5, 6, 7,
  };
  Game g;
  g.loadGridForTest(grid, 3u);
  assert(!g.hasAnyMove());
  assert(g.over());

  // Flip one adjacent pair to equal -> move becomes available.
  grid[15] = 6;
  g.loadGridForTest(grid, 3u);
  assert(g.hasAnyMove());
  assert(!g.over());
}

void testUndoRingAndSaveRoundTrip() {
  Game g;
  g.startNew(12345u, 500u);
  // Make more than kUndoDepth moves to verify circular wrap.
  int made = 0;
  for (int step = 0; step < 30 && !g.over(); ++step) {
    const Dir order[4] = {Dir::Left, Dir::Down, Dir::Right, Dir::Up};
    for (int d = 0; d < 4; ++d) {
      if (g.move(order[(step + d) % 4]).moved) {
        made++;
        break;
      }
    }
  }
  assert(made > 0);
  assert(g.undoAvailable() <= kUndoDepth);

  Game::Save saved;
  g.save(saved);

  Game restored;
  assert(restored.restore(saved));
  assert(restored.score() == g.score());
  assert(restored.bestScore() == g.bestScore());
  assert(restored.moveCount() == g.moveCount());
  assert(restored.undoAvailable() == g.undoAvailable());
  for (int i = 0; i < kCellCount; ++i) {
    assert(restored.cell(i) == g.cell(i));
  }

  // Corrupt save rejected.
  saved.cells[0] = kMaxExp + 1;
  assert(!restored.restore(saved));
}

}  // namespace

int main() {
  testStartNew();
  testSingleMergePerTile();
  testNoChainMerge();
  testRightAndDownDirections();
  testNoOpMoveDoesNotSpawnOrPushUndo();
  testWinMilestoneAndEndless();
  testGameOverDetection();
  testUndoRingAndSaveRoundTrip();
  std::printf("2048 core tests passed.\n");
  return 0;
}
