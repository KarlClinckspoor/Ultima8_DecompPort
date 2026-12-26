#pragma once
#include <cstdint>
#include <vector>
// Draws a frame (from its compression word on) on a screen with one of the game's drawers: plain, flipped,
// remapped, flipped remapped, blended, flipped blended. false when the drawer would have broken the game.
bool drawFrame(int drawer, std::vector<uint8_t> &memory, int width, int height, int x, int y, const uint8_t *frame, const uint8_t *table);
