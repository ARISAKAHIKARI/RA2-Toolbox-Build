# Host performance follow-up from e054400

Baseline: `e054400c8492a9324d606bb7ae28b72e05bb8d52` (1.0.54).
Evidence: previous-build Runtime(4).log, 2026-12-13 03:09:20–03:10:21 local time.
The previous-build log is not a post-fix benchmark. No private source log is
committed.

## Evidence and priorities

- 973 actual minimap render scopes: weighted mean 27.34 ms, maximum
  98.75 ms. Full-map raster is already output-sized (318×103, native domain
  6960×2235). Average worker iteration contains additional scene acquisition,
  not all iterations render. The old log's GPU flag includes preparatory GPU
  work and is not proof that each final resolve was accelerated.
- Stable minimap pass still visits 19,837 sealed Cell lights even when all
  derived paints are reused. Scene publications borrow approximately 3,600
  static pages each. Unchanged byte owners can be proved across publications.
- Host page-fault counter rises 531k–696k per 10 seconds during active
  play, while RAM/commit headroom exists; 966 MiB of shared images and no
  cache evictions at the end. PageFaultCount includes soft faults and does
  not establish I/O or identify the allocation stack.
- 706/1,313 log lines are moving-acquisition observations. Host consumes
  these synchronously from its snapshot handler; each old write opened,
  measured, appended and closed the file while holding a shared mutex.
- Runtime observed scan/control/world peaks: 2.411/0.681/0.614 ms;
  zero observed >16.667 ms control/scan events and zero sampling failures.
  Host foreground-paint stages are mostly sub-millisecond; one 1054.94 ms
  total near game exit was not attributed to a named stage.

## Changes and invariants

1. The Vulkan scene atlas planner uses a reusable packed hash index, exact
   shared-owner identity and retained scratch. Existing atlas offset,
   eviction and dirty-upload semantics are preserved. Primary scene scratch
   is isolated from recursive xBRZ self-check or guide-fallback rendering.
2. Pure captured SHP material keys now use selected SHP frames, art variant,
   palette and building component state, not irrelevant fine facing/barrel/
   HVA state. Both SceneRenderer and shared NativeImageBank reuse them.
   Only authoritative captured art (no VXL or building gun) enables this
   shortcut; VXL/VOXEL gun geometry retains exact pose requirements.
3. Whole-map terrain light validation compares real static ground content
   across new Terrain owners, then proves immutable Cell page sharing and
   freshly checks all referenced converter shading. All shared pages skip
   per-cell work; a minority of replaced pages revalidates only their Cells.
   Raw palette, changed converter, static terrain/crop/world identity and
   missing data retain the checked fallback. The current Terrain owner still
   advances, retaining current dynamic shroud/overlay data.
4. High-frequency moving-acquisition traces are stamped at the originating
   Host thread and queued for a bounded batched writer. Normal shutdown
   drains it; queue loss is reported. Critical faults/connection and verbose
   opt-in diagnostics keep their existing synchronous semantics.
5. Avoid waking the minimap worker on an unchanged request or repeated
   pause, and do not repeatedly hide already hidden HWNDs; visibility, rate,
   identities, resize and retirement still trigger actual work.
6. Report per-render stage totals/peaks, final GPU preparation/fence wait/
   readback/bytes, terrain page reuse, and additional Host painting gates.
7. The shared decoded TMP bank now returns a const image owner instead of
   deep-copying pixels, depth, attachments and index storage on hits and
   inserts. Concurrent same-key image admission converges on the canonical
   owner; legacy output-by-value callers retain isolated copies.
8. LiveINI distinguishes root/table/section/race failures and ambiguous
   sections. A complete bounded presentation can use uniquely identified
   sections even if another name is duplicate; ambiguous names still fall
   back. A known failed bootstrap skips repeated root reads only in the same
   pinned world token and resource stamp, never during proof/diagnostic
   reads. A changed publication or resource stamp can resume validation.
9. Overlay visibility changes queue the existing coalesced paint message
   instead of executing full paint in the control callback. Idle aircraft,
   watch, reservation and superweapon windows avoid repeated HideWindow
   calls; inactive render feedback/sidebars do not invalidate workers or
   remove the same group hundreds of times per second. Actual detachment
   retires sidebar worker-owned raw-world state on the worker thread.
10. Host control adds individual entry, settings and synchronous visibility/
    teardown stage timings (old columns unchanged). The older full-log
    1,748.83 ms control maximum includes a 1,637.19 ms settings maximum;
    a separate 1,355.05 ms entry peak and 1,075.07 ms display-gates peak
    are not yet individually attributed. These extra timers distinguish
    those paths rather than asserting the exact cause from coarse logs.

Additional controlled regressions: a new Terrain owner with one of 1,250
Cell pages replaced (but unchanged light) rechecks eight of 10,000 Cells,
skips 9,992, and preserves identical image pixels. Changed converter rows
or light cells alter the image correctly. Main/watch/map tile contexts
share the same decoded image address. 10,000 repeated index-bootstrap and
1,000 root-failure lookups do not reread the failed resource; new token/
content stamps retry. 10,000 inactive passes leave hidden windows, worker
generations and feedback groups unchanged; genuine hide/activate edges
still retire them.

The new tests exercise native material reuse, changed frames/turrets,
geometry poses, shared-page reuse and changed lighting, atlas alias/
pressure/byte parity, and deferred log batching with a blocked file sink.
Real Windows GPU/desktop presentation and game-frame/Host-fault improvements
still require a new user log under equivalent settings. No reduced FPS,
changed default settings, new game-thread work, additional in-game writes or
wire revision was introduced.
