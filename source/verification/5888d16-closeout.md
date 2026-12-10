# 5888d16 closeout: Runtime tasks and passive presentation

Base: `5888d165fff7d8cc2af9d30ccb52220a1c1ac47e`, PR #106.

## Runtime task boundaries
- AutoBoard's business reservation owns the original passenger identity and an explicitly requested pickup carrier independently of event receipts. Manual tokens, identity checks and the final business outcome retire that ownership. Ordinary autonomous combat/ore/cooperative/scatter orders cannot steal it; explicit higher-priority input and urgent hazard handling retain their existing priority.
- Current pointer membership and current incoming/occupied/reserved-seat evidence can service an admitted pair without a fresh candidate UID index. The bounded local scan never assumes missing facts are empty seats; it verifies the native roster/frame before and after. Larger rosters are governed by time/read budgets instead of an arbitrary 64-unit cap.
- Ctrl+D admission can use a complete frozen click cohort or an intact, checked native cargo chain. Existing landed deployers and the same already chosen specialist target can continue in a local dispatcher. Native scatter settlement is still required; missing bytes never consume a retry. New world-wide target discovery and new pickup routes still require complete data. The existing single-player local-execution authority is not extended to multiplayer.
- Cooperative deferred results are bound to both capture identity and mode. An aircraft calculation cannot turn into a boarding capability.

## Host and artwork
- Strict publication remains the normal mode. Independent Debug.Diagnostics captures bounded logical-miss stacks, while system-wide ETW/WPR is the source of true kernel-fault stack attribution. Host PID/TID, source frame/serial and PC evidence do not grant any extra game reads.
- Dependency aggregation transfers already allocated map nodes; formatting/UTF-8/file I/O runs on one background writer in bounded chunks. Diagnostic misses use bounded hashed counters.
- Round-robin validation keeps its own slice despite a busy artwork queue and uses smaller exact verification spans. Deferred repair is prioritized; repair scratch is retained. Slow atomic resource jobs record root and elapsed time. Publication remains atomic; a large individual native read or generation transaction can exceed a soft budget and needs real-game profiling.
- Tactical sampling retains high-frequency vector allocations, and the shared scene provider reuses the context of the same immutable token. The compositor coalesces work before composition, retains scratch, and can submit a finished pixel-only revision despite a newer publication; changes of world/camera/layer geometry/cutouts still reject stale output. A confirmed monitor rate caps submission; unknown monitor rates preserve the user's setting.
- The separate CI performance-symbols artifact verifies PE/PDB CodeView GUID and age and records binary hashes; it does not alter Update packaging.

## Verification in the controlled environment
- AutoLoad reservation state: 3,206 assertions.
- Smart unload tick: 47 source-extracted checks, including local target retry and scatter settlement.
- Shared entry capacity: 79 source-extracted cases, including no candidate and >64-member rosters.
- Integrated tactical sampling, local attack identity, loaded admission, gateway boundary regression: passed.
- Shared scene, compositor pixel equivalence and cadence, dependency-stack sampling, superweapon model, display wiring: passed.
- World-frame core: 725,102 checks. Transport/artwork reuse (UBSan): passed; one synthetic alternating-delta case shared 102 pages and avoided 523,056 bytes of Host copies. These are controlled counters, not real-game savings.
- The PE/PDB matcher rejects mismatched GUIDs; real Windows rendering, actual ETW recording and multiplayer gameplay are not proven by portable fixtures or cross-compiled binaries.
