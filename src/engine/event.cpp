// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine/event.hpp"

#include "engine/audio.hpp"
#include "engine/globals.hpp"

#include <algorithm>
#include <chrono>

namespace rah {

void Event::mark(EngineGlobals& g, int t) {
    pending = true;
    type = t;
    param = t;
    if (immediate) fireEvent(g, *this, t);
}

void fireEvent(EngineGlobals& g, Event& e, int type) {
    if (e.enabled && e.hasHandler()) {
        const bool was = e.pending;
        e.pending = false;
        if (!was) return;
        if (e.handlerFn) {
            if (g.eventVariant != 0 && e.unk08 != 0) e.param = type;
            EventFn fn = e.handlerFn;  // Handler darf das Ereignis neu setzen
            fn(e, type);
        } else if (e.handlerId < 0xFFF && g.eventProc) {
            e.param = e.handlerId;
            // periodische Timer (z. B. Loc10: Gleiter schaukelt alle 40 ms) würden die Ausgabe fluten
            if (!e.timerPeriodic) dbg(g, "Ereignis %d (Typ 0x%X)", e.handlerId, type);
            g.eventProc(e, type);
        } else if (e.handlerId >= 0xFFF) {
            // Funktionszeiger als Handler-Wert (Wartestellen-Rückrufe)
            if (g.eventVariant != 0 && e.unk08 != 0) e.param = type;
            const auto it = g.fnHandlers.find(e.handlerId);
            if (it != g.fnHandlers.end()) {
                auto fn = it->second.fn;  // Handler darf die Tabelle ändern
                fn(e, type);
            }
        }
    }
    e.pending = false;
}

// orig: Rent-A-Hero.exe 0x0043F160 CEvent_dtor – 0x0043F220 (Stopp); nur mit Timer (+0x18 ≠ 0):
// Timer freigeben, +0x18 = 0 und alle 10 Plätze von g_TimerEvents (0x0047E614) mit this → 0
Event::~Event() {
    if (!timerOwner) return;  // timerOwner wird genau mit hasTimer (+0x18) gesetzt
    for (auto& slot : timerOwner->timerEvents) {
        if (slot == this) slot = nullptr;  // 0x0043F193…0x0043F1A5
    }
    const std::lock_guard lock(timerOwner->timerMutex);
    std::erase(timerOwner->runningTimers, this);
}

void setEventTimer(EngineGlobals& g, Event& e, std::uint32_t ms, unsigned flags) {
    const std::lock_guard lock(g.timerMutex);
    e.pending = false;
    if (!e.hasTimer) {
        // erstmals: ersten freien Platz der Liste belegen (voll → nicht eingetragen, der Timer
        // läuft trotzdem; ohne Sofort-Flag wird das Ereignis dann nie ausgelöst)
        for (auto& slot : g.timerEvents) {
            if (!slot) {
                slot = &e;
                break;
            }
        }
    }
    // alten Timer stoppen (CTimer_Stop) und neu anlegen
    e.hasTimer = true;
    e.enabled = true;
    e.timerOwner = &g;
    e.timerDelay = ms;
    e.timerPeriodic = (flags & 1) != 0;
    e.timerDue = g.now() + ms;
    e.timerRunning = true;
    if (std::find(g.runningTimers.begin(), g.runningTimers.end(), &e) == g.runningTimers.end()) {
        g.runningTimers.push_back(&e);
    }
}

void pollTimers(EngineGlobals& g) {
    const std::lock_guard lock(g.timerMutex);
    if (g.audio) g.audio->poll();  // Blend-Takt und Puffer-Timer (AUDIO.md)
    const std::vector<Event*> snapshot = g.runningTimers;  // Handler dürfen Timer ändern
    for (Event* e : snapshot) {
        if (std::find(g.runningTimers.begin(), g.runningTimers.end(), e) == g.runningTimers.end()) continue;
        if (!e->timerRunning) continue;
        const std::uint32_t now = g.now();
        if (static_cast<std::int32_t>(now - e->timerDue) < 0) continue;
        if (e->timerPeriodic) {
            // Rückstand (Dialog offen, Fenster gezogen) fällt zusammen: der Timer-Thread des Originals
            // setzt nur pending = 1; das Raster der Fälligkeiten bleibt
            const std::uint32_t step = e->timerDelay ? e->timerDelay : 1;
            e->timerDue += ((now - e->timerDue) / step + 1) * step;
        } else {
            e->timerRunning = false;  // CTimer_Callback: einmalig → Kennung 0
            std::erase(g.runningTimers, e);
        }
        // orig: Rent-A-Hero.exe 0x0043F390 CEvent_Timer
        e->pending = true;
        e->type = 0x15;
        e->param = 0x15;
        // Das Sofort-Flag setzt im Original nur der Ctor (auf 0; TIMING.md). Im Timer-Thread wird
        // deshalb nie ein Handler ausgeführt – die Auslösung bliebe sonst CSzene_DispatchEvents
        if (e->immediate && !g.timerThread) fireEvent(g, *e, 0x15);
    }
}

void fireTimers(EngineGlobals& g) {
    for (Event* e : g.timerEvents) {
        if (e) fireEvent(g, *e, e->type);
    }
}

TimerThread::TimerThread(EngineGlobals& g) : g_(g) {
    g_.timerThread = true;
    thread_ = std::thread([this] {
        std::unique_lock lock(m_);
        while (!stop_) {
            lock.unlock();
            pollTimers(g_);
            lock.lock();
            cv_.wait_for(lock, std::chrono::milliseconds(1), [this] { return stop_; });
        }
    });
}

TimerThread::~TimerThread() {
    {
        const std::lock_guard lock(m_);
        stop_ = true;
    }
    cv_.notify_one();
    thread_.join();
    g_.timerThread = false;
}

}  // namespace rah
