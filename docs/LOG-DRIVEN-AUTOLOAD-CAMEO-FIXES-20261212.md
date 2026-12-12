# Auto-load selected-pair rendezvous and unbuildable cameo fallback (2026-12-12)

Base: 02ccdffbeefd402bd3da2cc6ccdaae44d8b2582a (main).

## Auto-load
The supplied Runtime log shows explicit auto-load requests with one passenger and one carrier, but pickupOptions=0; later attempts count one unassigned pair. Previously the pickup-pair predicate was enabled only by AutoBoardPickupSelected. A selected carrier plus selected infantry is itself an explicit pair, so it now receives a rendezvous reservation by default when the carrier is stationary and native CanEnter does not yet allow boarding. If native CanEnter already allows boarding, Enter is submitted immediately. A carrier already moving keeps its current route and is not redirected. This does not enroll unselected passengers or carriers. The optional selected-pickup setting still expands the carrier pool; vehicle-only pickup remains opt-in. A nearby negative CanEnter does not trigger an unnecessary rendezvous; a farther selected pair can reserve a carrier approach. A moving carrier keeps its existing route. Vehicle-only pickup remains opt-in. Native CanEnter is still rechecked before every Enter; reservation never grants boarding permission.

## Cameos
The shared disk Rules/Art resolver now treats Art Cameo=NONE as a missing direct icon during forecast/display fallback and follows that section's own Image alias. If no Image alias exists, explicit NONE remains empty and does not fall through to an unrelated native image. Both the unit-monitor statistics panel and construction reservation panel use this shared disk catalogue path. This does not fabricate a new icon when neither a cameo nor an Art Image alias provides one.

## Regression
- Pure pickup-selection tests cover selected pair by default, optional pool expansion, and opt-in vehicle-only pickup.
- Tactical sampling fixture verifies direct Enter still rechecks live legality and moving carriers are not redirected.
- Cameo catalogue tests cover explicit NONE with and without a valid Image alias.
- Unit cameo decoder test proves an unbuildable type can decode the alias fallback without reading an unpublished TypeClass pointer.
- Native policy workflow runs both fixtures; matched Windows Update workflow watches these source paths.

No Hook, shared-memory/IPC ABI, or Host sampling additions. Real-game pickup pathing and mod-specific cameo availability still require validation.
