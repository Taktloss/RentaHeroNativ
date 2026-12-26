// SPDX-License-Identifier: GPL-3.0-or-later
// Port-Option „Glatte Untertitel“ (Standard aus, docs/FILTERS.md): merkt sich die Pixel des
// Statustextes im Bildschirm. Das Spielbild bleibt wie im Original; nur für die Ausgabe wird der
// Text entfernt und in Fensterauflösung neu gezeichnet.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "core/rect.hpp"
#include "render/font.hpp"
#include "render/surface.hpp"

namespace rah {

class StatusTextTracker {
public:
    // Statustext wie im Original zeichnen (drawTextWordBreak, weiß) und Pixel + Untergrund merken
    void draw(const Font& font, Surface565& screen, const Rect& r, std::string_view cp1252);
    // Steht der gemerkte Text noch unverändert im Bild?
    bool visible(const Surface565& screen) const;
    // Text aus einer Kopie des Bildes entfernen (Untergrund einsetzen)
    void erase(Surface565& copy) const;

    const std::vector<std::string>& lines() const { return lines_; }  // Codepage 1252
    const Rect& rect() const { return rect_; }
    int lineHeight() const { return lineHeight_; }

private:
    struct Px {
        std::size_t at;
        std::uint16_t under;
    };
    std::vector<Px> px_;  // aufsteigend nach at
    std::vector<std::string> lines_;
    Rect rect_{};
    int lineHeight_ = 0;
};

}  // namespace rah
