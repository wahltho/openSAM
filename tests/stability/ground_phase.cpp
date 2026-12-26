// Created in the wahltho/openSAM fork on 2026-12-26, LGPL-2.1-or-later.
#include "check.h"
#include "ground_phase.h"

using Event = GroundPhase::Event;
int main() {
    GroundPhase phase;
    phase.Update(200, true);
    check(phase.event() == Event::InitialGround && phase.on_ground(),
          "initial ground sample is a loaded situation, never a landing");
    phase.Update(201, true);
    check(phase.event() == Event::None, "standing departure does not repeatedly activate airports");
    phase.Update(202, false);
    check(phase.event() == Event::Airborne && !phase.on_ground(), "departure after initial ground is observed");
    phase.Update(203, true);
    check(phase.event() == Event::None && !phase.on_ground(), "short contact bounce remains debounced");
    phase.Update(212, true);
    check(phase.event() == Event::None, "existing strict ten-second lockout boundary retained");
    phase.Update(212.1f, true);
    check(phase.event() == Event::Landed && phase.on_ground(), "real landing after airborne is distinguishable");
    phase.Update(213, false);
    check(phase.event() == Event::None && phase.on_ground(), "landing bounce cannot trigger another arrival");

    phase.Reset();
    check(phase.event() == Event::None, "reset cannot leave a pending landing event");
    phase.Update(300, false);
    check(phase.event() == Event::InitialAirborne, "loaded flight starts as initial airborne");
    phase.Update(301, true);
    check(phase.event() == Event::Landed, "initial airborne does not impose a new landing lockout");

    // Reload/reposition/re-enable callers use the same production reset.
    for (int reset = 0; reset < 3; ++reset) {
        phase.Reset();
        phase.Update(400 + reset, true);
        check(phase.event() == Event::InitialGround, "reset on ground cannot invent a fresh landing");
    }
    phase.Update(2, true);
    check(phase.event() == Event::InitialGround, "backward clock at ground reinitializes instead of landing");
    phase.Update(3, false);
    check(phase.event() == Event::Airborne, "clock reset does not leave a stale transition deadline");
    phase.Update(1, false);
    check(phase.event() == Event::InitialAirborne, "backward clock in flight reinitializes airborne");
    phase.Update(2, true);
    check(phase.event() == Event::Landed, "landing remains available after airborne clock reset");
}
