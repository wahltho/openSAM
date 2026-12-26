# Departure marshaller and parking lifecycle fix (2026-12-26)

## Confirmed failure

The saved Windows log for the EYVI departure on 2026-12-26 identifies
`main 661847c`. Its initial ground observation activated AutoDGS ARRIVAL with
the beacon on. The airport reached PARKBRAKE_SET at Stand 212 and logged a
marshaller instance creation. While taxiing out, it selected Stands 211, 209,
207 and 208 and created further marshaller instances. The airport was finally
destroyed on the airborne transition, reporting zero remaining DGS instances.
These are logged SDK-instance events, not a visual acceptance test.

Two production paths explain the sequence:

1. The host treated an initially loaded ground situation as a landing and
   called `SetArrival()`.
2. The airport continued nearest-stand selection after accepted parking and
   did not retire arrival guidance when the aircraft moved away.

The captured log excerpts, source-log SHA-256 and session header are retained
outside the repository in
`~/dev/openSAM-AutoGate-build/eyvi-marshaller-20261226/evidence.json` and
`report.md`. No commercial scenery assets are included in the tests.

## Implemented behavior

`GroundPhase`, used by `MyPlane::Update`, distinguishes InitialGround,
InitialAirborne, Landed and Airborne. InitialGround identifies the airport in
Idle; only an observed landing automatically activates arrival guidance.
Initial observation does not add a new contact lockout. Subsequent real
transitions retain the existing strict ten-second lockout.

Aircraft reload, airport repositioning, detected teleportation and plugin
re-enable reset the observation. A backward simulator clock starts a new
observation as well. Normal scenery streaming does not reset flight phase.
Airport activation resets an existing same-ICAO personality too. Manual
arrival activation remains available with its existing beacon requirement.
The Idle/beacon-on UI path retains the independent jetway controls.

At GOOD -> PARKBRAKE_SET, the airport records the accepted aircraft reference
position in stand coordinates. Automatic stand selection then stays frozen.
Displacement greater than 2 m from that accepted position resets the airport
to Idle, removes its native guidance instance and clears stand selection
before automatic jetway or chocks actions can run. This applies throughout
parking completion and survives a later external AutoGate guidance claim.
Reference-frame shifts preserve the stand-relative anchor.

The tolerance is measured from the accepted position rather than the ideal
stop point, so valid lateral or angled parking is not immediately rejected.
DONE reached without confirmed parking also freezes stand selection until
the existing cleanup completes. Normal arrival tracking, stationary parking
delays, cold-start VDGS departure displays and external guidance ownership
retain their existing behavior.

## Independent reviews and focused verification

An independent reviewer inspected the design before implementation, then the
implementation and test changes. Review findings led to the accepted-position
anchor, explicit reset behavior, retained jetway UI, and protection against a
late AutoGate claim that changes the airport state back to ENGAGED. A test
which accidentally pinned its stand was corrected to exercise automatic
selection. The final review reported no open blocking findings.

The final local runs passed with AddressSanitizer and UndefinedBehaviorSanitizer:

| Suite | Result | Coverage |
| --- | --- | --- |
| Focused stability cases | 5/5 passed | ground-phase, parking, scheduler, geometry, apt-airport |
| AutoGate integration | 1/1 passed | existing mixed-guidance-integration using the production AutoGate policy and airport state machine |

The parking regression compiles the actual airport state machine and
marshaller implementation with synthetic stands and SDK/aircraft/OFP doubles.
It checks hot-start suppression, immediate landing after an initial airborne
sample, resets, explicit reactivation, forward/backward/lateral movement,
all post-parking states, neighbor suppression, no stale ground services,
the 2 m boundary, accepted wheel geometry, reference shifts, normal cleanup,
VDGS departure, and external claim acquisition/loss after accepted parking.

The changed host, aircraft, UI and airport translation units also compiled
successfully for macOS universal (x86_64/arm64) and Windows x64. These were
object-only checks; plugin linking and deployment are separate release steps.
Reproduction commands are in
`tests/stability/README.md`; final logs are `test-final.log`, `test-mixed.log`
and the platform translation logs beside the saved evidence.

## Acceptance boundary

The host event routing and UI routing were reviewed and compiled; the offline
tests do not execute X-Plane message delivery or native GUI/rendering. Loading
readiness still relies on the existing delayed aircraft-load callback. A
temporary false airborne contact sample followed by ground contact cannot be
distinguished from a genuine landing by the contact observer alone; this is a
runtime uncertainty, not a demonstrated occurrence in the captured EYVI log.

Simulator acceptance should cover a beacon-on ground load and taxi-out at EYVI,
a real arrival followed by movement away from the accepted stand, airport and
aircraft reloads, and manual arrival/jetway controls. The logged baseline
failure and offline regressions establish the addressed paths; native behavior
after installation remains to be verified.
