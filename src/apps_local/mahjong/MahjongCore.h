#pragma once

// Freestanding Mahjong Solitaire engine.
//
// Authentic 144-tile set (Dots 1-9, Bamboo 1-9, Characters 1-9, Winds E/S/W/N,
// Dragons Red/Green/White, Flowers 1-4 any-match, Seasons 1-4 any-match), four
// curated layouts (Turtle, Fortress, Bridge, Mini), guaranteed-solvable reverse
// peeling deals, full undo history, cycling hints, and dead-end reshuffle.
//
// No renderer, no Arduino, no storage -- runs identically in host-tests/mahjong
// and on every CrossPlay target.

#include <cstdint>

namespace mahjong {

constexpr int kMaxTiles = 144;
constexpr int kMaxMoves = kMaxTiles / 2;  // 72 pairs max
constexpr int kTileKinds = 42;            // 34 standard + 4 flowers + 4 seasons
constexpr uint8_t kNoTile = 0xFF;

enum class Suit : uint8_t {
  Dots = 0,        // 0..8   (ranks 1..9)
  Bamboo = 1,      // 9..17  (ranks 1..9)
  Characters = 2,  // 18..26 (ranks 1..9)
  Wind = 3,        // 27..30 (East, South, West, North)
  Dragon = 4,      // 31..33 (Red, Green, White)
  Flower = 5,      // 34..37 (Plum, Orchid, Chrysanthemum, Bamboo -- all match)
  Season = 6,      // 38..41 (Spring, Summer, Autumn, Winter -- all match)
};

enum class LayoutId : uint8_t {
  Mini = 0,      // 64-tile compact turtle (9x6, 4 layers, extra-large tiles)
  Turtle = 1,    // Classic 144-tile Shanghai layout (15x8, 5 layers)
  Fortress = 2,  // 144-tile four-tower castle (12x8, 4 layers)
  Bridge = 3,    // 144-tile twin-arch bridge (12x8, 4 layers)
  Count = 4,
};

// Half-tile grid coordinate: each tile occupies [x, x+2) x [y, y+2) at layer z.
struct Slot {
  uint8_t x = 0;
  uint8_t y = 0;
  uint8_t z = 0;
};

struct LayoutInfo {
  LayoutId id = LayoutId::Turtle;
  const char* name = "";
  const char* subtitle = "";
  int tileCount = 0;
  int spanX = 0;   // width in half-tiles (e.g. 30 for 15 tiles)
  int spanY = 0;   // height in half-tiles (e.g. 16 for 8 tiles)
  int layers = 0;  // number of z layers
};

struct Move {
  uint8_t a = 0;
  uint8_t b = 0;
  uint8_t tileA = kNoTile;
  uint8_t tileB = kNoTile;
};

struct Pair {
  int a = -1;
  int b = -1;
  bool valid() const { return a >= 0 && b >= 0; }
};

// Tile helpers.
Suit suitOf(uint8_t tile);
// 1..9 for Dots/Bamboo/Characters; 0..3 for Wind/Flower/Season; 0..2 for Dragon.
int rankOf(uint8_t tile);
// Matching equivalence class (0..35). Two tiles match iff matchGroup(a) == matchGroup(b).
uint8_t matchGroup(uint8_t tile);
bool tilesMatch(uint8_t a, uint8_t b);

// Layout metadata and slot generation.
LayoutInfo layoutInfo(LayoutId id);
int fillLayoutSlots(LayoutId id, Slot* out, int maxOut);

class Game {
 public:
  // Binary save layout stored directly to /.crosspoint/mahjong.sav.
  struct Save {
    uint8_t layout = 0;
    uint8_t tileCount = 0;
    uint8_t moveCount = 0;
    uint8_t shuffleCount = 0;
    uint32_t seed = 0;
    uint8_t tiles[kMaxTiles] = {};
    uint8_t present[kMaxTiles] = {};
    Move history[kMaxMoves] = {};
  };

  Game();

  // Deals a guaranteed-solvable board for `layout` using `seed`.
  void deal(LayoutId layout, uint32_t seed);

  LayoutId layout() const { return layout_; }
  int tileCount() const { return tileCount_; }
  int remaining() const { return remaining_; }
  int moveCount() const { return moveCount_; }
  int shuffleCount() const { return shuffleCount_; }
  uint32_t seed() const { return seed_; }

  const Slot& slot(int idx) const { return slots_[idx]; }
  uint8_t tile(int idx) const { return tiles_[idx]; }
  bool isPresent(int idx) const { return idx >= 0 && idx < tileCount_ && present_[idx] != 0; }

  // Standard Mahjong Solitaire free rule: no tile strictly above overlapping
  // its 2x2 half-tile footprint, and either left or right side at the same z
  // is unobstructed.
  bool isFree(int idx) const;

  // Attempts to remove a matching pair of free tiles. Returns true if removed.
  bool removePair(int idxA, int idxB);

  bool canUndo() const { return moveCount_ > 0; }
  bool undo();

  // Counts currently playable matching pairs (unordered pairs of free tiles).
  int openPairCount() const;
  // Returns the `index`-th open matching pair (wraps modulo openPairCount()).
  Pair findHint(int index = 0) const;

  bool won() const { return tileCount_ > 0 && remaining_ == 0; }
  bool stuck() const { return remaining_ > 0 && openPairCount() == 0; }

  // Re-arranges remaining tiles into a guaranteed-solvable arrangement.
  // Keeps current positions when peelable; flattens onto open lower-layer
  // slots if the remaining stack geometry itself is deadlocked. Clears undo
  // history (cannot undo across a shuffle).
  bool reshuffle(uint32_t seed);

  // Back-to-front draw order indices (z ascending, y ascending, x ascending).
  // Reversing this order gives front-to-back hit-testing order.
  int drawOrder(uint8_t* out, int maxOut) const;

  void save(Save& out) const;
  bool restore(const Save& in);

 private:
  void loadLayout(LayoutId layout);
  bool peelAssign(const uint8_t* activeIdx, int activeCount, const uint8_t* pairTiles, uint32_t& rng,
                  bool avoidVerticalMatch);

  LayoutId layout_ = LayoutId::Mini;
  int tileCount_ = 0;
  int remaining_ = 0;
  int moveCount_ = 0;
  int shuffleCount_ = 0;
  uint32_t seed_ = 1;

  Slot slots_[kMaxTiles] = {};
  uint8_t tiles_[kMaxTiles] = {};
  uint8_t present_[kMaxTiles] = {};
  Move history_[kMaxMoves] = {};
};

}  // namespace mahjong
