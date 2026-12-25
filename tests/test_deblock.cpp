// SPDX-License-Identifier: GPL-3.0-or-later
#include "test.hpp"
#include "video/deblock.hpp"

using namespace rah;

namespace {
std::vector<std::uint8_t> split(int left, int right) {  // 8×8, Kante bei x = 4
    std::vector<std::uint8_t> v;
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x)
            for (int c = 0; c < 3; ++c) v.push_back(static_cast<std::uint8_t>(x < 4 ? left : right));
    return v;
}
int at(const std::vector<std::uint8_t>& v, int x, int y) { return v[static_cast<std::size_t>((y * 8 + x) * 3)]; }
}  // namespace

TEST(deblock_ramps_small_steps_only) {
    auto v = split(100, 116);
    deblockVideo(v, 8, 8, 4);
    CHECK(at(v, 2, 3) == 100 && at(v, 3, 3) == 104 && at(v, 4, 3) == 112 && at(v, 5, 3) == 116);
    const auto hard = split(60, 160);
    v = hard;
    deblockVideo(v, 8, 8, 4);
    CHECK(v == hard);
}

TEST(deblock_keeps_transparent_pixels) {
    const auto key = split(0, 20);  // links Farbschlüssel
    auto v = key;
    deblockVideo(v, 8, 8, 4);
    CHECK(v == key);
    v = split(8, 40);  // sichtbares Dunkel wird nie zum Farbschlüssel
    deblockVideo(v, 8, 8, 2);
    for (std::size_t i = 0; i < v.size(); i += 3) CHECK(v[i] >= 8);
}
