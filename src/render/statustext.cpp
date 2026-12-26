// SPDX-License-Identifier: GPL-3.0-or-later
#include "render/statustext.hpp"

#include <algorithm>

namespace rah {

void StatusTextTracker::draw(const Font& font, Surface565& screen, const Rect& r, std::string_view text) {
    Surface565 mask(screen.width, screen.height);
    drawTextWordBreak(font, mask, r, text, 0xFFFF);
    std::vector<Px> now;
    auto old = px_.begin();
    for (std::size_t i = 0; i < mask.pixels.size(); ++i) {
        if (!mask.pixels[i]) continue;
        // Neu gezeichnet, ohne dass gelöscht wurde: Untergrund vom ersten Mal behalten
        while (old != px_.end() && old->at < i) ++old;
        const bool ours = old != px_.end() && old->at == i && screen.pixels[i] == 0xFFFF;
        now.push_back({i, ours ? old->under : screen.pixels[i]});
    }
    px_ = std::move(now);
    lines_ = wrapText(font, text, r.width());
    rect_ = r;
    lineHeight_ = font.cellHeight();
    drawTextWordBreak(font, screen, r, text, 0xFFFF);
}

bool StatusTextTracker::visible(const Surface565& s) const {
    return !px_.empty() && px_.back().at < s.pixels.size() &&
           std::all_of(px_.begin(), px_.end(), [&](const Px& p) { return s.pixels[p.at] == 0xFFFF; });
}

void StatusTextTracker::erase(Surface565& s) const {
    for (const Px& p : px_)
        if (p.at < s.pixels.size()) s.pixels[p.at] = p.under;
}

}  // namespace rah
