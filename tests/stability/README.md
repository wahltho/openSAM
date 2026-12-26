# OpenSAM stability regressions

These are offline regressions for the confirmed findings from the 2026-12-11
review and the later PASI/EYVI investigations. They use production implementations
with SDK/aircraft doubles; they do not start X-Plane or access installed plugins
or scenery. Temporary fixtures are
created under the system temporary directory and removed on normal completion.

From the repository root, with the SDK submodule available:

```sh
cmake -S tests/stability -B ../openSAM-stability-tests -G Ninja -DSTABILITY_SANITIZE=ON
cmake --build ../openSAM-stability-tests
ctest --test-dir ../openSAM-stability-tests --output-on-failure
```

Run the real display worker separately with ThreadSanitizer (do not combine it
with AddressSanitizer):

```sh
cmake -S tests/stability -B ../openSAM-stability-tsan -G Ninja -DSTABILITY_THREAD_SANITIZE=ON
cmake --build ../openSAM-stability-tsan --target display
ctest --test-dir ../openSAM-stability-tsan -R stability-display --output-on-failure
```

C++23, CMake, zlib development files and a compiler with the selected sanitizers
are required. The initial runs use AppleClang on macOS arm64. The standalone
AutoGate suite in `../autogate` remains a separate check.

| Test | Production path and oracle |
| --- | --- |
| geometry | Actual quadtree and `JwCtrl` comparator: split/seam lookup, wrapped intersections, real jetway bounds, strict ordering properties and sorting. |
| animation | Actual private XML parser and animation getter: invalid curves rejected, valid interpolation/wrapping retained, empty/zero-period getter inert. Includes implementation files to reach private entry points; no copied parser/getter. |
| wav | Actual WAV reader: bounded FourCC handling, unchanged valid PCM/metadata and truncated-payload rejection. |
| traffic | Actual VAT adapter with SDK/plane-service doubles: ten new planes per update, existing plane after the limit retained and updated, actual removal and deferred creation. |
| scheduler | Production scheduler with service doubles: helicopter DGS and multiplayer work, concrete SAM extension method, fixed-wing behavior, due times and height gate. |
| display | Actual worker and PNG encoder: OBJ/PNG open failures, main-thread SDK/log use, successful work after failure, queued retirement, shutdown cleanup, repeated finalization and worker restart. |
| apt-airport | Actual apt.dat parser and airport lookup: synthetic PASI bridge survives the tower filter with a stable stand name; DGS eligibility, custom/global priority, object overrides, bridges without stands, explicit exclusions and SAM behavior are preserved (2026-12-16). |
| ground-phase | Production contact/phase observer: loaded ground is not a landing, initial airborne can land immediately, real transitions retain contact debounce, resets and clock restarts do not invent arrivals (2026-12-26). |
| parking | Actual airport state machine and marshaller with SDK/plane/OFP doubles: startup suppression, same-airport reset, explicit reactivation, forward/backward/lateral movement through all post-parking states, neighbor suppression, no stale docking/chocks, accepted-position jitter, frame shifts, normal cleanup, VDGS departure and external guidance controls (2026-12-26). |

The immediate shutdown case covers a queued or in-flight job depending on
scheduling; it does not force both states separately. SDK doubles cannot prove
native rendering, audio or callback behavior. See
`../../docs/stability-20261211.md` for the change report and acceptance boundary.

For the focused EYVI departure/parking regressions:

```sh
cmake --build ../openSAM-stability-tests --target ground-phase parking scheduler geometry apt-airport
ctest --test-dir ../openSAM-stability-tests -R 'stability-(ground-phase|parking|scheduler|geometry|apt-airport)$' --output-on-failure
```

The host event wiring in `opensam.cpp` and the UI routing are independently
reviewed and compiled separately. The offline phase test exercises the actual
observer, not X-Plane message delivery or readiness during situation loading.
See `../../docs/eyvi-marshaller-20261226.md` for the reviewed behavior and
the native acceptance boundary.
