// SPDX-License-Identifier: GPL-3.0-or-later
// Einstieg (SDL3). Vorerst ein Szenen-Betrachter: lädt eine Szene, schaltet zur Ansicht alle
// Ebenen und Bereiche ein und lässt Animationen in Schleife laufen (nicht Original – das tun
// später die Schauplätze). Klicks lösen Bereichs-Ereignisse aus, die ausgegeben werden; Überfahren zeigt Bereichstext
// und Zeiger wie im Original. Der Frame-Ablauf folgt Game_Idle (0x004030C0, docs/TIMING.md):
// CSzene_Update → Compose → Ausgabe (Szene bei y + 60) → CSzene_DispatchEvents.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <array>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "audio/mixer.hpp"
#include "engine/animlayer.hpp"
#include "engine/audio.hpp"
#include "engine/help.hpp"
#include "engine/scene.hpp"
#include "game/game.hpp"
#include "game/menu.hpp"
#include "game/savegame.hpp"
#include "game/walkthrough.hpp"
#include "formats/pe.hpp"
#include "render/font.hpp"
#include "video/ffvideo.hpp"
#include "app/launcher.hpp"
#include "app/platform.hpp"
#include "app/present/presenter.hpp"
#include "app/ui.hpp"
#include "vfs/dirfs.hpp"
#include "vfs/vfs.hpp"
#ifdef RAH_HAVE_UNSHIELD
#include "vfs/install.hpp"
#endif

using namespace rah;

namespace {

constexpr int kScreenW = 640, kScreenH = 480, kSceneTop = 60;

struct Options {
    std::vector<std::string> cd;  // Ordner, .iso oder .cue (mehrfach)
    std::string common;
    int location = 1;
    std::string scene = "7A";
    unsigned loadMask = 0xFFFF;
    int frames = -1;  // > 0: nach so vielen Frames beenden
    int frameMs = 1;  // Pause je Frame (Original: keine, TIMING.md)
    std::string dump; // PPM des Bildschirms am Ende
    std::string walkthrough;  // --walkthrough <skript> (Durchspiel-Treiber, WALKTHROUGH.md)
    int virtualClock = 0;     // --virtual-clock <ms>: Uhr je Bild um ms weiter, ohne Warten
    bool hidden = false;
    bool debug = false;  // --debug
    std::string exe;   // installierte Rent-A-Hero.exe (Zeiger); sonst <Common>/../Rent-A-Hero.exe
    std::string font;  // Schriftdatei für die Bereichstexte (sonst Systemsuche)
    int mouseX = -1, mouseY = -1;  // Mausbewegung nach dem ersten Frame (kopflose Prüfung)
    int clickX = -1, clickY = -1;  // Klick im zweiten Frame (kopflose Prüfung)
    struct TimedClick {
        int frame, x, y;
        bool done = false;  // verschachteltes Game_Idle läuft mit derselben Bildnummer
    };
    std::vector<TimedClick> clicksAt;  // --click-at <bild> <x> <y> (mehrfach)
    int walkX = -1, walkY = -1;    // Held läuft im zweiten Frame dorthin (Szenenkoordinaten)
    std::vector<int> items;        // Inventarleiste zeigen und diese Gegenstände hinzufügen
    std::string hint;              // Hilfe-Symbol zeigen; Klick darauf öffnet diese HLP-Datei
    int gameLoc = -1, gameScene = 0, gamePrev = 0;  // Spielmodus: Schauplatz/Szene starten (Intro: 40 114)
    bool subtitles = false;           // rah.ini [MODES] SubTitles
    bool mute = false;                // ohne Tonausgabe
    bool audio3d = false;             // 3D-Ton wie mit Hardware-3D und EAX 1.0 (AUDIO.md „3D“)
    int musicVol = 100, sfxVol = 100, speechVol = 100;  // rah.ini [SOUNDS]
    std::string audioDump;            // Mischer-Ausgabe als WAV mitschneiden (Prüfung)
    bool play = false;                // wie das Original starten: Neues Spiel (bzw. Autoload), Menü
    // rah.ini [MODES] AutoLoadGame: SaveGameExit.rah beim Start laden; Vorgabe 1 wie im Original
    // (GetPrivateProfileIntA-Default in 0x00404DB0)
    bool autoLoad = true;
    // Port-Option (Abweichung, Standard aus): Fenster schließen speichert wie „Beenden“ im
    // Spielmenü nach SaveGameExit.rah (Auftrag 4), wenn Speichern gerade möglich ist
    bool saveOnClose = false;
    std::string saveDir;              // Spielstandordner (Standard: Benutzer-Datenordner; MENU.md)
    std::string loadPath;             // --load: diesen Spielstand statt Neues Spiel (Startmenü)
    bool skipIntro = false;           // Port-Option: Neues Spiel ohne Intro (LAUNCHER.md)
    bool fixWalkJump = false;         // Port-Korrektur: Klick ohne Weg → stehen bleiben (PATHFINDING.md)
    bool fixMonasteryLoad = false;    // Port-Korrektur: Laden im Kloster zählt nicht als Besuch (loc06.md)
    bool timerThread = false;         // --timer-thread original: Timer im eigenen Thread (TIMING.md)
    bool showHotspots = false;        // Prüfung: Hotspots immer zeigen wie mit Tab (HOTSPOTS.md)
    bool fullscreen = false;
    std::string filter, crt;          // --filter / --crt (sonst launcher.ini)
    bool deband = false, smoothVideo = false, smoothText = false, noIntegerScale = false;
    std::string renderer;             // --renderer sdl: ohne OpenGL (Prüfung des Ersatzwegs)
    std::string shot;                 // --shot <datei.bmp>: Fensterbild (mit Filter) am Ende
    std::vector<std::pair<int, std::string>> sdlKeysAt;  // --sdl-key-at <bild> alt+f: SDL-Taste einspeisen
    std::vector<int> keysAt;          // Prüfläufe: Esc in Bild n (Paare Bild, VK)
};

void usage() {
    std::fprintf(stderr,
                 "rentahero --cd <Ordner|.iso|.cue> [--cd …] [--common <Ordner>]\n"
                 "          [--loc <n>] [--scene <Name>] [--mask <n>]\n"
                 "          [--frames <n>] [--frame-ms <n>] [--dump <datei.ppm>] [--hidden] [--debug]\n"
                 "          [--exe <Rent-A-Hero.exe>] [--font <datei.ttf>] [--mouse <x> <y>] [--click <x> <y>] [--click-at <bild> <x> <y>] [--walk <x> <y>]\n"
                 "          [--items <id,id,…>] [--hint <HLP-Name, z. B. 04_006_A>]\n"
                 "          [--game <Schauplatz> <Szene> [<Herkunftsszene>] (Intro: --game 40 114)] [--subtitles]\n"
                 "          [--mute] [--music-vol <0-100>] [--sfx-vol <0-100>] [--speech-vol <0-100>]\n"
                 "          [--audio3d] [--audio-dump <datei.wav>]\n"
                 "          [--play] [--auto-load|--no-auto-load] [--save-on-close] [--save-dir <Ordner>] [--key-at <bild> <vk>]\n"
                 "          [--walkthrough <skript>] [--virtual-clock <ms>]\n"
                 "          [--load <spielstand.rah>] [--skip-intro] [--fix-walk-jump] [--fix-monastery-load] [--show-hotspots] [--fullscreen]\n"
                 "          [--timer-thread <main|original>]\n"
                 "          [--filter <original|smooth|sharp|fsr|xbr|xbrz|hq2x|hq4x|scalefx>] [--crt <off|lottes|geom>]\n"
                 "          [--deband] [--smooth-video] [--smooth-text] [--no-integer-scale] [--renderer <gl|sdl>] [--shot <fenster.bmp>] [--sdl-key-at <bild> <alt+f>]\n"
                 "Ohne Argumente: Startmenü (Datenquelle, Spielstände, Optionen; docs/LAUNCHER.md)\n");
}

bool parse(int argc, char** argv, Options& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto val = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        const char* v = nullptr;
        if (a == "--debug") {
            o.debug = true;
            continue;
        }
        if (a == "--hidden") {
            o.hidden = true;
            continue;
        }
        if (a == "--audio3d") {
            o.audio3d = true;
            continue;
        }
        if (a == "--mute") {
            o.mute = true;
            continue;
        }
        if (a == "--subtitles") {
            o.subtitles = true;
            continue;
        }
        if (a == "--play") {
            o.play = true;
            continue;
        }
        if (a == "--auto-load") {
            o.autoLoad = true;
            continue;
        }
        if (a == "--save-on-close") {
            o.saveOnClose = true;
            continue;
        }
        if (a == "--skip-intro") {
            o.skipIntro = true;
            continue;
        }
        if (a == "--fix-walk-jump") {
            o.fixWalkJump = true;
            continue;
        }
        if (a == "--fix-monastery-load") {
            o.fixMonasteryLoad = true;
            continue;
        }
        if (a == "--show-hotspots") {
            o.showHotspots = true;
            continue;
        }
        if (a == "--fullscreen") {
            o.fullscreen = true;
            continue;
        }
        if (a == "--smooth-video") {
            o.smoothVideo = true;
            continue;
        }
        if (a == "--smooth-text") {
            o.smoothText = true;
            continue;
        }
        if (a == "--deband") {
            o.deband = true;
            continue;
        }
        if (a == "--no-integer-scale") {
            o.noIntegerScale = true;
            continue;
        }
        if (a == "--no-auto-load") {  // entspricht AutoLoadGame=0
            o.autoLoad = false;
            continue;
        }
        if (!(v = val())) return false;
        if (a == "--cd") o.cd.emplace_back(v);
        else if (a == "--common") o.common = v;
        else if (a == "--loc") o.location = std::atoi(v);
        else if (a == "--scene") o.scene = v;
        else if (a == "--mask") o.loadMask = static_cast<unsigned>(std::strtoul(v, nullptr, 0));
        else if (a == "--frames") o.frames = std::atoi(v);
        else if (a == "--frame-ms") o.frameMs = std::atoi(v);
        else if (a == "--dump") o.dump = v;
        else if (a == "--font") o.font = v;
        else if (a == "--exe") o.exe = v;
        else if (a == "--hint") o.hint = v;
        else if (a == "--audio-dump") o.audioDump = v;
        else if (a == "--music-vol") o.musicVol = std::atoi(v);
        else if (a == "--sfx-vol") o.sfxVol = std::atoi(v);
        else if (a == "--speech-vol") o.speechVol = std::atoi(v);
        else if (a == "--save-dir") o.saveDir = v;
        else if (a == "--load") o.loadPath = v;
        else if (a == "--filter") o.filter = v;
        else if (a == "--crt") o.crt = v;
        else if (a == "--timer-thread") {
            const std::string m = v;
            if (m != "main" && m != "original") return false;
            o.timerThread = m == "original";
        }
        else if (a == "--renderer") o.renderer = v;
        else if (a == "--shot") o.shot = v;
        else if (a == "--sdl-key-at" && i + 1 < argc) o.sdlKeysAt.emplace_back(std::atoi(v), argv[++i]);
        else if (a == "--key-at" && i + 1 < argc) {
            o.keysAt.push_back(std::atoi(v));
            o.keysAt.push_back(static_cast<int>(std::strtol(argv[++i], nullptr, 0)));
        }
        else if (a == "--items") {
            for (const char* p = v; *p;) {
                char* end = nullptr;
                o.items.push_back(static_cast<int>(std::strtol(p, &end, 10)));
                if (end == p) return false;
                p = *end == ',' ? end + 1 : end;
            }
        }
        else if (a == "--game" && i + 1 < argc) {
            o.gameLoc = std::atoi(v);
            o.gameScene = std::atoi(argv[++i]);
            // optional: Herkunftsszene (viele Schauplätze stellen den Helden nur danach auf)
            if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') o.gamePrev = std::atoi(argv[++i]);
        }
        else if (a == "--click" && i + 1 < argc) {
            o.clickX = std::atoi(v);
            o.clickY = std::atoi(argv[++i]);
        }
        else if (a == "--click-at" && i + 2 < argc) {
            const int f = std::atoi(v);
            const int x = std::atoi(argv[++i]);
            o.clicksAt.push_back({f, x, std::atoi(argv[++i])});
        }
        else if (a == "--walkthrough") o.walkthrough = v;
        else if (a == "--virtual-clock") o.virtualClock = std::atoi(v);
        else if (a == "--walk" && i + 1 < argc) {
            o.walkX = std::atoi(v);
            o.walkY = std::atoi(argv[++i]);
        }
        else if (a == "--mouse" && i + 1 < argc) {
            o.mouseX = std::atoi(v);
            o.mouseY = std::atoi(argv[++i]);
        }
        else return false;
    }
    return !o.cd.empty();
}

// Szenenausschnitt `r` (Szenenkoordinaten) in den Bildschirmpuffer, Ziel y + 60
// (orig: Ausgabe des Vollbild-Renderers 0x0043E210, COMPOSITOR.md)
void present(const Surface565& s, const Rect& r, Surface565& screen) {
    for (int y = r.top; y < r.bottom; ++y) {
        const int sy = y + kSceneTop;
        if (y < 0 || y >= s.height || sy >= kScreenH) continue;
        for (int x = r.left; x < r.right; ++x) {
            if (x < 0 || x >= s.width || x >= kScreenW) continue;
            screen.row(sy)[x] = s.row(y)[x];
        }
    }
}

void writePpm(const Surface565& screen, const std::string& path) {
    const auto& px = screen.pixels;
    std::ofstream o(path, std::ios::binary);
    o << "P6\n" << kScreenW << " " << kScreenH << "\n255\n";
    for (auto p : px) {
        std::uint8_t c[3];
        unpack565To888(p, c[0], c[1], c[2]);
        o.write(reinterpret_cast<const char*>(c), 3);
    }
}

// Mauszeiger aus den Ressourcen der installierten EXE (MOUSE.md)
class Cursors {
public:
    ~Cursors() {
        for (auto* c : cursors_)
            if (c) SDL_DestroyCursor(c);
    }
    bool load(const std::string& exe) {
        auto f = readFile(exe);
        PeResources pe;
        if (!f || !pe.parse(std::move(*f))) return false;
        int n = 0;
        for (std::size_t t = 0; t < kGroup.size(); ++t) {
            if (!kGroup[t]) continue;
            auto c = loadCursor(pe, kGroup[t]);
            if (!c || c->width % 8) continue;
            // SDL: Daten 1 + Maske 1 = schwarz, 0/1 = weiß, 0/0 = durchsichtig, 1/0 = invertiert
            const std::size_t stride = static_cast<std::size_t>(c->width / 8);
            std::vector<Uint8> data(stride * static_cast<std::size_t>(c->height)), mask(data.size());
            for (int y = 0; y < c->height; ++y)
                for (int x = 0; x < c->width; ++x) {
                    const auto p = c->pixels[static_cast<std::size_t>(y * c->width + x)];
                    const auto i = static_cast<std::size_t>(y) * stride + static_cast<std::size_t>(x / 8);
                    const auto bit = static_cast<Uint8>(0x80 >> (x % 8));
                    if (p == MonoCursor::Black || p == MonoCursor::Invert) data[i] |= bit;
                    if (p == MonoCursor::Black || p == MonoCursor::White) mask[i] |= bit;
                }
            cursors_[t] = SDL_CreateCursor(data.data(), mask.data(), c->width, c->height, c->hotX, c->hotY);
            n += cursors_[t] != nullptr;
        }
        return n > 0;
    }
    // orig: Rent-A-Hero.exe 0x0043EA60 Renderer_GetCursor – unbekannt → 99
    int get() const { return current_; }
    // orig: Rent-A-Hero.exe 0x0043E960 Renderer_SetCursor – Typ 5 und unbekannte: keine Änderung
    void set(int type) {
        if (type < 0 || static_cast<std::size_t>(type) >= cursors_.size() || !cursors_[static_cast<std::size_t>(type)])
            return;
        SDL_SetCursor(cursors_[static_cast<std::size_t>(type)]);
        current_ = type;
    }

private:
    // Typ → RT_GROUP_CURSOR (Tabelle in MOUSE.md)
    static constexpr std::array<std::uint32_t, 12> kGroup = {0x95, 0x97, 0x98, 0x99, 0x9A, 0,
                                                             0x9B, 0x9C, 0x9D, 0x9E, 0x9F, 0x96};
    std::array<SDL_Cursor*, 12> cursors_{};
    int current_ = 99;
};

int run(int argc, char** argv) {
    Options opt;
    if (argc > 1 && !parse(argc, argv, opt)) {
        usage();
        return 2;
    }
    // Benutzer-Datenordner: launcher.ini (Startmenü, Bildfilter), Install, Spielstände
    std::string prefDir;
    if (char* pref = SDL_GetPrefPath(nullptr, "RentaHeroNativ")) {
        prefDir = pref;
        SDL_free(pref);
    }
    const std::filesystem::path iniFile = std::filesystem::path(prefDir) / "launcher.ini";
    LauncherSettings ls;
    loadLauncherSettings(iniFile, ls);
    const LauncherSettings iniSettings = ls;  // ohne Vorgaben der Kommandozeile
    if (argc > 1) {
        // Mit Argumenten: Bild-Einstellungen aus launcher.ini, Schalter haben Vorrang
        if (!opt.filter.empty()) ls.display.filter = opt.filter;
        if (!opt.crt.empty()) ls.display.crt = opt.crt;
        if (opt.deband) ls.display.deband = true;
        if (opt.smoothVideo) ls.display.smoothVideo = true;
        if (opt.smoothText) ls.display.smoothText = true;
        if (opt.noIntegerScale) ls.display.integerScale = false;
        ls.fullscreen = opt.fullscreen;
    }

    // Fenster und Ausgabe (OpenGL mit Bildfiltern, sonst SDL_Renderer; FILTERS.md)
    SDL_Window* win = nullptr;
    std::unique_ptr<Presenter> presenter;
    auto openWindow = [&](bool hidden) -> bool {
        if (!SDL_Init(SDL_INIT_VIDEO)) {
            std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
            return false;
        }
        const bool tryGl = opt.renderer != "sdl";
        SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (hidden ? SDL_WINDOW_HIDDEN : 0);
        if (tryGl) flags |= SDL_WINDOW_OPENGL;
        win = SDL_CreateWindow("Rent-A-Hero", kScreenW * 2, kScreenH * 2, flags);
        if (!win) {
            std::fprintf(stderr, "Fenster: %s\n", SDL_GetError());
            return false;
        }
        std::string log;
        presenter = Presenter::create(win, tryGl, &log);
        if (!presenter) {
            std::fprintf(stderr, "Ausgabe: %s\n", log.c_str());
            return false;
        }
        if (!log.empty()) std::fprintf(stderr, "%s – Darstellung ohne Bildfilter\n", log.c_str());
        if (opt.debug) std::fprintf(stderr, "[debug] Ausgabe: %s\n", presenter->info().c_str());
        if (const std::string e = applyDisplay(*presenter, ls.display); !e.empty())
            std::fprintf(stderr, "Bildfilter %s: %s\n", displayLabel(ls.display).c_str(), e.c_str());
        if (ls.fullscreen && !hidden) SDL_SetWindowFullscreen(win, true);
        uiCreate(win);
        presenter->imguiInit();
        return true;
    };
    auto closeWindow = [&] {
        if (presenter) {
            presenter->imguiShutdown();
            uiDestroy();
            presenter.reset();
        }
        if (win) SDL_DestroyWindow(win);
        win = nullptr;
    };
    if (argc <= 1) {
        // Start ohne Argumente: Startmenü im Spielfenster (Entscheidung Nutzer, LAUNCHER.md)
        if (!openWindow(false)) {
            SDL_Quit();
            return 1;
        }
        LauncherEnv env;
        env.defaultSaveDir = prefDir;
        env.iniFile = iniFile;
        env.installDir = std::filesystem::path(prefDir) / "Install";
#ifdef RAH_HAVE_UNSHIELD
        env.canExtract = true;
#endif
        const LaunchChoice c = runLauncher(win, *presenter, ls, env);
        if (c.kind == LaunchChoice::Quit) {
            closeWindow();
            SDL_Quit();
            return 0;
        }
        opt.cd = ls.sources;
        opt.common = c.common;
        opt.saveDir = ls.saveDir;
        opt.subtitles = ls.subtitles;
        opt.mute = ls.mute;
        opt.audio3d = ls.audio3d;
        opt.musicVol = ls.musicVol;
        opt.sfxVol = ls.sfxVol;
        opt.speechVol = ls.speechVol;
        opt.saveOnClose = ls.saveOnClose;
        opt.fullscreen = ls.fullscreen;
        opt.skipIntro = ls.skipIntro;
        opt.fixWalkJump = ls.fixWalkJump;
        opt.fixMonasteryLoad = ls.fixMonasteryLoad;
        opt.timerThread = ls.timerThread;
        opt.play = true;
        opt.autoLoad = false;  // die Wahl im Menü ersetzt AutoLoadGame
        if (c.kind != LaunchChoice::NewGame) opt.loadPath = c.savePath;
    }

    Vfs cd;
    for (const auto& p : opt.cd) {
        std::string err;
        if (!cd.mountPath(p, &err)) {
            std::fprintf(stderr, "Datenquelle %s: %s\n", p.c_str(), err.c_str());
            return 1;
        }
    }
    // Im Spiel ist Common Pflicht (Rodrigo, Musik, Inventar); ohne --common selbst aus
    // SETUP/DATA1.CAB in den Benutzer-Datenordner entpacken (Entscheidung Nutzer, DATAPATHS.md)
    if ((opt.gameLoc >= 0 || opt.play) && opt.common.empty()) {
#ifdef RAH_HAVE_UNSHIELD
        std::filesystem::path dest;
        if (char* pref = SDL_GetPrefPath(nullptr, "RentaHeroNativ")) {
            dest = std::filesystem::path(pref) / "Install";
            SDL_free(pref);
        }
        if (dest.empty()) {
            std::fprintf(stderr, "Benutzer-Datenordner nicht verfügbar: --common <Ordner> angeben\n");
            return 1;
        }
        if (!installComplete(dest)) {
            std::fprintf(stderr, "Entpacke Rent-A-Hero.exe und Common aus SETUP/DATA1.CAB nach %s …\n",
                         dest.string().c_str());
            std::string err;
            const bool ok = installFromCab(cd, dest, &err, [](int i, int n) {
                if (i % 13 == 0 || i == n) std::fprintf(stderr, "  %d/%d\n", i, n);
            });
            if (!ok) {
                std::fprintf(stderr, "Entpacken fehlgeschlagen: %s\n"
                                     "Alternativ den installierten Common-Ordner mit --common angeben.\n",
                             err.c_str());
                return 1;
            }
        }
        opt.common = (dest / "Common").string();
#else
        std::fprintf(stderr, "Fehlt: --common <Ordner>. Ohne den Common-Ordner gibt es weder Rodrigo noch\n"
                             "Musik und Inventar (Port ohne libunshield gebaut, kein Entpacken möglich).\n");
        return 1;
#endif
    }
    std::unique_ptr<DirFileSystem> common;
    if (!opt.common.empty()) {
        if (std::error_code ec; !std::filesystem::is_directory(opt.common, ec)) {
            std::fprintf(stderr, "Common-Ordner %s nicht gefunden\n", opt.common.c_str());
            return 1;
        }
        common = std::make_unique<DirFileSystem>(opt.common);
    }
    DataPaths paths(&cd, common.get());
    paths.setLocation(opt.location);

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    EngineGlobals g;
    g.debug = opt.debug;
    g.fixWalkJump = opt.fixWalkJump;
    g.fixMonasteryLoad = opt.fixMonasteryLoad;
    // timeGetTime(): Millisekunden als 32-Bit-Zahl (läuft wie das Original nach ~49 Tagen über)
    g.now = [] { return static_cast<std::uint32_t>(SDL_GetTicks()); };
    // Port-Prüfmodus: vorgespulte Uhr (Spielzeit läuft je Bild um --virtual-clock ms weiter);
    // der Ton wird dann im Gleichschritt gemischt statt vom Audiogerät abgerufen
    std::uint32_t virtualNow = 1000;
    if (opt.virtualClock > 0) g.now = [&virtualNow] { return virtualNow; };

    g.openVideo = [&g](const FoundFile& f, std::string* err) -> std::unique_ptr<VideoDecoder> {
        auto data = f.read();
        if (!data) return nullptr;
        return openFfmpegVideo(std::move(*data), err, &g.smoothVideo);
    };
    // CArea_DrawText: Arial 15, fett, kursiv (MOUSE.md)
    Font areaFont;
    {
        const std::string file = opt.font.empty() ? Font::findSystemFont(true, true) : opt.font;
        std::string err;
        if (file.empty() || !areaFont.open(file, 15, &err))
            std::fprintf(stderr, "Schrift %s: %s – Bereichstexte aus\n", file.c_str(),
                         file.empty() ? "nicht gefunden" : err.c_str());
        else
            g.drawAreaText = [&areaFont](Surface565& s, const Area& a, int x, int y) { drawAreaText(areaFont, s, a, x, y); };
    }

    // Statustext des Renderers: Arial 12 normal (RENDERER.md)
    Font statusFont;
    {
        const std::string file = Font::findSystemFont(false, false);
        std::string err;
        if (file.empty() || !statusFont.open(file, 12, &err))
            std::fprintf(stderr, "Schrift %s: %s – Statustext aus\n", file.c_str(),
                         file.empty() ? "nicht gefunden" : err.c_str());
    }

    Surface565 surf(640, 420);  // Renderer+0x18: 0x0043DDE0/0x0043DDE8 (Höhe 0x1A4, Breite 0x280, SYSTEMMEMORY)
    Surface565 screen(kScreenW, kScreenH);
    g.screen = &screen;
    // Hilfetext: Arial 15 normal (0x00440F70)
    Font helpFont;
    if (const std::string file = Font::findSystemFont(false, false); !file.empty()) helpFont.open(file, 15);
    g.drawHelpText = [&helpFont](Surface565& s, const Rect& r, const std::string& t) {
        if (helpFont.isOpen()) drawTextWordBreak(helpFont, s, r, t, 0xFFFF);
    };
    // Renderer-Slot 0 (Szenenrechteck → Bildschirm) und Statustext (0x0043E600) direkt auf den Bildschirm
    g.outputSceneRect = [&](const Rect& r) { present(surf, r, screen); };
    StatusTextTracker statusTracker;  // zeichnet wie das Original, merkt sich die Pixel (Option --smooth-text)
    g.drawStatusText = [&](const Rect& r, const std::string& t) {
        if (statusFont.isOpen()) statusTracker.draw(statusFont, screen, r, t);
    };
    // Ton: DirectSound (Primärpuffer 22 050 Hz, 16 Bit, Stereo) → Mischer → SDL-Audiostrom
    struct AudioSink {
        Mixer mixer;
        bool record = false;
        std::vector<std::int16_t> recorded;  // nur im Audio-Thread beschrieben
    } sink;
    Mixer& mixer = sink.mixer;
    sink.record = !opt.audioDump.empty();
    SDL_AudioStream* audioOut = nullptr;
    if (!opt.mute && opt.virtualClock <= 0 && SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, Mixer::kRate};
        audioOut = SDL_OpenAudioDeviceStream(
            SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
            [](void* user, SDL_AudioStream* st, int additional, int) {
                if (additional <= 0) return;
                std::vector<std::int16_t> buf(static_cast<std::size_t>(additional / 2 + 2));
                const int pairs = additional / 4;
                auto* k = static_cast<AudioSink*>(user);
                k->mixer.mix(buf.data(), pairs);
                if (k->record) k->recorded.insert(k->recorded.end(), buf.begin(), buf.begin() + pairs * 2);
                SDL_PutAudioStreamData(st, buf.data(), pairs * 4);
            },
            &sink);
        if (audioOut) SDL_ResumeAudioStreamDevice(audioOut);
        else std::fprintf(stderr, "Ton: %s – stumm\n", SDL_GetError());
    }
    g.musicVolume = opt.musicVol;
    g.sfxVolume = opt.sfxVol;
    g.speechVolume = opt.speechVol;
    // CSzene+0x5C4 = g_Audio; ohne Ausgabegerät kein Manager (Sprache dann über den Timer-Weg)
    std::unique_ptr<AudioManager> audio;
    if (audioOut || (opt.virtualClock > 0 && !opt.mute)) {
        audio = std::make_unique<AudioManager>(g, &mixer, opt.audio3d);
        audio->setMusicVolume(opt.musicVol);
        audio->setSfxVolume(opt.sfxVol);
        audio->setSpeechVolume(opt.speechVol);
        g.audio = audio.get();
    }
    Scene scene(paths, g, surf);
    const bool game = opt.gameLoc >= 0 || opt.play;
    g.subtitles = opt.subtitles;
    GameContext ctx(g, paths, scene);
    scene.setLocationNumber(opt.location);
    if (!game && (!scene.load(opt.scene, opt.loadMask) || !scene.background())) {
        std::fprintf(stderr, "Szene %s nicht geladen\n", opt.scene.c_str());
        SDL_Quit();
        return 1;
    }
    // Betrachter: alles sichtbar, Animationen in Schleife (Modus 13)
    if (!game) scene.background()->enable();
    if (auto* a = dynamic_cast<AnimLayer*>(scene.background())) a->start(13);
    int anims = 0;
    for (int i = 0; scene.layer(i); ++i) {
        scene.layer(i)->enable();
        if (auto* a = dynamic_cast<AnimLayer*>(scene.layer(i))) {
            a->start(13);
            ++anims;
        }
    }
    // Betrachter: jeder Bereich bekommt Ereignis-ID = Platz + 1; ausgelöste Ereignisse ausgeben
    int areas = 0;
    for (; !game && areas < Scene::kMaxAreas && scene.area(areas); ++areas) scene.area(areas)->setEvent(areas + 1);
    if (!game) g.eventProc = [&scene](Event& e, int type) {
        const Area* a = e.param >= 1 && e.param <= Scene::kMaxAreas ? scene.area(e.param - 1) : nullptr;
        std::fprintf(stderr, "Ereignis %d Typ 0x%02X %s %s\n", e.param.load(), type, a ? a->name.c_str() : "",
                     a ? a->text.c_str() : "");
    };
    if (!game) {
        scene.sceneEvent().setHandler(1000);
        scene.sceneEvent().enabled = true;
    }
    if (!game) std::fprintf(stderr, "LOC%02d/%s: %d animierte Ebenen, %d nicht unterstützt, %d Bereiche\n",
                 opt.location, opt.scene.c_str(), anims, scene.unsupportedLayers(), areas);
    for (int i = 0; !game && i < 2; ++i)
        if (const Actor* a = scene.actor(i))
            std::fprintf(stderr, "Figur %d: %s Typ %d Fuß (%d, %d) Z %.0f Zoom %.1f Richtung %d Kopf %s\n", i,
                         a->name.c_str(), a->type, a->footX, a->footY, a->z, a->zoom, a->dir, a->head ? "ja" : "nein");

    Cursors cursors;
    {
        std::string exe = opt.exe;
        if (exe.empty() && !opt.common.empty()) exe = (std::filesystem::path(opt.common) / ".." / "Rent-A-Hero.exe").string();
        if (exe.empty() || !cursors.load(exe)) std::fprintf(stderr, "Zeiger: %s nicht lesbar – Systemzeiger\n", exe.c_str());
    }
    auto mouseMove = [&](int x, int y) {
        // CSzene_MouseMove Schritt 3: neu ≠ alt → Renderer_SetCursor
        const int c = ctx.curScene().onMouseMove(x, y);
        if (c != cursors.get()) cursors.set(c);
    };

    if (!win && !openWindow(opt.hidden)) {
        SDL_Quit();
        return 1;
    }
    // Alt-Tasten und Bild-Overlay (FILTERS.md); Änderungen landen in launcher.ini
    GameOverlay overlay(win, *presenter, ls, argc > 1 ? iniSettings : ls, iniFile);
    // Hotspots für Tab (HOTSPOTS.md): die Szene im 4×4-Raster mit derselben Trefferprüfung wie ein
    // Klick abtasten (CSzene_HitTest 0x0044C3C0) – zeigt also genau, was anklickbar ist
    overlay.forceHotspots(opt.showHotspots);
    overlay.setHotspotSource([&]() {
        std::vector<HotspotView> out;
        if (g.gameMenuOpen || (game && !ctx.current)) return out;
        Scene& cs = ctx.curScene();
        const Area* skip[2] = {nullptr, nullptr};
        for (int i = 0; i < 2; ++i)
            if (Actor* a = cs.actor(i)) skip[i] = a->area;  // Figuren selbst nicht markieren
        std::map<const Area*, std::size_t> index;
        for (int y = 0; y < 360; y += 4) {
            const Area* run = nullptr;
            int runX = 0;
            const auto flush = [&](int xEnd) {
                if (!run) return;
                auto [it, fresh] = index.try_emplace(run, out.size());
                if (fresh) out.push_back({cp1252ToUtf8(run->text), {}});
                out[it->second].cells.push_back(
                    {static_cast<float>(runX), static_cast<float>(y + 60), static_cast<float>(xEnd - runX), 4.0f});
            };
            for (int x = 0; x <= 640; x += 4) {
                const Area* a = x < 640 ? cs.hitTest(x + 2, y + 2) : nullptr;
                if (a == skip[0] || a == skip[1]) a = nullptr;
                if (a != run) {
                    flush(x);
                    run = a;
                    runX = x;
                }
            }
        }
        return out;
    });

    // WinMain: 0x004410C0(…), 0x00441110("HelpIcon.tcc"), CSzene+0x9F8 = Hilfe
    HelpOverlay help(g);
    help.setup(&scene, [&help, &opt, &ctx] {
        // CGame_ShowHint 0x00440C40 des aktuellen Schauplatzes; Betrachter ohne Spiel: --hint
        if (ctx.current) ctx.current->showHint();
        else if (!opt.hint.empty()) help.show(opt.hint);
    }, true);
    {
        const std::string icon = "HelpIcon.tcc";
        help.load(&icon);
    }
    scene.setHelp(&help);
    ctx.help = &help;
    // Zeichenketten der EXE (Dialogtexte; keine Originaltexte im Quelltext)
    PeResources exePe;
    {
        std::string exe = opt.exe;
        if (exe.empty() && !opt.common.empty()) exe = (std::filesystem::path(opt.common) / ".." / "Rent-A-Hero.exe").string();
        if (auto f = exe.empty() ? std::nullopt : readFile(exe); !f || !exePe.parse(std::move(*f)))
            if (game) std::fprintf(stderr, "EXE %s nicht lesbar – Dialoge ohne Text\n", exe.c_str());
    }
    ctx.exeString = [&exePe](std::uint32_t va) { return exePe.stringAt(va).value_or(std::string()); };
    // Spielstandordner: --save-dir, sonst Benutzer-Datenordner (Entscheidung Nutzer, MENU.md)
    if (game) {
        std::string dir = opt.saveDir;
        if (dir.empty()) {
            if (char* pref = SDL_GetPrefPath(nullptr, "RentaHeroNativ")) {
                dir = pref;
                SDL_free(pref);
            }
        }
        if (!dir.empty() && dir.back() != '/' && dir.back() != '\\') dir += '/';
        // eigener Ordner wie SDL_GetPrefPath anlegen, sonst schlägt Speichern still fehl
        if (!dir.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(std::filesystem::path(dir), ec);
            if (ec) {
                std::fprintf(stderr, "Spielstandordner %s: %s\n", dir.c_str(), ec.message().c_str());
                overlay.toast("Spielstandordner nicht verfügbar: " + dir, 8000);
            }
        }
        ctx.save.dir_ = dir;
        dbg(g, "Spielstände: %s", dir.c_str());
    }
    // Menü-Szene und -Klasse (WinMain → 0x00403520) auf derselben Oberfläche, Ordner GAME/MENU/
    DataPaths menuPaths(&cd, common.get());
    menuPaths.setLocation(0);
    std::unique_ptr<Scene> menuScene;
    if (game) {
        menuScene = std::make_unique<Scene>(menuPaths, g, surf);
        createGameMenu(ctx, *menuScene);
    }
    if (opt.play) {
        // WinMain: Auftrag 3 (Neues Spiel), mit AutoLoadGame und SaveGameExit.rah Auftrag 1
        ctx.save.request = 3;
        ctx.save.skipIntro = opt.skipIntro;
        if (!opt.loadPath.empty()) {
            ctx.save.path = opt.loadPath;
            ctx.save.request = 1;
        } else if (opt.autoLoad) {
            ctx.save.path = ctx.save.dir_ + "SaveGameExit.rah";
            if (std::error_code ec; std::filesystem::exists(ctx.save.path, ec)) ctx.save.request = 1;
        }
    } else if (game) {
        // Prüfstart: RequestLocation, Ausführung im ersten Game_Idle
        // (Start darf warten: Nachrichtenschleife muss dafür schon stehen)
        requestLocation(ctx.request, opt.gameLoc, opt.gameScene, opt.gamePrev, false);
    }
    if (!opt.hint.empty()) help.iconOn();
    if (!opt.items.empty() && scene.inventory()) {
        scene.setBarShown(true);  // Game_SwitchLocation: +0x5BC = g_CurGame
        for (int id : opt.items)
            if (!scene.inventory()->add(id)) std::fprintf(stderr, "Gegenstand %d nicht geladen\n", id);
        scene.inventory()->setDescribe(0, [](int id) { std::fprintf(stderr, "Beschreibung %d\n", id); });
    }
    // WinMain 0x00401E00: PeekMessage → verteilen, sonst Game_Idle. Beide sind über
    // GameContext re-entrant aufrufbar (CGame_Wait, SCRIPTING.md).
    bool quit = false;
    int frame = 0;
    // PostMessage(WM_COMMAND): Warteschlange vor den Plattform-Ereignissen
    std::deque<int> commands;
    g.postCommand = [&commands](int id) { commands.push_back(id); };
    ctx.postQuit = [&quit] { quit = true; };  // PostQuitMessage(0)
    // quit: es werden keine Ereignisse mehr abgeholt, der Tastenzustand bliebe stehen
    ctx.leftButtonDown = [&quit] { return !quit && (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0; };
    Surface565 shown(kScreenW, kScreenH);
    auto setFrame = [&] {
        const bool crisp = overlay.smoothText() && statusTracker.visible(screen);
        if (crisp) {  // Port-Option: Text erst nach dem Vergrößern zeichnen
            shown.pixels = screen.pixels;
            statusTracker.erase(shown);
        }
        overlay.setStatusText(crisp ? &statusTracker : nullptr);
        presenter->setFrame((crisp ? shown : screen).pixels.data(), kScreenW, kScreenH);
    };
    auto showScreen = [&] {
        // Prüfläufe mit vorgespulter Uhr und verstecktem Fenster: niemand sieht das Bild, die
        // Übergabe an die Grafikkarte bremst nur (`shot`/--dump lesen `screen`, --shot stellt selbst dar)
        if (opt.hidden && opt.virtualClock > 0) return;
        setFrame();
        overlay.present();
    };
    // MessageBoxA(hWnd, text, titel, MB_YESNO) als System-Dialog (Entscheidung Nutzer)
    ctx.askYesNo = [&](const std::string& text, const std::string& title) {
        const std::string t = cp1252ToUtf8(text), c = cp1252ToUtf8(title);
        const SDL_MessageBoxButtonData buttons[] = {
            {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 6, "Ja"},
            {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 7, "Nein"},
        };
        const SDL_MessageBoxData box{SDL_MESSAGEBOX_INFORMATION, win, c.c_str(), t.c_str(), 2, buttons, nullptr};
        int id = 7;
        if (opt.hidden) {
            std::fprintf(stderr, "Abfrage: %s → Ja (kopflos)\n", t.c_str());
            return true;
        }
        if (!SDL_ShowMessageBox(&box, &id)) std::fprintf(stderr, "Dialog: %s\n", SDL_GetError());
        return id == 6;  // IDYES
    };
    // Port: Lade-/Speicherfehler als Einblendung; vor dem Beenden als Dialog, sonst sähe man sie nie
    ctx.showError = [&](const std::string& text, bool quitting) {
        if (quitting && !opt.hidden) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Rent-A-Hero", text.c_str(), win);
        else overlay.toast(text, 8000);
    };
    // DialogBoxParamA(IDD_FILENAME): modal, das Spiel steht (kein Game_Idle). Port: Eingabefeld im
    // Spielbild an der Dialogposition (Client + (links − 2, oben + 0x36))
    ctx.editName = [&](const Rect& slot, std::string& text) {
        if (opt.hidden) {
            std::fprintf(stderr, "Namenseingabe: \"%s\" übernommen (kopflos)\n", text.c_str());
            return true;
        }
        const Surface565 backup = screen;
        // IDD_FILENAME: 151×12 Dialogeinheiten, Arial 10, nur das Textfeld 0x3FF (ES_CENTER,
        // WS_EX_CLIENTEDGE); unter Wine bei 96 dpi 302×23 Pixel (MENU.md)
        const Rect box{slot.left - 2, slot.top + 0x36, slot.left - 2 + 302, slot.top + 0x36 + 23};
        std::string edit = text;
        bool done = false, ok = false;
        // Der Dialog gibt dem Feld den Fokus und markiert den ganzen Text: die erste Taste ersetzt ihn
        bool selected = !edit.empty();
        const auto fill = [&](int l, int t, int r, int b, std::uint16_t c) {
            for (int y = std::max(0, t); y < std::min(kScreenH, b); ++y)
                for (int x = std::max(0, l); x < std::min(kScreenW, r); ++x) screen.row(y)[x] = c;
        };
        SDL_StartTextInput(win);
        while (!done) {
            screen = backup;
            // vertiefter 3D-Rand (2 Pixel), weißes Feld
            fill(box.left, box.top, box.right, box.bottom, 0xFFFF);
            fill(box.left, box.top, box.right - 1, box.top + 1, 0x8410);
            fill(box.left, box.top, box.left + 1, box.bottom - 1, 0x8410);
            fill(box.left + 1, box.top + 1, box.right - 2, box.top + 2, 0x0000);
            fill(box.left + 1, box.top + 1, box.left + 2, box.bottom - 2, 0x0000);
            if (helpFont.isOpen()) {
                const int w = helpFont.textWidth(edit), x = (box.left + box.right - w) / 2, y = box.top + 3;
                if (selected) fill(x, y, x + w, y + helpFont.cellHeight(), 0x0010);  // Auswahl: dunkelblau
                helpFont.textOut(screen, x, y + helpFont.ascent(), edit, TextAlign::Left, selected ? 0xFFFF : 0x0000);
                if (!selected) fill(x + w, y, x + w + 1, y + helpFont.cellHeight(), 0x0000);  // Schreibmarke
            }
            showScreen();
            SDL_Event ev;
            if (!SDL_WaitEvent(&ev)) break;
            if (ev.type == SDL_EVENT_QUIT) {
                quit = true;
                break;
            }
            if (ev.type == SDL_EVENT_TEXT_INPUT) {
                if (selected) edit.clear();
                selected = false;
                for (char c : utf8ToCp1252(ev.text.text))
                    if (edit.size() < 29) edit.push_back(c);  // cchMax 30
            } else if (ev.type == SDL_EVENT_KEY_DOWN) {
                if (selected && (ev.key.key == SDLK_BACKSPACE || ev.key.key == SDLK_DELETE)) edit.clear(), selected = false;
                else if (ev.key.key == SDLK_BACKSPACE && !edit.empty()) edit.pop_back();
                else if (ev.key.key == SDLK_LEFT || ev.key.key == SDLK_RIGHT || ev.key.key == SDLK_HOME || ev.key.key == SDLK_END) selected = false;
                else if (ev.key.key == SDLK_RETURN || ev.key.key == SDLK_KP_ENTER) done = ok = true;
                else if (ev.key.key == SDLK_ESCAPE) done = true;
            }
        }
        SDL_StopTextInput(win);
        screen = backup;
        showScreen();
        if (ok) text = edit;
        return ok;
    };
    // Durchspiel-Treiber (Port-Prüfwerkzeug, docs/WALKTHROUGH.md)
    std::unique_ptr<Walkthrough> walker;
    int walkRc = 0;
    if (!opt.walkthrough.empty()) {
        walker = std::make_unique<Walkthrough>();
        std::string err;
        if (!walker->load(opt.walkthrough, &err)) {
            std::fprintf(stderr, "Durchspiel-Skript: %s\n", err.c_str());
            walker.reset();  // regulär abbauen: der Ton läuft schon
            walkRc = 2;
            quit = true;
        } else {
            walker->mouseMove = mouseMove;
            ctx.onSpeech = [&](std::string_view name, bool found) { walker->onSpeech(name, found); };
            walker->shot = [&](const std::string& path) { writePpm(screen, path); };
        }
    }
    int pumpDepth = 0;
    std::unique_ptr<TimerThread> timers;  // nur mit timer_thread = original
    // Klicks/Bewegungen neben dem Bild (schwarze Ränder) auf den Rand legen: Im Original endet der
    // Zeiger im Vollbild dort; negative Koordinaten kommen nie an
    auto toFrame = [&](float& x, float& y) {
        presenter->windowToFrame(x, y, &x, &y);
        x = std::clamp(x, 0.0f, static_cast<float>(kScreenW - 1));
        y = std::clamp(y, 0.0f, static_cast<float>(kScreenH - 1));
    };
    ctx.pumpMessage = [&]() -> int {
        if (quit) return GameContext::kQuit;
        ++pumpDepth;  // > 1: Wartestelle innerhalb einer Nachrichtenbehandlung (z. B. Klick)
        const struct Leave {
            int& d;
            ~Leave() { --d; }
        } leave{pumpDepth};
        if (walker && walker->takeInput(ctx)) return GameContext::kMessage;
        if (!commands.empty()) {
            ctx.lastCommand = commands.front();
            commands.pop_front();
            return GameContext::kCommand;
        }
        SDL_Event ev;
        if (!SDL_PollEvent(&ev)) return GameContext::kNoMessage;
        // Port: Alt-Tasten und Bild-Overlay (FILTERS.md); das Original sieht davon nur WM_SYSKEYDOWN
        // bzw. Mausnachrichten, die es nicht auswertet
        if (overlay.handleEvent(ev)) return GameContext::kMessage;
        if (ev.type == SDL_EVENT_QUIT && game && opt.saveOnClose && ctx.save.request == 0) {
            // Port-Option --save-on-close: wie GameMenu „Beenden“ (Auftrag 4, Save_Process am Ende
            // von Game_Idle). Nur außerhalb von Wartestellen (wie GameMenu_Open, Tiefe 0) und mit
            // aktivem Held (0x0047D694); sonst normales Beenden.
            const bool inWait = g.idleDepth > 0;
            if (g.gameMenuOpen) {
                // Menü offen: canSave stammt von GameMenu_Open; Menü schließen wie dessen „Beenden“
                ctx.save.request = 4;
                commands.push_back(40092);
                return GameContext::kNoMessage;
            }
            Actor* h = ctx.current ? ctx.current->hero() : nullptr;
            if (!inWait && h && h->active) {
                ctx.save.canSave = true;
                ctx.save.request = 4;
                return GameContext::kNoMessage;
            }
        }
        if (ev.type == SDL_EVENT_QUIT || (!game && ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE)) {
            quit = true;
            return GameContext::kQuit;
        }
        Scene& cs = ctx.curScene();
        if (game && ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
            const SDL_Keycode k = ev.key.key;
            const int fn = k >= SDLK_F1 && k <= SDLK_F12 ? static_cast<int>(k - SDLK_F1) : -1;
            // Nur WinMain übersetzt Kürzel (einziger Aufruf 0x004021F7); CGame_Wait 0x0043F780 und das
            // Regler-Ziehen verteilen nur → dort gewöhnliches WM_KEYDOWN, das die Wartestelle nicht beendet
            if ((ev.key.mod & SDL_KMOD_CTRL) && fn >= 0 && g.idleDepth == 0 && pumpDepth == 1) {
                // Accelerator-Tabelle 110 (CONTROLS.md). TranslateAcceleratorA (WinMain 0x00401E00) ruft die
                // Fensterprozedur mit WM_COMMAND sofort auf und unterdrückt WM_KEYDOWN: Tastendruck und
                // Befehl sind eine Nachricht (zählt so auch in den 3 Nachrichten je Warteplatz)
                static constexpr int kAccel[12] = {40093, 40094, 40087, 40088, 40082, 40081,
                                                   40083, 40084, 40085, 40086, 40090, 40091};
                ctx.lastCommand = kAccel[fn];
                return GameContext::kCommand;
            } else if (k == SDLK_ESCAPE) {
                cs.onKeyDown(0x1B);  // WM_KEYDOWN → 0x0044CE50
            } else if (fn >= 0) {
                cs.onKeyDown(0x70 + fn);
            }
            return GameContext::kMessage;
        }
        // WndProc 0x00402350 (Disassembly 0x004025A7–0x00402632): nur WM_LBUTTONDOWN (0x201),
        // WM_LBUTTONDBLCLK (0x203), WM_RBUTTONDOWN (0x204) und WM_RBUTTONDBLCLK (0x206) gehen an
        // OnMouseButton 0x00402670; Loslassen (0x202, 0x205) geht an DefWindowProc (EVENTS.md).
        // Windows meldet den zweiten Druck eines Doppelklicks als DBLCLK, den dritten wieder als
        // DOWN usw. – SDL zählt die Klicks mit (clicks gerade = DBLCLK).
        const bool down = ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        if (down && (ev.button.button == SDL_BUTTON_LEFT || ev.button.button == SDL_BUTTON_RIGHT)) {
            toFrame(ev.button.x, ev.button.y);
            Actor* hero = cs.actor(0);
            if (ev.button.button == SDL_BUTTON_LEFT && ev.button.clicks % 2 == 0 && hero) {
                hero->setRun();  // WM_LBUTTONDBLCLK: CActor_SetRun, kein Klick
                dbg(g, "Doppelklick: Held rennt");
                return GameContext::kMessage;
            }
            if (hero) hero->clearRun();  // 0x00435330
            cs.onClick(static_cast<int>(ev.button.x), static_cast<int>(ev.button.y));
        }
        // WM_MOUSEMOVE → OnMouseMove 0x00402790 → CSzene_MouseMove (MOUSE.md); Zeiger folgen
        if (ev.type == SDL_EVENT_MOUSE_MOTION) {
            toFrame(ev.motion.x, ev.motion.y);
            mouseMove(static_cast<int>(ev.motion.x), static_cast<int>(ev.motion.y));
        }
        return GameContext::kMessage;
    };
    // Game_Idle 0x004030C0 (ein Bild); 0x0047D754 = Verschachtelungstiefe
    ctx.idle = [&]() {
        ++g.idleDepth;
        g.smoothVideo = overlay.smoothVideo();  // Alt+V wirkt ab dem nächsten Videobild
        // g_CurScene (bei offenem Menü die Menü-Szene)
        Scene& cs = ctx.curScene();
        if (frame == 1 && opt.mouseX >= 0) mouseMove(opt.mouseX, opt.mouseY);
        if (frame == 2 && opt.clickX >= 0) cs.onClick(opt.clickX, opt.clickY);
        for (auto& c : opt.clicksAt)
            if (frame == c.frame && !c.done) {
                c.done = true;
                ctx.curScene().onClick(c.x, c.y);
            }
        for (std::size_t k = 0; k + 1 < opt.keysAt.size(); k += 2)
            if (frame == opt.keysAt[k]) {
                const int vk = opt.keysAt[k + 1];
                if (vk >= 40000) commands.push_back(vk);  // Befehls-ID direkt (Ctrl-Kürzel)
                else ctx.curScene().onKeyDown(vk);
                opt.keysAt[k] = -1;
            }
        for (const auto& [f, name] : opt.sdlKeysAt)
            if (frame == f) {
                // Prüfung des Overlays: Tastendruck über die SDL-Ereignisschlange (wie echt)
                SDL_Event kev{};
                if (name.rfind("click:", 0) == 0) {
                    // Linksklick an Fensterkoordinaten (Punkte) – prüft die Umrechnung ins Spielbild
                    kev.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
                    kev.button.windowID = SDL_GetWindowID(win);
                    kev.button.button = SDL_BUTTON_LEFT;
                    kev.button.down = true;
                    kev.button.clicks = 1;
                    std::sscanf(name.c_str() + 6, "%f,%f", &kev.button.x, &kev.button.y);
                    SDL_PushEvent(&kev);
                    continue;
                }
                std::string k = name;
                const bool up = k.rfind("up:", 0) == 0;  // up:tab – Taste loslassen
                if (up) k = k.substr(3);
                kev.type = up ? SDL_EVENT_KEY_UP : SDL_EVENT_KEY_DOWN;
                kev.key.windowID = SDL_GetWindowID(win);
                kev.key.down = !up;
                for (const char* mod : {"alt+", "shift+", "ctrl+"})
                    if (k.rfind(mod, 0) == 0) {
                        kev.key.mod |= mod[0] == 'a' ? SDL_KMOD_LALT : mod[0] == 's' ? SDL_KMOD_LSHIFT : SDL_KMOD_LCTRL;
                        k = k.substr(std::strlen(mod));
                    }
                kev.key.key = SDL_GetKeyFromName(k.c_str());
                SDL_PushEvent(&kev);
            }
        if (frame == 2 && opt.walkX >= 0 && cs.actor(0)) cs.actor(0)->walkTo(opt.walkX, opt.walkY, 0, -1);
        if (!timers) pollTimers(g);  // Port: Timer im Hauptthread je Schleifendurchlauf (TIMING.md)
        // Game_Idle: CSzene_Update mit g_CurGame ≠ 0
        cs.update(true);
        // Compose, Inventarleiste (0x00441C30, nicht bei offenem Menü), Ausgabe, dann Statustext (0x0043E830)
        if (cs.compose(false)) {
            if (auto r = cs.output().first()) present(surf, *r, screen);
            cs.clearOutput();
        }
        if (!g.gameMenuOpen && scene.inventory() && scene.inventory()->draw()) {
            present(surf, scene.inventory()->takeOutputRect(), screen);
            rendererRedrawStatusText(g);
        }
        // Statustext und Löschen schreiben auch außerhalb davon in den Bildschirm
        showScreen();
        cs.dispatchEvents();
        // Schritt 6: CGame_Tick (0x00440B80), nicht bei offenem Spielmenü
        if (game && !g.gameMenuOpen && ctx.current) ctx.current->tick();
        if (game) {
            const int before = ctx.current ? ctx.current->location() * 1000 + ctx.current->sceneNumber() : -1;
            // Schritt 7. Port: nicht bei offenem Menü (g_CurGame wäre die Menüklasse; im Original
            // entsteht dabei kein Wechselauftrag, weil die Spielszene keine Ereignisse verteilt)
            if (!g.gameMenuOpen) processLocationChange(ctx);
            const int after = ctx.current ? ctx.current->location() * 1000 + ctx.current->sceneNumber() : -1;
            saveProcess(ctx);  // Save_Process 0x004045C0 am Ende von Game_Idle
            const int loaded = ctx.current ? ctx.current->location() * 1000 + ctx.current->sceneNumber() : -1;
            if (ctx.current && (before != after || after != loaded))
                std::fprintf(stderr, "Schauplatz %d / Szene %d\n", ctx.current->location(), ctx.current->sceneNumber());
            if (!ctx.current && frame == 0 && !opt.play)
                std::fprintf(stderr, "Schauplatz %d/%d nicht verfügbar\n", opt.gameLoc, opt.gameScene);
        }
        if (walker) {
            const auto st = walker->onIdle(ctx);
            if (st != Walkthrough::Status::Running) {
                walkRc = st == Walkthrough::Status::Done ? 0 : 3;
                quit = true;
            }
        }
        if (opt.virtualClock > 0) {
            // Ton im Gleichschritt mit der Spielzeit mischen (22050 Hz, Rest mitführen)
            static std::uint64_t mixed = 0;
            virtualNow += static_cast<std::uint32_t>(opt.virtualClock);
            const std::uint64_t due = std::uint64_t{virtualNow} * Mixer::kRate / 1000;
            if (mixed == 0) mixed = due;
            if (due > mixed && audio) {
                std::vector<std::int16_t> buf(static_cast<std::size_t>(due - mixed) * 2);
                mixer.mix(buf.data(), static_cast<int>(due - mixed));
            }
            mixed = due;
        } else if (opt.frameMs > 0) {
            SDL_Delay(static_cast<Uint32>(opt.frameMs));
        }
        ++frame;
        if (opt.frames >= 0 && frame >= opt.frames) quit = true;  // Port: Bildbegrenzung (Prüfläufe)
        --g.idleDepth;
    };
    if (opt.timerThread) {
        if (opt.virtualClock > 0) std::fprintf(stderr, "--timer-thread original wirkt nicht mit --virtual-clock\n");
        else timers = std::make_unique<TimerThread>(g);
    }
    while (!quit) {
        const int m = ctx.pumpMessage();
        if (m == GameContext::kNoMessage) ctx.idle();
        else if (m == GameContext::kCommand) onCommand(ctx, ctx.lastCommand);  // WndProc → 0x00402870
        ctx.releaseRetired();
    }
    if (!opt.dump.empty()) writePpm(screen, opt.dump);
    if (!opt.shot.empty()) {
        // Fensterbild mit Bildfilter (Prüfung der Darstellung, FILTERS.md)
        setFrame();
        SDL_Surface* grab = nullptr;
        overlay.present();  // legt die Lage des Bildes im Fenster fest (für Text und Hotspots darüber)
        overlay.present(&grab);
        if (grab) {
            SDL_SaveBMP(grab, opt.shot.c_str());
            SDL_DestroySurface(grab);
        }
    }
    timers.reset();
    ctx.pumpMessage = nullptr;  // kein Verteilen mehr beim Abbau
    ctx.idle = nullptr;
    ctx.current.reset();  // vor Hilfe und Szene abbauen (CGame_dtor greift auf beide zu)
    ctx.retired.clear();
    ctx.menu.reset();  // WinMain: g_MenuGame, dann g_MenuScene
    menuScene.reset();
    ctx.music.reset();
    scene.reset();  // Figuren mit ihren Schrittgeräuschen vor dem Mischer abbauen
    if (audioOut) SDL_DestroyAudioStream(audioOut);  // vor dem Mischer
    audioOut = nullptr;
    if (sink.record) {
        std::ofstream o(opt.audioDump, std::ios::binary);
        auto u32 = [&](std::uint32_t v) { o.write(reinterpret_cast<const char*>(&v), 4); };
        auto u16 = [&](std::uint16_t v) { o.write(reinterpret_cast<const char*>(&v), 2); };
        const auto bytes = static_cast<std::uint32_t>(sink.recorded.size() * 2);
        o.write("RIFF", 4), u32(36 + bytes), o.write("WAVEfmt ", 8), u32(16), u16(1), u16(2);
        u32(Mixer::kRate), u32(Mixer::kRate * 4), u16(4), u16(16), o.write("data", 4), u32(bytes);
        o.write(reinterpret_cast<const char*>(sink.recorded.data()), bytes);
    }
    g.audio = nullptr;
    audio.reset();

    closeWindow();
    SDL_Quit();
    if (walker && walker->status() == Walkthrough::Status::Running)
        walkRc = walker->onQuit() == Walkthrough::Status::Done ? 0 : 3;
    return walkRc;
}

}  // namespace

int main(int argc, char** argv) {
    rah::platformInit();  // Windows: Konsole des Aufrufers oder Logdatei (platform.hpp)
    int rc = 1;
    try {
        rc = run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Unerwarteter Fehler: %s\n", e.what());
    }
    rah::platformExit(rc);
    return rc;
}
