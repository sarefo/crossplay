#pragma once

// 1-bit monochrome Mahjong tile renderer.
//
// Draws all 42 tiles of an authentic Mahjong set (Dots 1-9, Bamboo 1-9,
// Characters 1-9, Winds E/S/W/N, Dragons Red/Green/White, Flowers 1-4,
// Seasons 1-4) with classic oblique 3D depth walls that stay legible in pure
// 1-bit black-and-white from 42x46px (144-tile Turtle) up to 64x70px (Mini).
//
// Freestanding C++17: depends only on ToyboxScreen and MahjongCore so
// host-tests/ui can render and verify every screen without a device.

#include "../ui/ToyboxScreen.h"
#include "MahjongCore.h"

namespace mahjongui {

namespace fui = freeink::ui;

enum class TileState : uint8_t {
  Free = 0,      // Bright white face, crisp 2px border
  Blocked = 1,   // Light-dithered face (CardArt's dimmed idiom) when shading is enabled
  Selected = 2,  // Inverted black face with white ink, unmistakable on e-ink
  Hinted = 3,    // White face with heavy outer frame + corner brackets
};

// Draws a single 3D Mahjong tile whose front face occupies `face`, with a
// bottom-right oblique extrusion of `depth` pixels (typically 3 or 4).
void drawTile(toybox::Screen& screen, const fui::Rect& face, int16_t depth, uint8_t tile, TileState state);

}  // namespace mahjongui
