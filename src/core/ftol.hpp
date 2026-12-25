// SPDX-License-Identifier: GPL-3.0-or-later
// __ftol (MSVC-Laufzeit 0x0044F08C): double → int mit Abschneiden Richtung 0
#pragma once

#include <cstdint>

namespace rah {

// orig: Rent-A-Hero.exe 0x0044F08C __ftol – FISTP mit 64 Bit (0x0044F0A5), zurück kommt die untere
// Hälfte (eax). Außerhalb von int64, ∞ und NaN: 0x8000000000000000 → 0, nicht 0x80000000.
inline int ftol(double v) {
    if (!(v >= -9223372036854775808.0 && v < 9223372036854775808.0)) return 0;
    return static_cast<int>(static_cast<std::uint32_t>(static_cast<std::int64_t>(v)));
}

// Betrag wie CDQ/XOR/SUB: abs(INT_MIN) bleibt INT_MIN
inline int iabs(int v) {
    return v < 0 ? static_cast<int>(0u - static_cast<unsigned>(v)) : v;
}

}  // namespace rah
