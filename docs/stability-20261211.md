# Stability corrections — 2026-12-11

This work follows the whole-project review in Codex thread
`01a2644a-51bf-78e2-953e-1d5c66eb95af`. Its existing reproductions and sanitizer
logs are under `/Users/wahltho/dev/openSAM-AutoGate-build/code-audit-20261211`.
They were reused rather than rerunning the broad audit. The user subsequently
authorized corrections and an independent review.

Base: `5ecfe8e` on `feature/autogate-compat`.
The findings below are retained OpenSAM core defects; the AutoGate engine itself
has not been rewritten. Verification and independent review below preceded the
separately authorized commit, push and macOS/Windows deployment. Deployment
records and rollback copies are kept outside the repository under
`/Users/wahltho/dev/openSAM-AutoGate-build/deploy/`.

## Confirmed findings and resulting behavior

| Finding and existing evidence | Impact | Correction |
| --- | --- | --- |
| Uncaught `BakeBg` exception; `display-write-failure.log` records process termination after an OBJ open error. | A display file error could terminate the simulator process. | Worker catches errors per job, transfers them through the completed queue and reports them on the main thread. The failed display stays unavailable; later jobs continue. PNG encoding/output errors follow the same path, with automatic resource cleanup. |
| Unsynchronized `bg_stop_thread`; `display-tsan.log` reports the read/write race. | Undefined behavior during display-worker shutdown; a specific simulator hang/crash was not established. | Stopflag is read/written under the queue mutex, then the worker is notified and joined. Queue ownership is retired consistently; repeated finalization and restart are supported. The fixed one-second shutdown sleep is removed. |
| Display worker calls `LogMsg`; `display-stop.log` records the worker path, and the SDK marks `XPLMDebugString` main-thread only. | Unsupported SDK access during shutdown and PNG error handling. | Display worker/PNG work makes no SDK logging calls. Error reporting and object loading stay on the main thread. This is a display-path correction, not a claim that every asynchronous subsystem has been qualified. |
| Empty SAM animation accepted by the parser; `anim-asan.log` records an invalid vector access and segmentation fault in `AutoDrfAcc`. | A malformed scenery animation can crash the process when its dataref is read. | Parser rejects empty, nonfinite, negative/nonincreasing-time curves and nonpositive autoplay periods before publication. Accessors also guard empty state/zero autoplay period. Valid manual constant curves remain accepted. |
| WAV FourCC printed with unbounded `%s`; `wav-asan.log` confirms a stack out-of-bounds read. | A chunk identifier without a nearby zero byte can cause an invalid read while loading sound. This is a read error, not evidence of a write corruption or an observed simulator crash. | Print exactly at most four identifier bytes and use the unsigned size format. Valid PCM bytes and metadata remain unchanged. |
| Jetway comparator returns true for self-comparison and can form cycles; the review thread records both results from `sort_repro.cpp`. | Violates `std::sort`'s ordering requirement; door assignment and sorting behavior are unreliable. No native sort crash was established. | Use fixed one-meter height and half-meter longitudinal bands with a lexicographic key. Geometry-equivalent candidates compare equal. This necessarily changes ambiguous fuzzy-order cases; actual multi-bridge door alignment still needs simulator acceptance. |
| Quadtree boundary reproduction returns `[1,0,1]`; seam reproduction misses the opposite side of ±180°. | Objects/airports can disappear from lookup on split meridians or near the date line. | Normalize point queries and meter-based bounds, route split equality to the west child consistently with `(min,max]`, and use normalized metric bounds for real jetways. |
| VAT reproduction loses existing `ID00999` after exceeding ten new aircraft. | Existing jetway/aircraft associations can be removed despite remaining in the traffic snapshot. | Limit only new creations and keep scanning the snapshot; existing planes are retained and updated, while genuinely absent planes are removed. |
| Helicopter scheduler reproduction calls DGS zero times and returns frame scheduling from stale deadlines. | Helicopter guidance is skipped and unnecessary frame-by-frame work can continue. | Skip only the helicopter's own jetways. DGS and multiplayer retain service; next callbacks use actual deadlines, including multiplayer refresh. Concrete airport types preserve additional SAM processing. |

## Verification

Executed against the corrected working tree on macOS arm64:

- Six new `tests/stability` cases passed with AddressSanitizer and
  UndefinedBehaviorSanitizer.
- The real display-worker case passed separately with ThreadSanitizer.
- All three existing AutoGate lifecycle, mixed-guidance and differential tests
  passed with their existing ASan/UBSan configuration.
- The macOS universal plugin and Windows x64 cross-build completed successfully.
  Linux was not rebuilt for this correction; no new native simulator acceptance
  is claimed on any platform.

Test output is retained in `Testing/Temporary/LastTest.log` under:

- `/Users/wahltho/dev/openSAM-AutoGate-build/stability-fixes-20261211`
- `/Users/wahltho/dev/openSAM-AutoGate-build/stability-fixes-tsan-20261211`
- `/Users/wahltho/dev/openSAM-AutoGate-build/upstream-pr-tests`

Reproduction commands and test boundaries are in
[`tests/stability/README.md`](../tests/stability/README.md). A local
`validation-manifest.json` under the first directory binds modified source/test
hashes, test logs and build artifacts to the verified pre-commit state. Only
this report's publication wording changed afterward; source and tests match
that manifest. Release builds are regenerated after commit to embed its ID.

## Independent review

Two separate read-only reviewers examined display/concurrency and the remaining
core corrections, then re-examined the completed tests. One reviewer caught a
regression in the initial scheduler extraction: converting `OsAirport*` to
`dgs::Airport*` bypassed the nonvirtual SAM extension. The final calls retain
concrete types, and the scheduler regression explicitly checks additional
nonvirtual derived work. Both final reviews reported no remaining relevant
findings. Reviewers did not independently execute the tests.

## Remaining acceptance and unproven concerns

SDK rendering/audio, stand geometry, native multi-bridge assignment and the
existing EBBR/EDDH/CYTZ mixed-system acceptance remain open. The display shutdown
test exercises queued or in-flight work depending on scheduling, not two
separately forced states. Passing offline tests does not establish a simulator
performance gain or eliminate every possible lifetime issue.

The prior analyzer's warning count is not a defect count: most warnings were
unused assignments in third-party code. Other suspected logo/font/audio issues
without equivalent confirmation were not bundled into these corrections.
