// SPDX-License-Identifier: GPL-3.0-or-later
#include "render/statustext.hpp"
#include "test.hpp"

using namespace rah;

TEST(status_text_tracker_restores_background) {
    const std::string file = Font::findSystemFont(false, false);
    Font font;
    if (file.empty() || !font.open(file, 12)) return;  // ohne Schrift nichts zu prüfen
    Surface565 bg;
    for (std::size_t i = 0; i < bg.pixels.size(); ++i) bg.pixels[i] = static_cast<std::uint16_t>(i % 1000);
    const Rect r{40, 424, 600, 475};
    Surface565 direct = bg, s = bg;
    drawTextWordBreak(font, direct, r, "Dann kann's ja losgehen.", 0xFFFF);
    StatusTextTracker t;
    CHECK(!t.visible(s));
    t.draw(font, s, r, "Dann kann's ja losgehen.");
    CHECK(s.pixels == direct.pixels);  // Spielbild wie ohne Option
    t.draw(font, s, r, "Dann kann's ja losgehen.");  // rendererRedrawStatusText ohne Löschen
    CHECK(t.visible(s) && t.lines().size() == 1);
    Surface565 copy = s;
    t.erase(copy);
    CHECK(copy.pixels == bg.pixels);
    CHECK(!t.visible(bg));  // gelöscht → nicht mehr zeigen
}
