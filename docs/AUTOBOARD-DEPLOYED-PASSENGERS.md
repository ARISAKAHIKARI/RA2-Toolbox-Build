# AutoBoard: deployed infantry preparation (based on 4430214)

The source snapshot is based on RA2 Toolbox 1.0.53.4 commit
`44302140f13479f3bc08709f422ea9c47bf3909c`. This is a source change,
not a new release or a remotely pushed Git commit.

- Infantry sequences 27 (deploy), 28–30 (deployed), and 31 (undeploy)
  are treated as temporary mobility states rather than passenger exclusions.
  Missing sequence data is never permission to move, enter, or deploy.
- The existing assignment and reservation ledger is retained. Deployed
  candidates require actual passenger capacity, size limit, feature filters,
  and original actor/manual identity. Native Enter legality is deferred until
  mobile; a tentative assignment is not final native boarding approval.
- Normal boarding prepares the reserved passenger. Mixed pickup starts its
  existing carrier rally and prepares the passenger before its approach.
  Vehicle-only pickup leaves a deployed guard stationary until the carrier
  reaches its rendezvous. The original idle policy remains for mobile units.
- Before toggling, Runtime revalidates the reserved seat via the existing
  shared capacity/entry accounting and rechecks the infantry sequence and
  deploy mission. It uses the existing native Mission 16 gateway and
  CanDeploySlashUnload virtual (+0x314), not raw animation/mission writes.
- Failed queue admission backs off 500 ms. Successful queue admission is
  latched once per reservation, with a 6-second preparation timeout. No
  repeat toggle after an accepted command. While the deployment stage is
  pending, native deployment mission changes do not cancel the reservation;
  a changed manual version, a foreign Enter, a lost actor/carrier, or timeout
  still cancels. The stage clears only after the mobile sequence is observed
  and pending deployment mission is gone. Before first Enter, capacity is
  revalidated and the existing native CanEnter query still runs.
- No Host protocol or shared planner struct changes; state resides in the
  Runtime-only loading ledger. Existing native capacity proof is invoked
  for preparation and first Enter, so deployed cohorts may cost more than
  ordinary cohorts; actual runtime overhead has not been measured.

## Evidence and limits

Existing `source/ESCAPE_AND_RENDER_REVEAL.md` documents Infantry IsDeployed
(27–30), and the existing unload followup uses the native Mission 16 path
and CanDeploySlashUnload. This change relies on the corresponding reverse
toggle behavior and on sequence 31 representing undeployment; they are not
new disassembly or real-game observations. The controlled test explicitly
models the engine transition rather than asserting actual retail execution.
The unresolved items are the exact native behavior on an already-deployed
GI/Guardian GI, variant-specific animation/mission behavior, and real-game
multiplayer synchronization. Do not treat the synthetic tests as proof of
these items.

## Validation

Linux C++17 CPU fixtures: `autoload.cpp`, `autoload_reservation_state.cpp`,
`loading_equivalence.cpp`, and `tactical_frame_sampling.py` passed. The
new tactical cases exercise reserve-before-toggle, blocked seats, deploy and
undeploy animations, one accepted toggle, timeout, manual takeover, vehicle-
only arrival, and mixed approach. Static gateway and deadline contracts
passed. No Windows GameRuntime.dll build, actual game run, or CI performed.
