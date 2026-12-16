# Untowered-airport XP12 jetway fix (2026-12-16)

With `manage_xp12_jetways` enabled, openSAM_Library hides the native XP12
jetway models so that openSAM can replace them. The apt.dat parser previously
discarded both the airport and its jetways when automatic DGS filtering found
no tower frequency. At PASI this removed the moving bridge while the scenery's
fixed terminal section remained visible.

The parser now retains airports that contain XP12 jetways independently of
tower eligibility. Their stand storage remains alive for jetway stand-name
references, and custom scenery still takes priority over Global Airports.
Automatic DGS retains its tower requirement. Explicit `no_autodgs` exclusions
keep their existing semantics; this change does not reinterpret those markers.

Jetway state machines and the selection/docking UI now run without a DGS
airport personality. Airports with jetways but no stands are retained for
jetway collection and scenery ownership, without being added to the stand
spatial index or enabling automatic guidance. `1501` object overrides retain
their existing handling.

The synthetic `stability-apt-airport` regression exercises the production
parser and spatial lookup, including PASI-like records, stable stand-name
references, tower controls, custom/global priority, standless bridges, object
overrides, explicit exclusions and SAM scenery. The scheduler regression also
checks service execution without a guidance personality.

All seven stability cases passed locally with AddressSanitizer and
UndefinedBehaviorSanitizer. Independent review identified the additional UI
dependency on DGS availability; after extracting the shared jetway controls,
the follow-up review found no further concrete defects in the change.

A read-only comparison against the installed PASI apt.dat returned:

| Parser | PASI retained | Stands | XP12 jetways | Assigned stand | Automatic DGS |
| --- | --- | --- | --- | --- | --- |
| Before | no | 0 | 0 | none | off |
| Fixed | yes | 33 | 1 | Gate 1 - Terminal | off |

Local comparison evidence is stored outside the repository in
`~/dev/openSAM-AutoGate-build/pasi-regression-20261216/installed-pasi-results.json`.
No commercial scenery assets are included in the regression fixtures.

Offline tests and builds cannot establish native rendering or docking
acceptance. After restarting X-Plane, check PASI Gate 1 with managed XP12
jetways enabled: the moving bridge should be visible, manual and automatic
selection should be available, docking and undocking should work, and no new
automatic marshaller/VDGS should appear solely because the bridge is retained.
