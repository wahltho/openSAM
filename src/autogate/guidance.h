// AutoGate compatibility for openSAM, LGPL-2.1-or-later.
#pragma once

#include <cmath>
#include "compat.h"
#include "dgs/airport.h"

namespace autogate {
// Match only the current original DGS to the current generated stand. These
// conservative geometric limits require native calibration; no airport-wide
// inventory or suppression is inferred from an AutoGate bridge alone.
inline bool OwnsGuidance(dgs::Stand& stand, float nosewheel_z) {
    float x, z, heading;
    if (!ag_compat_guidance_stop(nosewheel_z, &x, &z, &heading)) return false;
    if (std::abs(std::remainder(heading - stand.hdgt(), 360.0f)) > 5.0f) return false;
    float lateral, longitudinal;
    stand.Local2Stand(x, z, lateral, longitudinal);
    return std::abs(lateral) <= 2.0f && std::abs(longitudinal) <= 5.0f;
}
} // namespace autogate
