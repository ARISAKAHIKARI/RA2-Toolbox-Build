# Performance and additive-model follow-up from e8c24ab

Baseline: `e8c24abed949f72cda11feebb94000640b970bd5` (1.0.54), descended
from the 56960f4 first-pass performance fixes. Evidence: user-provided
logs(1).zip, Runtime.log (host 19724, approximately 06:31:36–06:43:55
local log time), and accompanying dependency diagnostics. This is the
input evidence, **not a benchmark of this patch**. No raw user log is
part of the repository.

## Remaining hotspots and observations

- Ordinary Host paint: 157,020 recorded scopes across 113 reporting
  windows, weighted mean 0.21 ms, peak 7.67 ms. The earlier log had a
  1054.94 ms paint peak. These are different sessions/workloads; do not
  claim a controlled speedup.
- Host control: 146 reporting windows, mean 0.744 ms, peak 136.66 ms.
  Detail peak 144.03 ms, mode-status peak 117.44 ms at 06:33:34.921
  near initial connection; debug-entry peak 38.39 ms. Programmatic
  settings-error fold transitions still requested synchronous redraw.
- Automatic watch lane: examples of ~1,390 empty jobs per five seconds
  while no target/view was visible. The producer already knew its
  automatic selection source, but Host submitted jobs per information
  tick regardless.
- Fast map: aggregate 101 camera-only moves, 8,213 bitmap uploads,
  2,007 clip changes, 7,191 coalesced images; zero retained-visual
  commits, one legacy fallback. Legacy geometry was limited to 33 ms,
  and preferred geometry and Runtime viewport sampling to ~16–17 ms.
  No evidence for which DirectComposition stage failed in that log.
- Host private memory peaked about 1,496 MiB, image bank about 614 MiB
  (151 insertions, no evictions), page-fault counter peak 752,147 per
  ten seconds. The counter includes soft faults; it cannot identify
  a disk paging cause or call stack. No minimap render scopes in this
  session; no new minimap FPS claim.
- The archived dependency log has 656,298 of 662,977 records for an
  older PID (14612), not the active game in this Runtime session.
  Do not attribute that historical string-read storm to the current
  build. The current monitor's pinned resource epoch can nevertheless
  extend the same semantic string/root-cache policy.

## Changes and invariants

1. The additive model lane checks actual native observer appearance,
   both in the Tactical publisher and the sealed Scene worker. Moving
   or revealed Mirages, surfaced/detected/transitional cloaked units,
   and an undisguised Spy do not get another model. A tree-form vehicle
   or native-hidden cloaked actor can be drawn. Uncertain required
   reads and permanent-invisible/non-eligible actors are refused.
   Text-marker behavior remains separate. No native writes or new ABI.
2. Only a current complete model-mode roster may admit the old image.
   Unknown or retained rosters, removed/reused identities, profile or
   world changes revoke it. The independent cached world-map lane also
   revokes its previously submitted combined raster, including on
   ordinary information HOLD. Sorted identity sets are reused per
   immutable Tactical token instead of rebuilding hash maps per paint.
   A known empty roster alone no longer demands a full Scene/artwork;
   no-target workers skip palette and raster preparation.
3. The existing viewport options word carries a bounded 60–500 Hz
   configuration, following current information refresh rate. It does
   not change the wire layout or invalidate scene captures when the
   rate alone changes. A dedicated interruptible one-shot timer samples
   native camera geometry at the requested rate; unchanged geometry
   collapses to its regular heartbeat. Child positions remain
   world-space observations at ordinary cadence, including failed acquisitions
   (failed samples clear rather than retain stale endpoints). Factory-progress
   retry also remains at ordinary heartbeat cadence. The separate Host
   map lane follows that rate on retained and fallback HWND paths.
   Bitmap admission still uses the established 33 ms cadence. A
   stationary placement needs only a 16 ms window-health check;
   actual translation, clip change, new image or repair bypass it.
4. Empty automatic-camera jobs observe the current immutable Scene
   descriptor no more often than every 16 ms, and submit a new job
   only on a new or unverifiable source. Manual/pinned targets,
   visible or acquired automatic targets, and control/world transitions
   bypass the idle admission. No loss of active render demand implied.
5. Independent unit monitor uses the same exact pinned resource epoch
   for semantic cameo lookup failure memoization, and opens one cameo
   presentation scope per sample, not per unit type. Unpinned or changed
   sources do not inherit a failure.
6. Programmatic settings-error fold changes invalidate for deferred
   painting rather than forcing synchronous RDW_UPDATENOW in control
   callbacks. Captions apply only when changed. Explicit user fold,
   resize, and navigation retain their synchronous layout behavior.
7. Fast-camera logging records requested Hz, actual viewport stamps
   observed, check counts, window-health checks, window duration and
   the last fallback-stage code (1 style, 2 initialization,
   3 clipping, 4 upload, 5 translation/commit, 6 HWND placement).
   This distinguishes the producer, retained compositor and fallback.

## Controlled regressions

- Actual Tactical sampler: model/text independence, MGTK moving/tree,
  detected/breaking disguise, surfaced/hidden/detected submarine,
  same-logical-frame source changes, model-to-text switch.
- Actual special-model renderer and lifecycle: current native
  appearance, old image revocation, profile/world/identity switches,
  stale completion, partial decode, focus/chat/pause and unknown or
  retained roster. Existing reveal/native-appearance fixture retained. Shared-scene regression
  distinguishes irrelevant missing cloak-policy signatures (ordinary visible
  actor) from missing signatures that are actually read (fully cloaked,
  non-owned, unsensed actor with a native HWND); known observed optional
  failures still fall back, unobserved needed bytes still reject the scene.
- Viewport 60/120/144/170/240/360/500 Hz timer periods and rate-only
  compatibility, no catch-up burst; child failure 5,000 camera ticks / 625
  acquisition attempts (new request bypasses, failed result revokes), camera
  geometry 1,000 motions /
  one bitmap upload. At 500 stationary ticks/s, 5,000 checks reduce
  to 625 actual window-health checks in ten seconds.
- Watch workload model: 500 Hz information clock, 25 Hz new Scene
  sources, ten seconds: 5,000 potential empty jobs -> 250 probes,
  624 descriptor checks. 5,000 active draws remain admitted.
- World-frame transport, capture, immutable publication and sealed
  Host consumption checks; targeted Linux and Windows build workflow.

Windows/DWM monitor cadence, visual transitions in a real game, page-fault
improvement and actual game FPS remain to be measured with a subsequent
matched build. No engine executable, screenshot, raw game log, or notebook
database is published.
