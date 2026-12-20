#pragma once

// Freestanding 2048 rules, board state, deterministic RNG, undo history,
// and binary persistence. Zero Arduino or renderer dependencies so it
// compiles and tests directly on the host.

#include <cstdint>

namespace game2048 {

constexpr int kGridSize = 4;
constexpr int kCellCount = kGridSize * kGridSize;
constexpr uint8_t kWinExp = 11;  // 2^11 = 2048
constexpr uint8_t kMaxExp = 17;  // 2^17 = 131072
constexpr int kUndoDepth = 20;

enum class Dir : uint8_t {
  Left = 0,
  Right = 1,
  Up = 2,
  Down = 3,
};

inline uint32_t tileValue(const uint8_t exp) {
  if (exp == 0 || exp > kMaxExp) return 0u;
  return 1u << exp;
}

struct MoveOutcome {
  bool moved = false;
  uint32_t scoreGained = 0;
  int8_t spawnedIndex = -1;
  uint16_t mergedMask = 0;
  bool reachedWinNow = false;
  bool gameOverNow = false;
};

class Game {
 public:
  struct UndoEntry {
    uint8_t cells[kCellCount] = {};
    uint32_t score = 0;
    uint16_t moves = 0;
    uint8_t wonReached = 0;
    uint8_t pad = 0;
  };

  struct Save {
    uint8_t cells[kCellCount] = {};
    uint32_t score = 0;
    uint32_t bestScore = 0;
    uint32_t rng = 1;
    uint16_t moves = 0;
    uint8_t wonReached = 0;
    uint8_t endless = 0;
    int8_t spawnedIndex = -1;
    uint8_t undoCount = 0;
    uint8_t undoHead = 0;
    uint8_t pad = 0;
    uint16_t mergedMask = 0;
    uint32_t lastGain = 0;
    UndoEntry undoRing[kUndoDepth] = {};
  };

  void startNew(uint32_t seed, uint32_t keepBest = 0);

  // Slide and merge in `dir`. Returns MoveOutcome with moved=false if the
  // board cannot change in that direction (no tile spawned, undo untouched).
  MoveOutcome move(Dir dir);

  // Undoes the previous move. Returns false if no undo history remains.
  bool undo();

  // Dismisses the 2048 win modal and lets play continue endlessly.
  void continueEndless() { endless_ = true; }

  // Direct board setup for host unit tests.
  void loadGridForTest(const uint8_t grid[kCellCount], uint32_t seed = 1u, uint32_t score = 0,
                       uint32_t bestScore = 0);

  uint8_t cell(const int idx) const { return (idx >= 0 && idx < kCellCount) ? cells_[idx] : 0; }
  uint8_t cell(const int row, const int col) const { return cell(row * kGridSize + col); }
  uint32_t valueAt(const int idx) const { return tileValue(cell(idx)); }

  uint32_t score() const { return score_; }
  uint32_t bestScore() const { return bestScore_; }
  uint32_t lastGain() const { return lastGain_; }
  uint16_t moveCount() const { return moves_; }
  uint8_t maxExp() const;
  uint32_t maxTile() const { return tileValue(maxExp()); }

  bool wonReached() const { return wonReached_; }
  bool endless() const { return endless_; }
  bool canUndo() const { return undoCount_ > 0; }
  int undoAvailable() const { return undoCount_; }
  int8_t spawnedIndex() const { return spawnedIndex_; }
  uint16_t mergedMask() const { return mergedMask_; }
  bool wasMerged(const int idx) const { return idx >= 0 && idx < kCellCount && ((mergedMask_ >> idx) & 1u) != 0u; }

  bool hasAnyMove() const;
  bool over() const { return !hasAnyMove(); }
  bool hasActiveBoard() const;

  void save(Save& out) const;
  bool restore(const Save& in);

 private:
  uint32_t nextRand();
  int8_t spawnTile();
  void pushUndo();

  uint8_t cells_[kCellCount] = {};
  uint32_t score_ = 0;
  uint32_t bestScore_ = 0;
  uint32_t rng_ = 1u;
  uint16_t moves_ = 0;
  bool wonReached_ = false;
  bool endless_ = false;
  int8_t spawnedIndex_ = -1;
  uint16_t mergedMask_ = 0;
  uint32_t lastGain_ = 0;

  UndoEntry undoRing_[kUndoDepth] = {};
  uint8_t undoCount_ = 0;
  uint8_t undoHead_ = 0;
};

}  // namespace game2048
