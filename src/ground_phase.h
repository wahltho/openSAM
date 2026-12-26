// Created in the wahltho/openSAM fork on 2026-12-26, LGPL-2.1-or-later.
// Ground-contact debounce derived from src/my_plane.cpp,
// Copyright (C) 2024, 2025, 2026 Holger Teutsch.
#pragma once

#include <limits>

// A loaded ground situation is not an observed landing. Only real changes
// start the existing ten-second contact-change lockout.
class GroundPhase {
   public:
    enum class Event { None, InitialGround, InitialAirborne, Landed, Airborne };

    void Reset() { *this = GroundPhase{}; }

    void Update(float now, bool contact) {
        event_ = Event::None;
        if (initialized_ && now < sample_ts_)
            Reset();  // a restarted simulator clock starts a new observation
        sample_ts_ = now;
        if (!initialized_) {
            initialized_ = true;
            on_ground_ = contact;
            event_ = contact ? Event::InitialGround : Event::InitialAirborne;
        } else if (contact != on_ground_ && now > change_ts_ + 10.0f) {
            on_ground_ = contact;
            change_ts_ = now;
            event_ = contact ? Event::Landed : Event::Airborne;
        }
    }

    bool on_ground() const { return on_ground_; }
    Event event() const { return event_; }

   private:
    bool initialized_{false}, on_ground_{false};
    float sample_ts_{}, change_ts_{std::numeric_limits<float>::lowest()};
    Event event_{Event::None};
};
