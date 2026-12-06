# Runtime asynchronous calculation foundation (not integrated)
The production dispatcher, feature policies, capture paths and native orders are unchanged.
No feature constructs or starts a new worker. This is an independently tested
candidate for future expensive value-only calculations, not a migration.

- One owner thread, one persistent below-normal worker, eight registered lanes by default.
- Each typed lane owns fixed input/output storage; register module-static lanes before launch.
- Owner begin -> fill complete immutable value input -> submit. Worker run -> release-publish.
- Owner poll -> validate its provenance and current game state -> release(accepted).
- One outstanding job per lane, including unconsumed output. Busy is nonblocking backpressure;
  no overwritten input, unbounded FIFO, or starvation by continually replacing active jobs.
- Round-robin dispatch among ready lanes. No dynamic queue allocation or mutex in scheduler.
- Only successful accepted results suppress an identical key; failure or rejection permits retry.
- Key includes match, request, input/config revisions and original frame. A newer frame alone
  does not cancel an in-flight result; explicit invalidate retires the generation.
- The calculation callback is noexcept, value-only, and must cooperatively check cancellation
  during long loops. It must never read live game addresses, call engine functions, write Shared,
  or submit commands. It must fully initialize the active output on success.
- No pointer to a borrowed input or output may survive submit, abandon, release or retirement.
  Caller must keep lanes and worker alive until stop() returns true. Stop polls without joining.
  The Windows adapter holds a DLL reference while its thread runs.
- No automatic feature routing, new thread creation at attach, ABI changes, or Host changes.
- Future integration must define per-feature freshness and live revalidation independently,
  and measure whether moving pure calculation is worthwhile. Do not move cheap state machines
  or duplicate capture work just to use this scheduler.
