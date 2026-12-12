/*
 * Modified in the wahltho/openSAM fork on 2026-12-11:
 * Extract and correct host scheduling for jetways, DGS, animation and traffic.
 * Derived from src/opensam.cpp, Copyright (C) 2024, 2025, 2026 Holger Teutsch.
 * Change notice added on 2026-12-12.
 */

// openSAM, LGPL-2.1-or-later.
// Main-thread scheduling for aircraft jetways, multiplayer, DGS and animations.
#pragma once
#include <algorithm>

struct GroundServiceSchedule {
    float jw_next{}, dgs_next{}, anim_next{}, mp_next{};

    template <class Plane, class Multiplayer, class Airport, class Animation>
    float Tick(float now, Plane& plane, Multiplayer* multiplayer, Airport* airport,
               Animation animate, float multiplayer_height_limit) {
        float delay = 5.0f;
        bool service_multiplayer = multiplayer && plane.y_agl() < multiplayer_height_limit;
        if (service_multiplayer) {
            if (mp_next <= now)
                mp_next = now + multiplayer->update();
            delay = std::min(delay, mp_next - now);
        }

        if (jw_next <= now) {
            float jw_delay = 5.0f;
            if (!plane.is_helicopter_)
                jw_delay = plane.JwStateMachine();
            if (service_multiplayer)
                jw_delay = std::min(jw_delay, multiplayer->JwStateMachine());
            jw_next = now + jw_delay;
        }
        delay = std::min(delay, jw_next - now);

        // Helicopters need docking guidance too; only their own jetways are skipped.
        if (airport) {
            if (dgs_next <= now)
                dgs_next = now + airport->StateMachine();
            delay = std::min(delay, dgs_next - now);
        }
        if (anim_next <= now)
            anim_next = now + animate();
        delay = std::min(delay, anim_next - now);
        return delay <= 0.0f ? -1.0f : delay;
    }
};
