// SPDX-License-Identifier: GPL-3.0-or-later
#include "video/deblock.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>

namespace rah {

namespace {

constexpr int kFull = 20;  // bis zu diesem Sprung volle Glättung …
constexpr int kNone = 44;  // … ab hier keine (echte Kante)

bool isKey(const std::uint8_t* p) { return p[0] < 8 && p[1] < 4 && p[2] < 8; }  // pack565 == 0

int maxDiff(const std::uint8_t* a, const std::uint8_t* b) {
    return std::max({std::abs(a[0] - b[0]), std::abs(a[1] - b[1]), std::abs(a[2] - b[2])});
}

// Kante zwischen p0 und q0; p1/q1 liegen dahinter (Abstand step)
void edge(std::uint8_t* q0, std::ptrdiff_t step) {
    std::uint8_t *p0 = q0 - step, *p1 = p0 - step, *q1 = q0 + step;
    if (isKey(p0) || isKey(q0)) return;
    const int d = maxDiff(p0, q0);
    if (d == 0 || d >= kNone) return;
    // Zeichnung innerhalb der Zellen (feine Details) → keine Blockkante
    const int inner = std::max(maxDiff(p1, p0), maxDiff(q0, q1));
    if (inner * 2 > d + 4) return;
    const int w = d <= kFull ? 256 : 256 * (kNone - d) / (kNone - kFull);
    std::uint8_t np[3], nq[3];
    for (int c = 0; c < 3; ++c) {
        const int delta = (q0[c] - p0[c]) * w / 1024;  // bis zu einem Viertel: a a b b → a ¾ ¼ b
        np[c] = static_cast<std::uint8_t>(p0[c] + delta);
        nq[c] = static_cast<std::uint8_t>(q0[c] - delta);
    }
    if (isKey(np) || isKey(nq)) return;
    std::copy(np, np + 3, p0);
    std::copy(nq, nq + 3, q0);
}

}  // namespace

void deblockVideo(std::vector<std::uint8_t>& rgb, int width, int height, int cell) {
    if (cell < 2 || width < 4 || height < 4) return;
    const auto w = static_cast<std::size_t>(width), h = static_cast<std::size_t>(height), n = static_cast<std::size_t>(cell);
    if (rgb.size() < w * h * 3) return;
    const std::size_t row = w * 3;
    for (std::size_t y = 0; y < h; ++y)
        for (std::size_t x = n; x + 1 < w; x += n) edge(&rgb[y * row + x * 3], 3);
    for (std::size_t y = n; y + 1 < h; y += n)
        for (std::size_t x = 0; x < w; ++x) edge(&rgb[y * row + x * 3], static_cast<std::ptrdiff_t>(row));
}

}  // namespace rah
