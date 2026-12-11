// AutoGate compatibility for openSAM, LGPL-2.1-or-later.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
void ag_audio_update(float x, float y, float z, int moving);
void ag_audio_stop();
#ifdef __cplusplus
}
#endif
