// AutoGate compatibility for openSAM, LGPL-2.1-or-later.
// Reuse openSAM's existing PCM alert and X-Plane sound bus. No AutoGate kit
// models, textures or sounds are copied into the runtime package.
#include "audio.h"
#include "compat.h"
#include "jetway.h"
#include "opensam.h"

namespace {
// This object is never added to the SAM/XP12 jetway registries. Its lifetime is
// the plugin's lifetime, including asynchronous sound completion callbacks.
class Alert final : public Jetway {
  public:
    Alert() : Jetway(kOsJw) {}
    void Animate() override {}
};
Alert alert;
}

void ag_audio_update(float x, float y, float z, int moving) {
    if (error_disabled || !moving) {
        alert.AlertOff();
        return;
    }
    alert.x_ = x;
    alert.y_ = y;
    alert.z_ = z;
    alert.height_ = alert.extent_ = alert.cabin_pos_ = 0;
    alert.rotate1_ = alert.psi_ = 0;
    alert.AlertOn();
    alert.AlertSetpos();
}

void ag_audio_stop() {
    alert.AlertOff();
}
