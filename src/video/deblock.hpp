// SPDX-License-Identifier: GPL-3.0-or-later
// Port-Option (Standard aus): Blockkanten der Videos glätten (docs/VIDEO.md „Glättung“).
#pragma once

#include <cstdint>
#include <vector>

namespace rah {

// rgb: RGB24, oben zuerst. cell: Kantenabstand in Pixeln (Cinepak 2: Blöcke 4×4 aus Zellen 2×2;
// Indeo 4). Nur kleine Sprünge zwischen flachen Nachbarn werden zu einer Rampe; echte Kanten
// bleiben. Pixel, die in RGB565 den Farbschlüssel 0 ergeben, bleiben unberührt, und es entstehen keine.
void deblockVideo(std::vector<std::uint8_t>& rgb, int width, int height, int cell);

}  // namespace rah
