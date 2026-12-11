# Native threat selection migration (2026-12-11)
Base: d327ccc888d626527e605f637ecdd13c77174519. Reference-only findings, not a retail executable probe. Retail executable SHA-256 and side effects not verified in this turn.

User contract: Guard, Area Guard, Attack and native AttackMove use original threat admission and original selection/ranking; only enhanced move-attack uses custom value/effectiveness ranking, still with the original threat gate. Explicit object/ground commands are not autonomous acquisition. Magnetic beam mode does not change acquisition authority. Guard must not chase outside weapon range even if a mod has GuardRange. Area Guard pursuit remains bounded by original area logic.

References:
- https://github.com/Phobos-developers/YRpp/blob/master/TechnoClass.h — GreatestThreat virtual (base 0x6F8DF0), CanAutoTargetObject (0x6F7CA0) with threat mask, class flags, distance, candidate, score out, additional context and source coords.
- https://github.com/YuriPlanet/vera20k/blob/main/src/sim/combat/greatest_threat.rs — native expanding rings, per-cell candidate ordering, early returns, native score at 0x70CD10. Reimplementation evidence, not an executable verification.
- https://github.com/YuriPlanet/vera20k/blob/main/src/sim/combat/threat_range.rs — guard literal mask 1, area guard 2, Hunt 0, Foot wrapper may coerce mask and clear latch; do not assume scan is read-only.
- https://github.com/YuriPlanet/vera20k/blob/main/src/sim/combat/threat_mask.rs — per-class weapon mask, flags, class rewrites.

Rejected: ThreatPosed>0, armed flag, price or Verses alone are not proof of native admission. Sorting all candidates by a replicated score does not reproduce native ring traversal, tie or early return behavior. Calling a native full scan per candidate or from Host/off-thread is not acceptable. SEH does not establish side-effect safety.

First commit: target_selection_policy.h and target_selection_policy.cpp define source, tri-state threat evidence, ranking authority, range admission and manual exemptions. They are not connected to production yet.
Remaining: verify retail binary identity, candidate ABI and masks/zone context, mutation behavior, native winner source, and guard range / launcher semantics. Integrate source tags, bounded Runtime sampling, native candidate proof, shared snapshot, final live admission, first-shot paths for pure Drop and launchers. Preserve incomplete observations and manual revisions. Add end-to-end fixtures for all stances and all magnetic modes, launchers, civilian/ineligible targets, and native/advanced move-attack. No new native query or Hook is enabled by these commits.
