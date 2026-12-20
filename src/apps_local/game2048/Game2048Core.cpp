#include "Game2048Core.h"

#include <cstring>

namespace game2048 {

namespace {

// Maps a 4-cell line index `i` (0..3) and line position `j` (0..3, from target
// edge outward) to a flat board cell index (0..15) for each swipe direction.
int lineCell(const Dir dir, const int line, const int pos) {
  switch (dir) {
    case Dir::Left:
      return line * kGridSize + pos;
    case Dir::Right:
      return line * kGridSize + (kGridSize - 1 - pos);
    case Dir::Up:
      return pos * kGridSize + line;
    case Dir::Down:
      return (kGridSize - 1 - pos) * kGridSize + line;
  }
  return 0;
}

}  // namespace

uint32_t Game::nextRand() {
  uint32_t x = rng_;
  if (x == 0u) x = 0x6D2B79F5u;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  rng_ = x;
  return x;
}

int8_t Game::spawnTile() {
  int empty[kCellCount];
  int count = 0;
  for (int i = 0; i < kCellCount; ++i) {
    if (cells_[i] == 0) empty[count++] = i;
  }
  if (count == 0) return -1;

  const uint32_t r1 = nextRand();
  const int chosen = empty[static_cast<int>(r1 % static_cast<uint32_t>(count))];
  // Classic 2048 odds: 90% 2 (exp 1), 10% 4 (exp 2).
  const uint32_t r2 = nextRand();
  cells_[chosen] = ((r2 % 10u) == 0u) ? 2 : 1;
  return static_cast<int8_t>(chosen);
}

void Game::pushUndo() {
  UndoEntry& slot = undoRing_[undoHead_];
  std::memcpy(slot.cells, cells_, sizeof(cells_));
  slot.score = score_;
  slot.moves = moves_;
  slot.wonReached = wonReached_ ? 1 : 0;
  slot.pad = 0;

  undoHead_ = static_cast<uint8_t>((undoHead_ + 1) % kUndoDepth);
  if (undoCount_ < kUndoDepth) undoCount_++;
}

void Game::startNew(const uint32_t seed, const uint32_t keepBest) {
  std::memset(cells_, 0, sizeof(cells_));
  score_ = 0;
  bestScore_ = keepBest > bestScore_ ? keepBest : bestScore_;
  rng_ = seed != 0u ? seed : 0xA5A51234u;
  moves_ = 0;
  wonReached_ = false;
  endless_ = false;
  spawnedIndex_ = -1;
  mergedMask_ = 0;
  lastGain_ = 0;
  undoCount_ = 0;
  undoHead_ = 0;

  spawnTile();
  spawnTile();
}

void Game::loadGridForTest(const uint8_t grid[kCellCount], const uint32_t seed, const uint32_t score,
                           const uint32_t bestScore) {
  std::memcpy(cells_, grid, sizeof(cells_));
  rng_ = seed != 0u ? seed : 1u;
  score_ = score;
  bestScore_ = bestScore > score ? bestScore : score;
  moves_ = 0;
  wonReached_ = maxExp() >= kWinExp;
  endless_ = false;
  spawnedIndex_ = -1;
  mergedMask_ = 0;
  lastGain_ = 0;
  undoCount_ = 0;
  undoHead_ = 0;
}

MoveOutcome Game::move(const Dir dir) {
  MoveOutcome out;

  uint8_t next[kCellCount];
  std::memcpy(next, cells_, sizeof(cells_));

  bool moved = false;
  uint32_t gained = 0;
  uint16_t mergedMask = 0;

  for (int line = 0; line < kGridSize; ++line) {
    uint8_t compact[kGridSize] = {};
    int compactLen = 0;
    for (int pos = 0; pos < kGridSize; ++pos) {
      const uint8_t v = cells_[lineCell(dir, line, pos)];
      if (v != 0) compact[compactLen++] = v;
    }

    uint8_t result[kGridSize] = {};
    bool mergedSlot[kGridSize] = {};
    int write = 0;
    for (int read = 0; read < compactLen; ++read) {
      if (read + 1 < compactLen && compact[read] == compact[read + 1] && compact[read] < kMaxExp) {
        const uint8_t combined = static_cast<uint8_t>(compact[read] + 1);
        result[write] = combined;
        mergedSlot[write] = true;
        gained += tileValue(combined);
        read++;  // Skip the consumed partner so each tile merges at most once per move.
        write++;
      } else {
        result[write++] = compact[read];
      }
    }

    for (int pos = 0; pos < kGridSize; ++pos) {
      const int idx = lineCell(dir, line, pos);
      if (next[idx] != result[pos]) moved = true;
      next[idx] = result[pos];
      if (mergedSlot[pos]) mergedMask |= static_cast<uint16_t>(1u << idx);
    }
  }

  if (!moved) return out;

  pushUndo();
  std::memcpy(cells_, next, sizeof(cells_));
  score_ += gained;
  if (score_ > bestScore_) bestScore_ = score_;
  if (moves_ < 65535u) moves_++;
  mergedMask_ = mergedMask;
  lastGain_ = gained;
  spawnedIndex_ = spawnTile();

  out.moved = true;
  out.scoreGained = gained;
  out.spawnedIndex = spawnedIndex_;
  out.mergedMask = mergedMask_;

  if (!wonReached_ && maxExp() >= kWinExp) {
    wonReached_ = true;
    out.reachedWinNow = true;
  }
  out.gameOverNow = !hasAnyMove();
  return out;
}

bool Game::undo() {
  if (undoCount_ == 0) return false;
  undoHead_ = static_cast<uint8_t>((undoHead_ + kUndoDepth - 1) % kUndoDepth);
  undoCount_--;

  const UndoEntry& slot = undoRing_[undoHead_];
  std::memcpy(cells_, slot.cells, sizeof(cells_));
  score_ = slot.score;
  moves_ = slot.moves;
  wonReached_ = (slot.wonReached != 0);
  if (!wonReached_) endless_ = false;
  spawnedIndex_ = -1;
  mergedMask_ = 0;
  lastGain_ = 0;
  return true;
}

uint8_t Game::maxExp() const {
  uint8_t hi = 0;
  for (int i = 0; i < kCellCount; ++i) {
    if (cells_[i] > hi) hi = cells_[i];
  }
  return hi;
}

bool Game::hasAnyMove() const {
  for (int r = 0; r < kGridSize; ++r) {
    for (int c = 0; c < kGridSize; ++c) {
      const uint8_t v = cells_[r * kGridSize + c];
      if (v == 0) return true;
      if (c + 1 < kGridSize && cells_[r * kGridSize + (c + 1)] == v) return true;
      if (r + 1 < kGridSize && cells_[(r + 1) * kGridSize + c] == v) return true;
    }
  }
  return false;
}

bool Game::hasActiveBoard() const {
  for (int i = 0; i < kCellCount; ++i) {
    if (cells_[i] != 0) return true;
  }
  return false;
}

void Game::save(Save& out) const {
  out = Save{};
  std::memcpy(out.cells, cells_, sizeof(cells_));
  out.score = score_;
  out.bestScore = bestScore_;
  out.rng = rng_;
  out.moves = moves_;
  out.wonReached = wonReached_ ? 1 : 0;
  out.endless = endless_ ? 1 : 0;
  out.spawnedIndex = spawnedIndex_;
  out.undoCount = undoCount_;
  out.undoHead = undoHead_;
  out.mergedMask = mergedMask_;
  out.lastGain = lastGain_;
  for (int i = 0; i < kUndoDepth; ++i) out.undoRing[i] = undoRing_[i];
}

bool Game::restore(const Save& in) {
  if (in.undoCount > kUndoDepth || in.undoHead >= kUndoDepth) return false;
  bool anyTile = false;
  for (int i = 0; i < kCellCount; ++i) {
    if (in.cells[i] > kMaxExp) return false;
    if (in.cells[i] != 0) anyTile = true;
  }
  if (!anyTile) return false;
  if (in.spawnedIndex < -1 || in.spawnedIndex >= kCellCount) return false;
  for (int u = 0; u < kUndoDepth; ++u) {
    for (int i = 0; i < kCellCount; ++i) {
      if (in.undoRing[u].cells[i] > kMaxExp) return false;
    }
  }

  std::memcpy(cells_, in.cells, sizeof(cells_));
  score_ = in.score;
  bestScore_ = in.bestScore > score_ ? in.bestScore : score_;
  rng_ = in.rng != 0u ? in.rng : 1u;
  moves_ = in.moves;
  wonReached_ = (in.wonReached != 0);
  endless_ = (in.endless != 0);
  spawnedIndex_ = in.spawnedIndex;
  undoCount_ = in.undoCount;
  undoHead_ = in.undoHead;
  mergedMask_ = in.mergedMask;
  lastGain_ = in.lastGain;
  for (int i = 0; i < kUndoDepth; ++i) undoRing_[i] = in.undoRing[i];
  return true;
}

}  // namespace game2048
