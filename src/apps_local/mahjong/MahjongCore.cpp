#include "MahjongCore.h"

#include <cstring>

namespace mahjong {

namespace {

uint32_t nextRand(uint32_t& state) {
  if (state == 0) state = 0x9E3779B9u;
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state;
}

void pushSlot(Slot* out, int& count, const int maxOut, const int x, const int y, const int z) {
  if (count < maxOut) {
    out[count++] = Slot{static_cast<uint8_t>(x), static_cast<uint8_t>(y), static_cast<uint8_t>(z)};
  }
}

void pushRow(Slot* out, int& count, const int maxOut, const int xStart, const int xCount, const int y, const int z) {
  for (int i = 0; i < xCount; ++i) {
    pushSlot(out, count, maxOut, xStart + i * 2, y, z);
  }
}

int buildTurtle(Slot* out, const int maxOut) {
  int n = 0;
  // Layer 0 (87 tiles): classic Shanghai 15x8 footprint with left/right wing caps.
  pushRow(out, n, maxOut, 2, 12, 0, 0);
  pushRow(out, n, maxOut, 6, 8, 2, 0);
  pushRow(out, n, maxOut, 4, 10, 4, 0);
  pushRow(out, n, maxOut, 2, 12, 6, 0);
  pushRow(out, n, maxOut, 2, 12, 8, 0);
  pushRow(out, n, maxOut, 4, 10, 10, 0);
  pushRow(out, n, maxOut, 6, 8, 12, 0);
  pushRow(out, n, maxOut, 2, 12, 14, 0);
  pushSlot(out, n, maxOut, 0, 7, 0);   // left cap
  pushSlot(out, n, maxOut, 26, 7, 0);  // inner right cap
  pushSlot(out, n, maxOut, 28, 7, 0);  // outer right cap

  // Layer 1 (36 tiles): 6x6
  for (int r = 0; r < 6; ++r) pushRow(out, n, maxOut, 8, 6, 2 + r * 2, 1);
  // Layer 2 (16 tiles): 4x4
  for (int r = 0; r < 4; ++r) pushRow(out, n, maxOut, 10, 4, 4 + r * 2, 2);
  // Layer 3 (4 tiles): 2x2
  for (int r = 0; r < 2; ++r) pushRow(out, n, maxOut, 12, 2, 6 + r * 2, 3);
  // Layer 4 (1 tile): apex cap
  pushSlot(out, n, maxOut, 13, 7, 4);
  return n;
}

int buildFortress(Slot* out, const int maxOut) {
  int n = 0;
  // Layer 0 (88 tiles): 12x8 minus 8 outer gate notches.
  for (int r = 0; r < 8; ++r) {
    const int y = r * 2;
    for (int c = 0; c < 12; ++c) {
      const int x = c * 2;
      if ((r == 0 || r == 7) && (c == 5 || c == 6)) continue;
      if ((c == 0 || c == 11) && (r == 3 || r == 4)) continue;
      pushSlot(out, n, maxOut, x, y, 0);
    }
  }
  // Layer 1 (40 tiles): four 3x2 corner bastions (24) + central 4x4 keep (16).
  for (int r = 0; r < 2; ++r) {
    pushRow(out, n, maxOut, 0, 3, r * 2, 1);
    pushRow(out, n, maxOut, 18, 3, r * 2, 1);
    pushRow(out, n, maxOut, 0, 3, 12 + r * 2, 1);
    pushRow(out, n, maxOut, 18, 3, 12 + r * 2, 1);
  }
  for (int r = 0; r < 4; ++r) pushRow(out, n, maxOut, 8, 4, 4 + r * 2, 1);

  // Layer 2 (12 tiles): four 2x1 battlements (8) + central 2x2 keep (4).
  pushRow(out, n, maxOut, 0, 2, 1, 2);
  pushRow(out, n, maxOut, 20, 2, 1, 2);
  pushRow(out, n, maxOut, 0, 2, 13, 2);
  pushRow(out, n, maxOut, 20, 2, 13, 2);
  for (int r = 0; r < 2; ++r) pushRow(out, n, maxOut, 10, 2, 6 + r * 2, 2);

  // Layer 3 (4 tiles): four corner spires.
  pushSlot(out, n, maxOut, 1, 1, 3);
  pushSlot(out, n, maxOut, 21, 1, 3);
  pushSlot(out, n, maxOut, 1, 13, 3);
  pushSlot(out, n, maxOut, 21, 13, 3);
  return n;
}

int buildBridge(Slot* out, const int maxOut) {
  int n = 0;
  // Layer 0 (88 tiles): twin 12x2 banks (48) + twin piers & central span (40).
  pushRow(out, n, maxOut, 0, 12, 0, 0);
  pushRow(out, n, maxOut, 0, 12, 2, 0);
  for (int r = 2; r < 6; ++r) {
    const int y = r * 2;
    pushRow(out, n, maxOut, 0, 3, y, 0);
    pushRow(out, n, maxOut, 8, 4, y, 0);
    pushRow(out, n, maxOut, 18, 3, y, 0);
  }
  pushRow(out, n, maxOut, 0, 12, 12, 0);
  pushRow(out, n, maxOut, 0, 12, 14, 0);

  // Layer 1 (36 tiles): top & bottom roadways (20) + central deck (16).
  pushRow(out, n, maxOut, 2, 10, 2, 1);
  pushRow(out, n, maxOut, 2, 10, 12, 1);
  for (int r = 0; r < 4; ++r) pushRow(out, n, maxOut, 8, 4, 4 + r * 2, 1);

  // Layer 2 (16 tiles): upper arches (12) + center crest (4).
  pushRow(out, n, maxOut, 6, 6, 2, 2);
  pushRow(out, n, maxOut, 6, 6, 12, 2);
  pushRow(out, n, maxOut, 10, 2, 6, 2);
  pushRow(out, n, maxOut, 10, 2, 8, 2);

  // Layer 3 (4 tiles): arch keystones.
  pushRow(out, n, maxOut, 10, 2, 2, 3);
  pushRow(out, n, maxOut, 10, 2, 12, 3);
  return n;
}

int buildMini(Slot* out, const int maxOut) {
  int n = 0;
  // Layer 0 (43 tiles): compact 9x6 mini-turtle footprint.
  pushRow(out, n, maxOut, 2, 6, 0, 0);
  pushRow(out, n, maxOut, 0, 8, 2, 0);
  pushRow(out, n, maxOut, 2, 6, 4, 0);
  pushRow(out, n, maxOut, 2, 6, 6, 0);
  pushRow(out, n, maxOut, 0, 8, 8, 0);
  pushRow(out, n, maxOut, 2, 6, 10, 0);
  pushSlot(out, n, maxOut, 0, 5, 0);   // left cap
  pushSlot(out, n, maxOut, 14, 5, 0);  // inner right cap
  pushSlot(out, n, maxOut, 16, 5, 0);  // outer right cap

  // Layer 1 (16 tiles): 4x4
  for (int r = 0; r < 4; ++r) pushRow(out, n, maxOut, 4, 4, 2 + r * 2, 1);
  // Layer 2 (4 tiles): 2x2
  for (int r = 0; r < 2; ++r) pushRow(out, n, maxOut, 6, 2, 4 + r * 2, 2);
  // Layer 3 (1 tile): apex cap
  pushSlot(out, n, maxOut, 7, 5, 3);
  return n;
}

bool slotsOverlapXY(const Slot& a, const Slot& b) {
  const int dx = a.x >= b.x ? (a.x - b.x) : (b.x - a.x);
  const int dy = a.y >= b.y ? (a.y - b.y) : (b.y - a.y);
  return dx < 2 && dy < 2;
}

// Checks whether slot `i` is free within `occ` (a 0/1 occupancy mask over `slots`).
bool slotIsFree(const Slot* slots, const uint8_t* occ, const int count, const int i) {
  if (i < 0 || i >= count || occ[i] == 0) return false;
  const int ax = slots[i].x;
  const int ay = slots[i].y;
  const int az = slots[i].z;

  bool leftBlocked = false;
  bool rightBlocked = false;

  for (int j = 0; j < count; ++j) {
    if (j == i || occ[j] == 0) continue;
    const int bx = slots[j].x;
    const int by = slots[j].y;
    const int bz = slots[j].z;

    const int dy = by >= ay ? (by - ay) : (ay - by);
    if (dy >= 2) continue;

    if (bz > az) {
      const int dx = bx >= ax ? (bx - ax) : (ax - bx);
      if (dx < 2) return false;  // covered from above
    } else if (bz == az) {
      if (bx + 2 == ax) leftBlocked = true;
      if (bx == ax + 2) rightBlocked = true;
    }
  }
  return !(leftBlocked && rightBlocked);
}

// Builds `pairCount` matching pairs into `pairTiles[2 * pairCount]`.
void buildTileDeck(const int tileCount, uint8_t* pairTiles, uint32_t& rng) {
  int p = 0;
  if (tileCount == 144) {
    // 34 standard tiles x 2 pairs each = 68 pairs.
    for (uint8_t t = 0; t < 34; ++t) {
      pairTiles[p++] = t;
      pairTiles[p++] = t;
      pairTiles[p++] = t;
      pairTiles[p++] = t;
    }
    // 4 Flowers (any match -> 2 pairs), shuffled internally so pairings vary.
    uint8_t flowers[4] = {34, 35, 36, 37};
    for (int i = 3; i > 0; --i) {
      const int j = static_cast<int>(nextRand(rng) % static_cast<uint32_t>(i + 1));
      const uint8_t tmp = flowers[i];
      flowers[i] = flowers[j];
      flowers[j] = tmp;
    }
    for (int i = 0; i < 4; ++i) pairTiles[p++] = flowers[i];

    // 4 Seasons (any match -> 2 pairs).
    uint8_t seasons[4] = {38, 39, 40, 41};
    for (int i = 3; i > 0; --i) {
      const int j = static_cast<int>(nextRand(rng) % static_cast<uint32_t>(i + 1));
      const uint8_t tmp = seasons[i];
      seasons[i] = seasons[j];
      seasons[j] = tmp;
    }
    for (int i = 0; i < 4; ++i) pairTiles[p++] = seasons[i];
  } else {
    // Mini (64 tiles = 32 pairs = 16 quads across all suits).
    static constexpr uint8_t kMiniQuads[15] = {
        0, 1, 2, 3,     // Dots 1-4
        9, 10, 11, 12,  // Bamboo 1-4
        18, 19, 20, 21, // Characters 1-4
        31, 32, 33,     // Dragons Red, Green, White
    };
    for (int i = 0; i < 15 && p + 4 <= tileCount; ++i) {
      const uint8_t t = kMiniQuads[i];
      pairTiles[p++] = t;
      pairTiles[p++] = t;
      pairTiles[p++] = t;
      pairTiles[p++] = t;
    }
    uint8_t flowers[4] = {34, 35, 36, 37};
    for (int i = 3; i > 0; --i) {
      const int j = static_cast<int>(nextRand(rng) % static_cast<uint32_t>(i + 1));
      const uint8_t tmp = flowers[i];
      flowers[i] = flowers[j];
      flowers[j] = tmp;
    }
    for (int i = 0; i < 4 && p < tileCount; ++i) pairTiles[p++] = flowers[i];
  }

  // Fisher-Yates shuffle the pairs (keeping each adjacent pair together).
  const int pairCount = tileCount / 2;
  for (int i = pairCount - 1; i > 0; --i) {
    const int j = static_cast<int>(nextRand(rng) % static_cast<uint32_t>(i + 1));
    const uint8_t a0 = pairTiles[i * 2];
    const uint8_t a1 = pairTiles[i * 2 + 1];
    pairTiles[i * 2] = pairTiles[j * 2];
    pairTiles[i * 2 + 1] = pairTiles[j * 2 + 1];
    pairTiles[j * 2] = a0;
    pairTiles[j * 2 + 1] = a1;
  }
}

}  // namespace

Suit suitOf(const uint8_t tile) {
  if (tile < 9) return Suit::Dots;
  if (tile < 18) return Suit::Bamboo;
  if (tile < 27) return Suit::Characters;
  if (tile < 31) return Suit::Wind;
  if (tile < 34) return Suit::Dragon;
  if (tile < 38) return Suit::Flower;
  return Suit::Season;
}

int rankOf(const uint8_t tile) {
  if (tile < 9) return tile + 1;
  if (tile < 18) return (tile - 9) + 1;
  if (tile < 27) return (tile - 18) + 1;
  if (tile < 31) return tile - 27;
  if (tile < 34) return tile - 31;
  if (tile < 38) return tile - 34;
  return tile - 38;
}

uint8_t matchGroup(const uint8_t tile) {
  if (tile >= kTileKinds) return kNoTile;
  if (tile < 34) return tile;
  if (tile < 38) return 34;
  return 35;
}

bool tilesMatch(const uint8_t a, const uint8_t b) {
  if (a >= kTileKinds || b >= kTileKinds) return false;
  return matchGroup(a) == matchGroup(b);
}

LayoutInfo layoutInfo(const LayoutId id) {
  switch (id) {
    case LayoutId::Fortress:
      return {LayoutId::Fortress, "FORTRESS", "144 TILES - FOUR TOWERS", 144, 24, 16, 4};
    case LayoutId::Bridge:
      return {LayoutId::Bridge, "BRIDGE", "144 TILES - TWIN ARCHES", 144, 24, 16, 4};
    case LayoutId::Mini:
      return {LayoutId::Mini, "MINI", "64 TILES - LARGE TILES", 64, 18, 12, 4};
    case LayoutId::Turtle:
    default:
      return {LayoutId::Turtle, "TURTLE", "144 TILES - CLASSIC", 144, 30, 16, 5};
  }
}

int fillLayoutSlots(const LayoutId id, Slot* out, const int maxOut) {
  switch (id) {
    case LayoutId::Fortress:
      return buildFortress(out, maxOut);
    case LayoutId::Bridge:
      return buildBridge(out, maxOut);
    case LayoutId::Mini:
      return buildMini(out, maxOut);
    case LayoutId::Turtle:
    default:
      return buildTurtle(out, maxOut);
  }
}

Game::Game() {
  std::memset(tiles_, kNoTile, sizeof(tiles_));
  std::memset(present_, 0, sizeof(present_));
  loadLayout(LayoutId::Mini);
}

void Game::loadLayout(const LayoutId layout) {
  layout_ = layout;
  tileCount_ = fillLayoutSlots(layout, slots_, kMaxTiles);
}

bool Game::peelAssign(const uint8_t* activeIdx, const int activeCount, const uint8_t* pairTiles, uint32_t& rng,
                      const bool avoidVerticalMatch) {
  if (activeCount <= 0 || (activeCount % 2) != 0) return false;

  uint8_t occ[kMaxTiles] = {};
  for (int i = 0; i < activeCount; ++i) occ[activeIdx[i]] = 1;

  uint8_t assigned[kMaxTiles];
  std::memset(assigned, kNoTile, sizeof(assigned));

  uint8_t freeList[kMaxTiles] = {};
  uint16_t weights[kMaxTiles] = {};

  const int pairs = activeCount / 2;
  for (int step = 0; step < pairs; ++step) {
    const uint8_t grp = matchGroup(pairTiles[step * 2]);
    int freeCount = 0;
    uint32_t totalWeight = 0;
    for (int i = 0; i < activeCount; ++i) {
      const uint8_t idx = activeIdx[i];
      if (occ[idx] == 0 || !slotIsFree(slots_, occ, tileCount_, idx)) continue;
      if (avoidVerticalMatch) {
        bool verticalConflict = false;
        for (int j = 0; j < activeCount; ++j) {
          const uint8_t other = activeIdx[j];
          if (assigned[other] != kNoTile && matchGroup(assigned[other]) == grp &&
              slotsOverlapXY(slots_[idx], slots_[other])) {
            verticalConflict = true;
            break;
          }
        }
        if (verticalConflict) continue;
      }
      freeList[freeCount] = idx;
      // Weight higher layers more strongly so tall stacks peel cleanly before
      // their supporting base collapses into a vertical deadlock.
      const uint16_t w = static_cast<uint16_t>(1 + slots_[idx].z * 3);
      weights[freeCount] = w;
      totalWeight += w;
      freeCount++;
    }
    if (freeCount < 2) return false;

    auto pickWeighted = [&](const int excludePos) -> int {
      uint32_t sum = totalWeight;
      if (excludePos >= 0) sum -= weights[excludePos];
      if (sum == 0) return -1;
      uint32_t r = nextRand(rng) % sum;
      for (int k = 0; k < freeCount; ++k) {
        if (k == excludePos) continue;
        if (r < weights[k]) return k;
        r -= weights[k];
      }
      for (int k = freeCount - 1; k >= 0; --k) {
        if (k != excludePos) return k;
      }
      return -1;
    };

    const int posA = pickWeighted(-1);
    const int posB = pickWeighted(posA);
    if (posA < 0 || posB < 0) return false;

    const uint8_t slotA = freeList[posA];
    const uint8_t slotB = freeList[posB];
    assigned[slotA] = pairTiles[step * 2];
    assigned[slotB] = pairTiles[step * 2 + 1];
    occ[slotA] = 0;
    occ[slotB] = 0;
  }

  for (int i = 0; i < activeCount; ++i) {
    const uint8_t idx = activeIdx[i];
    tiles_[idx] = assigned[idx];
  }
  return true;
}

void Game::deal(const LayoutId layout, const uint32_t seed) {
  loadLayout(layout);
  seed_ = seed != 0 ? seed : 1u;
  moveCount_ = 0;
  shuffleCount_ = 0;
  remaining_ = tileCount_;

  std::memset(tiles_, kNoTile, sizeof(tiles_));
  std::memset(present_, 0, sizeof(present_));
  uint8_t activeIdx[kMaxTiles] = {};
  for (int i = 0; i < tileCount_; ++i) {
    present_[i] = 1;
    activeIdx[i] = static_cast<uint8_t>(i);
  }

  uint32_t rng = seed_;
  uint8_t pairTiles[kMaxTiles] = {};
  buildTileDeck(tileCount_, pairTiles, rng);

  // Reverse-peel until a guaranteed-solvable deal with no vertically stacked
  // matching tiles succeeds (usually attempt 1; cap at 64 attempts).
  bool ok = false;
  for (int attempt = 0; attempt < 64 && !ok; ++attempt) {
    ok = peelAssign(activeIdx, tileCount_, pairTiles, rng, true);
  }
  for (int attempt = 0; attempt < 64 && !ok; ++attempt) {
    ok = peelAssign(activeIdx, tileCount_, pairTiles, rng, false);
  }
  if (!ok) {
    // Fallback: deterministic highest-layer-first peel.
    for (int i = 0; i < tileCount_; ++i) tiles_[i] = pairTiles[i];
  }
}

bool Game::isFree(const int idx) const { return slotIsFree(slots_, present_, tileCount_, idx); }

bool Game::removePair(const int idxA, const int idxB) {
  if (idxA == idxB) return false;
  if (!isFree(idxA) || !isFree(idxB)) return false;
  if (!tilesMatch(tiles_[idxA], tiles_[idxB])) return false;

  if (moveCount_ < kMaxMoves) {
    history_[moveCount_] =
        Move{static_cast<uint8_t>(idxA), static_cast<uint8_t>(idxB), tiles_[idxA], tiles_[idxB]};
  }
  present_[idxA] = 0;
  present_[idxB] = 0;
  moveCount_++;
  remaining_ -= 2;
  return true;
}

bool Game::undo() {
  if (moveCount_ <= 0) return false;
  moveCount_--;
  const Move& m = history_[moveCount_];
  if (m.a >= tileCount_ || m.b >= tileCount_) return false;
  present_[m.a] = 1;
  present_[m.b] = 1;
  tiles_[m.a] = m.tileA;
  tiles_[m.b] = m.tileB;
  remaining_ += 2;
  return true;
}

int Game::openPairCount() const {
  uint8_t freeIdx[kMaxTiles];
  int freeCount = 0;
  for (int i = 0; i < tileCount_; ++i) {
    if (isFree(i)) freeIdx[freeCount++] = static_cast<uint8_t>(i);
  }
  int pairs = 0;
  for (int i = 0; i < freeCount; ++i) {
    for (int j = i + 1; j < freeCount; ++j) {
      if (tilesMatch(tiles_[freeIdx[i]], tiles_[freeIdx[j]])) pairs++;
    }
  }
  return pairs;
}

Pair Game::findHint(const int index) const {
  uint8_t freeIdx[kMaxTiles];
  int freeCount = 0;
  for (int i = 0; i < tileCount_; ++i) {
    if (isFree(i)) freeIdx[freeCount++] = static_cast<uint8_t>(i);
  }
  int total = 0;
  for (int i = 0; i < freeCount; ++i) {
    for (int j = i + 1; j < freeCount; ++j) {
      if (tilesMatch(tiles_[freeIdx[i]], tiles_[freeIdx[j]])) total++;
    }
  }
  if (total == 0) return {};

  const int target = ((index % total) + total) % total;
  int seen = 0;
  for (int i = 0; i < freeCount; ++i) {
    for (int j = i + 1; j < freeCount; ++j) {
      if (tilesMatch(tiles_[freeIdx[i]], tiles_[freeIdx[j]])) {
        if (seen == target) return Pair{freeIdx[i], freeIdx[j]};
        seen++;
      }
    }
  }
  return {};
}

bool Game::reshuffle(const uint32_t seed) {
  if (remaining_ < 2 || (remaining_ % 2) != 0) return false;

  uint8_t activeIdx[kMaxTiles] = {};
  uint8_t pool[kMaxTiles] = {};
  int activeCount = 0;
  for (int i = 0; i < tileCount_; ++i) {
    if (present_[i] != 0) {
      activeIdx[activeCount] = static_cast<uint8_t>(i);
      pool[activeCount] = tiles_[i];
      activeCount++;
    }
  }

  // Group remaining tiles into matching pairs so reverse peeling keeps the
  // exact multiset of tiles currently on the board.
  uint8_t used[kMaxTiles] = {};
  uint8_t pairTiles[kMaxTiles] = {};
  int p = 0;
  for (int i = 0; i < activeCount; ++i) {
    if (used[i]) continue;
    int match = -1;
    for (int j = i + 1; j < activeCount; ++j) {
      if (!used[j] && tilesMatch(pool[i], pool[j])) {
        match = j;
        break;
      }
    }
    if (match < 0) return false;
    used[i] = 1;
    used[match] = 1;
    pairTiles[p++] = pool[i];
    pairTiles[p++] = pool[match];
  }

  uint32_t rng = seed != 0 ? seed : (seed_ ^ static_cast<uint32_t>(shuffleCount_ + 1) * 0x9E3779B9u);
  const int pairCount = activeCount / 2;
  for (int i = pairCount - 1; i > 0; --i) {
    const int j = static_cast<int>(nextRand(rng) % static_cast<uint32_t>(i + 1));
    const uint8_t a0 = pairTiles[i * 2];
    const uint8_t a1 = pairTiles[i * 2 + 1];
    pairTiles[i * 2] = pairTiles[j * 2];
    pairTiles[i * 2 + 1] = pairTiles[j * 2 + 1];
    pairTiles[j * 2] = a0;
    pairTiles[j * 2 + 1] = a1;
  }

  bool ok = false;
  for (int attempt = 0; attempt < 32 && !ok; ++attempt) {
    ok = peelAssign(activeIdx, activeCount, pairTiles, rng, true);
  }
  for (int attempt = 0; attempt < 32 && !ok; ++attempt) {
    ok = peelAssign(activeIdx, activeCount, pairTiles, rng, false);
  }
  if (!ok) {
    // The remaining stack geometry itself cannot be peeled (e.g. two tiles
    // stacked directly on top of each other with only one free slot). Flatten
    // the remaining tiles onto the lowest, most centered slots of the layout so
    // reshuffle always rescues the board.
    const LayoutInfo info = layoutInfo(layout_);
    auto centerDist = [&](const Slot& s) -> int {
      const int dx = (static_cast<int>(s.x) * 2 + 2) - info.spanX;
      const int dy = (static_cast<int>(s.y) * 2 + 2) - info.spanY;
      return (dx >= 0 ? dx : -dx) + (dy >= 0 ? dy : -dy);
    };
    auto comesAfter = [&](const Slot& a, const Slot& b) -> bool {
      if (a.z != b.z) return a.z > b.z;
      const int ad = centerDist(a);
      const int bd = centerDist(b);
      if (ad != bd) return ad > bd;
      if (a.y != b.y) return a.y > b.y;
      return a.x > b.x;
    };
    for (int i = 0; i < tileCount_; ++i) used[i] = static_cast<uint8_t>(i);
    for (int i = 1; i < tileCount_; ++i) {
      const uint8_t key = used[i];
      const Slot& ks = slots_[key];
      int j = i - 1;
      while (j >= 0 && comesAfter(slots_[used[j]], ks)) {
        used[j + 1] = used[j];
        j--;
      }
      used[j + 1] = key;
    }
    std::memset(present_, 0, sizeof(present_));
    for (int i = 0; i < activeCount; ++i) {
      activeIdx[i] = used[i];
      present_[activeIdx[i]] = 1;
    }
    for (int attempt = 0; attempt < 32 && !ok; ++attempt) {
      ok = peelAssign(activeIdx, activeCount, pairTiles, rng, true);
    }
    for (int attempt = 0; attempt < 32 && !ok; ++attempt) {
      ok = peelAssign(activeIdx, activeCount, pairTiles, rng, false);
    }
  }
  if (!ok) {
    // Last-resort fallback: place a matching pair on two currently free slots.
    uint8_t freeIdx[kMaxTiles] = {};
    int freeCount = 0;
    for (int i = 0; i < activeCount; ++i) {
      if (isFree(activeIdx[i])) freeIdx[freeCount++] = activeIdx[i];
    }
    if (freeCount < 2) return false;
    // Assign the first pair to the first two free slots, remaining linearly.
    uint8_t placed[kMaxTiles] = {};
    tiles_[freeIdx[0]] = pairTiles[0];
    tiles_[freeIdx[1]] = pairTiles[1];
    placed[freeIdx[0]] = 1;
    placed[freeIdx[1]] = 1;
    int k = 2;
    for (int i = 0; i < activeCount; ++i) {
      const uint8_t idx = activeIdx[i];
      if (!placed[idx] && k < activeCount) tiles_[idx] = pairTiles[k++];
    }
  }

  moveCount_ = 0;  // Cannot undo past a reshuffle.
  shuffleCount_++;
  return openPairCount() > 0;
}

int Game::drawOrder(uint8_t* out, const int maxOut) const {
  const int count = tileCount_ < maxOut ? tileCount_ : maxOut;
  for (int i = 0; i < count; ++i) out[i] = static_cast<uint8_t>(i);

  // Insertion sort back-to-front: z ascending, then y ascending, then x ascending.
  // Because our 3D tile bevel extends to the bottom-right (+x, +y), painting
  // lower z, lower y, and lower x first ensures tiles to the right/below and
  // above naturally overlap earlier tiles' 3D edges cleanly.
  for (int i = 1; i < count; ++i) {
    const uint8_t key = out[i];
    const Slot& ks = slots_[key];
    int j = i - 1;
    while (j >= 0) {
      const Slot& js = slots_[out[j]];
      const bool after = (js.z > ks.z) || (js.z == ks.z && js.y > ks.y) ||
                         (js.z == ks.z && js.y == ks.y && js.x > ks.x);
      if (!after) break;
      out[j + 1] = out[j];
      j--;
    }
    out[j + 1] = key;
  }
  return count;
}

void Game::save(Save& out) const {
  out = Save{};
  out.layout = static_cast<uint8_t>(layout_);
  out.tileCount = static_cast<uint8_t>(tileCount_);
  out.moveCount = static_cast<uint8_t>(moveCount_);
  out.shuffleCount = static_cast<uint8_t>(shuffleCount_);
  out.seed = seed_;
  std::memcpy(out.tiles, tiles_, sizeof(tiles_));
  std::memcpy(out.present, present_, sizeof(present_));
  std::memcpy(out.history, history_, sizeof(history_));
}

bool Game::restore(const Save& in) {
  if (in.layout >= static_cast<uint8_t>(LayoutId::Count)) return false;
  const LayoutId id = static_cast<LayoutId>(in.layout);
  const LayoutInfo info = layoutInfo(id);
  if (in.tileCount != info.tileCount) return false;
  if (in.moveCount > kMaxMoves) return false;

  // Validate tiles and count remaining (must be even and matchable).
  int rem = 0;
  int groupCounts[36] = {};
  for (int i = 0; i < info.tileCount; ++i) {
    if (in.tiles[i] >= kTileKinds) return false;
    if (in.present[i] > 1) return false;
    if (in.present[i] == 1) {
      rem++;
      groupCounts[matchGroup(in.tiles[i])]++;
    }
  }
  if ((rem % 2) != 0) return false;
  for (int g = 0; g < 36; ++g) {
    if ((groupCounts[g] % 2) != 0) return false;
  }
  for (int m = 0; m < in.moveCount; ++m) {
    const Move& mv = in.history[m];
    if (mv.a >= info.tileCount || mv.b >= info.tileCount || mv.a == mv.b) return false;
    if (!tilesMatch(mv.tileA, mv.tileB)) return false;
  }

  loadLayout(id);
  moveCount_ = in.moveCount;
  shuffleCount_ = in.shuffleCount;
  seed_ = in.seed != 0 ? in.seed : 1u;
  remaining_ = rem;
  std::memcpy(tiles_, in.tiles, sizeof(tiles_));
  std::memcpy(present_, in.present, sizeof(present_));
  std::memcpy(history_, in.history, sizeof(history_));
  return true;
}

}  // namespace mahjong
