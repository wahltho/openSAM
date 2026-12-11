# AutoGate scenery compatibility

The compatibility component provides the original AutoGate animation protocol inside openSAM. Existing scenery objects keep their original models, textures and animation bindings. The adapted engine derives from [hotbso/AutoGate at `2ad63d4`](https://github.com/hotbso/AutoGate/tree/2ad63d432fa07012cfbb810bfab0fb30cf237433); provenance and licensing are recorded in [NOTICE.md](../../third-party/autogate/NOTICE.md).

## Component boundary

`src/autogate/autogate.c` owns the 14 `marginal.org.uk/autogate/*` and `marginal.org.uk/dgs/*` accessors, object association and docking state. `compat.h` is the C host interface. The openSAM plugin forwards enable, disable, stop and simulator messages and exposes its fatal-error state.

The component uses a single 0.1-second service callback. `audio.cpp` uses openSAM's existing PCM alert and X-Plane sound bus; its sound object is outside the SAM/native jetway collections. CMake builds the sources into the existing plugin for each platform. Generated version headers stay in the build directory.

## Object association and docking

Animation getters read `draw_object_x/y/z/psi` to identify the object being drawn. A gate pose includes all three coordinates and normalized heading, with explicit validity flags for zero-coordinate placements. The component retains one active gate, one matching DGS and the last read pose for each kind; memory use is bounded and there is no runtime DSF scan.

The engine retains AutoGate's capture thresholds, movement constants, aircraft/type databases and state machine. Door geometry comes from the first-door simulator datarefs, with the original aircraft-description fallback and feet/CG conversion. The door is transformed into the gate's frame; the original bridge keyframes consume the resulting metric `lat`, `vert` and `moving` values. Aircraft position is left untouched.

The first suitable drawn gate captures the aircraft using AutoGate's original region. The DGS is associated with that gate by position and heading, including heading wrap at north. Other DGS objects return zero, including the ICAO array. An unknown door produces the original IDFAIL guidance. The inherited geometry assumes a horizontal aircraft and selects the first suitable gate in draw order.

The state flow is IDLE → TRACK → GOOD/BAD → ENGAGE → DOCKED → DISENGAGE → DISENGAGED, with the original abort/reverse path. Beacon stability controls docking and retraction, including the hotbso fork's three-second debounce. The service also advances motion and debounce while the object is offscreen, so animation and the alert finish without further getter calls.

## Registration and lifecycle

Before publishing accessors, enable checks other plugin names/signatures and all public AutoGate dataref names for foreign ownership. A separate AutoGate provider blocks registration of the compatibility component. Required simulator handles are resolved and datarefs are published in `XPluginEnable`, before OBJ animation bindings are resolved. Aircraft/scenery reads are deferred until the first service call, which repeats the conflict check.

Registration failure releases only owned accessors. Conflict polling runs when the plugin count changes and at least once per simulator running-time second. A late foreign provider causes the component to stop sound, release its accessors and return zero to suspend the service. Disable, stop or re-enable unregisters the suspended callback from outside its execution. The other provider is left untouched; deliberate openSAM re-enable starts a new registration attempt.

Aircraft replacement, airport changes, origin changes and time rewind retire object state. Getters also check the actual reference origin to avoid depending on the host's reference-generation ordering. Ordinary background scenery streaming invalidates last-read poses while preserving a moving/docked bridge. Range/context checks run in getters and service housekeeping. Disable/stop clear association and audio; a fatal host error immediately gates getters and guidance snapshots and is followed by service cleanup.

## Mixed SAM, AutoGate, AutoDGS and native objects

SAM and native jetways continue to use their existing datarefs, controllers and registries. The AutoGate engine exposes its valid gate/DGS association as a nosewheel stopping position. A bridge alone does not claim generated guidance.

`guidance.h` compares a confirmed original AutoGate DGS with the active generated stand after converting the door stop by the aircraft nosewheel offset. Matching uses heading ≤5°, lateral distance ≤2 m and longitudinal distance ≤5 m. `AdgsAirport` opts into this policy; the base `dgs::Airport` policy remains false for original SAM guidance.

At a matching stand, generated arrival guidance becomes idle and returns to Engaged while retaining active/selected stand. This suppresses conflicting guidance and generated native jetway/chock actions. Once the association expires, generated arrival can resume; beacon-off release does not issue a late docking action. Neighboring stands retain their guidance policy. The host observes a render-time claim on its next flight-loop tick.

## Offline harness

The standalone [test project](../../tests/autogate) runs the unchanged pinned AutoGate source as a separate oracle against the production compatibility engine. It compares movement/DGS traces and 30 animation read orders. The lifecycle harness covers object identity, coordinate changes, streaming, aircraft changes, ownership conflicts, registration rollback, repeated lifecycle calls and offscreen motion. A separate integration executable combines the real generated-guidance state machine, stop-matching policy and AutoGate core with SDK/display/aircraft doubles.

See the [component README](README.md) for reproduction commands. Protocol and lifecycle references are the X-Plane SDK documentation for [per-object animation context](https://developer.x-plane.com/article/pluginsandobjects/), [deferred initialization](https://developer.x-plane.com/article/deferredinitialization/) and [dataref ownership](https://developer.x-plane.com/sdk/XPLMDataAccess/).
