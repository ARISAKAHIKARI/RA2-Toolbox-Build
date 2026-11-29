# Aircraft waypoint action parity: separation of admission and native decision

Baseline: ac047cf (per-click append); typed event graph: 140ddff.

## Confirmed interfaces (fixed YRpp revision)

Reference: Phobos-developers/YRpp d9795546950fcc75a94325ffc83b44d16ec34ce2.

- [DisplayClass.h](https://github.com/Phobos-developers/YRpp/blob/d9795546950fcc75a94325ffc83b44d16ec34ce2/DisplayClass.h): DecideAction 0x692610, thiscall, CellStruct reference, ObjectClass pointer, DWORD whose exact meaning remains to be verified.
- [ObjectClass.h](https://github.com/Phobos-developers/YRpp/blob/d9795546950fcc75a94325ffc83b44d16ec34ce2/ObjectClass.h): MouseOverCell takes a CellStruct pointer, checkFog and ignoreForce; MouseOverObject takes an object pointer and ignoreForce. The existing GuardedEnterAction uses ignoreForce=true, so it is not a complete replacement for native physical-click classification.
- [GeneralDefinitions.h](https://github.com/Phobos-developers/YRpp/blob/d9795546950fcc75a94325ffc83b44d16ec34ce2/GeneralDefinitions.h): FollowWaypoint, SelectWaypoint, LoopWaypointPath, AttackWaypoint and PatrolWaypoint are separate Action values. Do not infer connection solely from matching a cell coordinate.
- Existing research identifies the original AircraftType CanUseWaypoint false gate and native planning event append, connect and commit chain. This does not prove the full DisplayClass action decision after the gate, aircraft click dispatch payload, or aircraft arrival continuation.

## Implementation boundary

The direct aircraft path now stores exact expected MegaMission fields and the graph validator checks mission, target, destination, nearest reference and all tags. Existing ground Move behavior is preserved. Typed mixed-payload fixture is structural evidence only. No new live game entry, Hook, patch, PlanningMode write, attack decision, or PlanConnect admission was enabled.

The next production classifier must be driven by native decision results, including the physical modifiers, and native action-to-event payloads. Group-level DisplayClass and per-aircraft decisions must be compared. If eligibility rejects the high-level decision, only a separately verified downstream query may be used; no guessed mapping or blanket bypass. Existing node selection and suffix closure need independent native evidence.

Run the new bounded original-code probe with the owner's matching reference files:
```
python source/assist/tests/air_native_action_probe.py gamemd.exe GameRuntime.dll --output air-native-action.json
```

It records action values, executed original-code ranges and hashes, eligibility entry visits, non-stack writes, fixture boundaries and blocked paths for ground versus aircraft, planning on/off, ground/object hits and both observed flag inputs. It does not simulate the complete mouse release or prove native force-key/loop/attack semantics. The reference files are not present in the working environment; this probe has not been executed against a real reference image. Do not report production native parity as complete.
