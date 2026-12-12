# Auto-load diagnosis and unbuildable cameo fallback (2026-12-12)

Base: 02ccdffbeefd402bd3da2cc6ccdaae44d8b2582a (main).

## Auto-load diagnosis
The supplied Runtime log shows the failing requests had one selected passenger and one selected carrier, but pickupOptions=0. The existing UI exposes two independent opt-ins: AutoBoardPickupSelected ("车和步兵双向会合") enables a selected pair to reserve a rendezvous when native CanEnter is not yet true; AutoBoardPickupVehiclesOnly ("只框载具也接人") lets a selected carrier search for unselected infantry. Neither was enabled in the captured requests. With both off, AutoBoard only attempts native Enter and correctly leaves a pair unassigned if the engine does not currently permit boarding. The code behavior is intentionally preserved rather than silently changing task ownership. The UI now explains the two modes directly below the toggles. If the user intended vehicle-only pickup, they should enable the second option; for selected pairs, enable the first.

## Cameos
The shared disk Rules/Art resolver now treats Art Cameo=NONE as a missing direct icon during forecast/display fallback and follows that section's own Image alias. If no Image alias exists, explicit NONE remains empty and does not fall through to an unrelated native image. Both the unit-monitor statistics panel and construction reservation panel use this shared disk catalogue path. This does not fabricate a new icon when neither a cameo nor an Art Image alias provides one.

## Regression
- Cameo catalogue tests cover explicit NONE with and without a valid Image alias.
- Unit cameo decoder test proves an unbuildable type can decode the alias fallback without reading an unpublished TypeClass pointer.
- Native policy workflow runs cameo and UI regression tests; matched Windows Update workflow watches these source paths.

No AutoBoard runtime behavior, Hook, shared-memory/IPC ABI, or Host sampling changes. Real-game mod-specific cameo availability still requires validation.
