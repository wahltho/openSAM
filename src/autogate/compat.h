/* AutoGate compatibility for openSAM, LGPL-2.1-or-later. */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Called only by the owning openSAM plugin, on the XPLM thread. Enable publishes
 * after all plugins have started, before objects load; aircraft reads are deferred.
 * A conflict disables this component
 * for this enable cycle; it never disables or writes to the other plugin. */
void ag_compat_enable(void);
void ag_compat_disable(void);
void ag_compat_stop(void);
void ag_compat_message(long message, void *parameter);

/* Implemented by the host. A fatal host error immediately silences getters;
 * housekeeping releases resources without unregistering its own callback. */
int ag_host_operational(void);

/* Snapshot for the host's audio service, never an object dataref accessor.
 * Returns true only for an actual moving jetway (not a stopping-point dummy). */
int ag_compat_motion(float *x, float *y, float *z);

/* Current original DGS claim, in simulator local coordinates/degrees.
 * Convert the door-based AutoGate stop to a nosewheel stop for stand matching.
 * No claim for a bridge without an associated original DGS. */
int ag_compat_guidance_stop(float nosewheel_z, float *x, float *z, float *heading);

#ifdef __cplusplus
}
#endif
