"""Opt-in, offline original-engine experiment. No running game is attached.

Run from a compatible VERA20K checkout with its native oracle inputs:
  python /path/to/verify_move_opportunity_fire.py --vera /path/to/vera20k --output result.json

The first fixture uses the reference MTNK/Drive world (not HTNK parity).
Three independent native worlds compare continuing without an event, issuing
Move with the unchanged destination and a new target, and ordinary Attack.
No game state is patched to force a pass. The fixture supplies a second House
and target at placement, as in action_lines.attack_prerequisites.
"""
import argparse
import json
import struct
import sys
from pathlib import Path

def words(*values):
    return struct.pack("<" + "I" * len(values), *values)

def run_case(mode, goal, enemy_cell, warmup, follow, previous_cell=None):
    from tools.spatial_oracle.anytown_damage import mission, mtnk_attack as base
    from tools.spatial_oracle.object_flight_height import initialize_object_scalars

    q = mission.Mission()
    m, u = q.m, q.u
    initialize_object_scalars(u, m.invoke)
    q.setup(stop_after_placement=True)
    for filename, path in base.layers():
        if not path.exists():
            continue
        selected, _ = base.lexical(path.read_bytes(), {"ElevationModel"})
        m.rules_cache(selected)
        m.invoke(0x66D150, q.rules, (base.RULES,))
    assert q.placement_result & 255
    enemy = m.alloc(0x16000)
    u.mem_write(enemy + 0x30, words(1, q.country))
    for off in (0x188, 0x1A8):
        u.mem_write(enemy + off, struct.pack("<d", 1.0))
    for off in (0x5514, 0x5564):
        u.mem_write(enemy + off + 4, words(m.alloc(4096), 1024))
    u.mem_write(enemy + 0x5788, words(2))
    u.mem_write(q.house + 0x5788, words(1))
    houses = m.alloc(8)
    u.mem_write(houses, words(q.house, enemy))
    u.mem_write(0xA8022C, words(houses))
    def place_enemy(cell):
        target = m.alloc(0x1000)
        q.phase = "setup"
        m.invoke(0x7353C0, target, (q.typ, 0))
        for off in (0x21C, 0x14C):
            u.mem_write(target + off, words(enemy))
        target_coord = m.alloc(12)
        m.invoke(0x486840, q.resident.ptrs[cell], (target_coord,))
        q.phase = "target_placement"
        assert m.invoke(0x737BA0, target, (target_coord, 0x80)) & 255, "Enemy placement failed"
        return target
    target = place_enemy(enemy_cell)
    previous_target = place_enemy(previous_cell) if previous_cell is not None else None
    actor_id, target_id = m.read32(q.src + 0x10), m.read32(target + 0x10)
    goal_ptr = q.resident.ptrs[goal]
    # The shared fixture's shot list can include another unit firing. Observe
    # the native Unit::Fire entry and its successful bullet return separately,
    # without changing any original-engine state.
    from unicorn import UC_HOOK_CODE
    from unicorn.x86_const import UC_X86_REG_ECX, UC_X86_REG_ESP, UC_X86_REG_EAX
    source_shots = []
    active_fire = [None]
    def observe_fire(uc, address, size, data):
        if address == 0x741340:
            actor = uc.reg_read(UC_X86_REG_ECX)
            target_arg = m.read32(uc.reg_read(UC_X86_REG_ESP) + 4)
            active_fire[0] = (actor, target_arg)
        elif address == 0x7413D3:
            if active_fire[0] and active_fire[0][0] == q.src:
                source_shots.append(dict(frame=q.frame, target=active_fire[0][1],
                                         bullet=uc.reg_read(UC_X86_REG_EAX)))
            active_fire[0] = None
    u.hook_add(UC_HOOK_CODE, observe_fire, begin=0x741340, end=0x741340)
    u.hook_add(UC_HOOK_CODE, observe_fire, begin=0x7413D3, end=0x7413D3)
    event = m.alloc(0x70)
    def send(mission_id, attack, destination):
        q.phase = "command_" + mode
        args = (0, actor_id, 0x34, mission_id,
                target_id if attack else 0, 0x34 if attack else 0,
                goal[0] + 1000 * goal[1] if destination else 0,
                0xB if destination else 0, 0, 0)
        m.invoke(0x4C6860, event, args)
        record = bytes(u.mem_read(event, 0x6F)).hex()
        m.invoke(0x4C6CB0, event)
        return {"args": args, "record": record}
    def snapshot():
        p = q.src
        loco = m.read32(p + 0x674) - 4
        state = q.state()
        state.update(nav=m.read32(p + 0x5A4),
                     aux=m.read32(p + 0x5A0),
                     nav_queue=m.read32(p + 0x598),
                     target_ptr=m.read32(p + 0x2B4),
                     passive=u.mem_read(p + 0x50C, 1)[0],
                     mega=base.i32(u, p + 0x5C4),
                     force=u.mem_read(p + 0x1F8, 1)[0],
                     drive_destination=base.xyz(u, loco + 0x34),
                     drive_head=base.xyz(u, loco + 0x40),
                     drive_storage=bytes(u.mem_read(loco, 0x70)).hex(),
                     shots=len(source_shots),
                     target_health=base.i32(u, target + 0x6C))
        return state

    initial = snapshot()
    first = send(2, False, True)
    def valid_start(rows):
        if len(rows) < 2:
            return False
        before = rows[-1]
        if not (before["position"] != rows[-2]["position"]
                and before["mission"] == 2 and before["nav"] == goal_ptr
                and before["mega"] != 29 and not before["force"]):
            return False
        if previous_target is None:
            return not before["target_ptr"]
        return before["target_ptr"] == previous_target and before["passive"] == 1
    pre = []
    for _ in range(warmup):
        q.tick()
        pre.append(snapshot())
        # Observe an established Move, and for the replacement experiment
        # require a genuinely acquired *different* native passive target.
        if valid_start(pre):
            break
    before = snapshot()
    if not valid_start(pre):
        return dict(mode=mode, status="inconclusive",
                    reason="No matching native Move/target provenance during warmup",
                    initial=initial, first_event=first, before=before, pre=pre)
    event_start = len(q.events)
    shot_start = len(source_shots)
    issued = None
    if mode == "combined_move":
        issued = send(2, True, True)
    elif mode == "attack_only":
        issued = send(1, True, False)
    immediate = snapshot()
    after = []
    for _ in range(follow):
        q.tick()
        row = snapshot()
        # Mission.tick records its native Logic frame, then increments Frame
        # and drains retired objects. Match Fire against the pre-increment
        # Logic frame, not the later snapshot's clock.
        row["logic_frame"] = q.frames[-1]["state"]["frame"]
        after.append(row)
    advanced = any(row["position"] != before["position"] for row in after)
    new_shots = source_shots[shot_start:]
    requested_shots = [shot for shot in new_shots if shot["target"] == target and shot["bullet"]]
    moving_requested_shots = moving_shots(immediate, after, requested_shots, goal_ptr, target)
    result = dict(mode=mode, status="observed", initial=initial, first_event=first,
                  before=before, issued=issued, immediate=immediate, after=after,
                  destination_preserved=immediate["nav"] == goal_ptr,
                  drive_destination_unchanged=immediate["drive_destination"] == before["drive_destination"],
                  drive_head_unchanged=immediate["drive_head"] == before["drive_head"],
                  drive_storage_unchanged=immediate["drive_storage"] == before["drive_storage"],
                  target_assigned=immediate["target_ptr"] == target,
                  continued_motion=advanced, fired=bool(new_shots),
                  fired_at_requested_target=bool(requested_shots),
                  fired_at_requested_target_on_move=bool(moving_requested_shots),
                  source_shots=new_shots,
                  passive_mark_after_assignment=immediate["passive"],
                  move_and_target_observed=any(row["mission"] == 2 and row["target_ptr"] == target
                                               and row["position"] != before["position"] for row in after),
                  events=q.events[event_start:])
    import hashlib
    result["original_text_unchanged"] = hashlib.sha256(bytes(u.mem_read(0x401000, 0x3E0000))).hexdigest() == q.resident.code_hash
    assert result["original_text_unchanged"]
    return result

def moving_shots(immediate, after, shots, goal_ptr, target):
    moving_frames = {row["logic_frame"] for previous, row in zip([immediate] + after, after)
                     if row["mission"] == 2 and row["nav"] == goal_ptr
                     and row["target_ptr"] == target
                     and row["position"] != previous["position"]}
    return [shot for shot in shots if shot["frame"] in moving_frames
            and shot["target"] == target and shot["bullet"]]

def assess(rows):
    """Never interpret completion of the oracle as acceptance of its hypothesis."""
    cases = {row["mode"]: row for row in rows}
    if set(cases) != {"control", "combined_move", "attack_only"} or any(
            row["status"] != "observed" for row in cases.values()):
        return "inconclusive"
    if not all(row.get("original_text_unchanged") for row in cases.values()):
        return "inconclusive"
    control, combined, attack = (cases[key] for key in
                                 ("control", "combined_move", "attack_only"))
    # The two events must start from the same native mission and position.
    # Per-VM pointer values are not used to compare independent worlds.
    fields = ("frame", "mission", "queued", "position", "health", "rearm", "passive", "mega")
    for row in (combined, attack):
        if any(control["before"].get(key) != row["before"].get(key) for key in fields):
            return "inconclusive"
    if not control.get("continued_motion") or not attack.get("target_assigned"):
        return "inconclusive"
    if attack.get("move_and_target_observed") and attack.get("destination_preserved"):
        return "inconclusive"
    if not all(combined.get(key) for key in (
            "target_assigned", "destination_preserved", "continued_motion",
            "drive_destination_unchanged", "drive_head_unchanged",
            "move_and_target_observed", "fired_at_requested_target_on_move")):
        return "not_demonstrated"
    # A passing mechanism result is not production acceptance: expiry, burst,
    # waypoint and multi-peer behavior still need their separate fixtures.
    return "combined_move_mechanism_observed"

def self_test():
    before = dict(frame=10, mission=2, queued=-1, position=[1, 2, 3],
                  health=400, rearm=[0, 0], passive=0, mega=-1)
    common = dict(status="observed", before=before, original_text_unchanged=True,
                  continued_motion=True)
    control = dict(common, mode="control")
    attack = dict(common, mode="attack_only", target_assigned=True)
    combined = dict(common, mode="combined_move", target_assigned=True,
                    destination_preserved=True, drive_destination_unchanged=True,
                    drive_head_unchanged=True, move_and_target_observed=True,
                    fired_at_requested_target_on_move=True)
    def outcome(**changes):
        return assess([control, dict(combined, **changes), attack])
    assert outcome() == "combined_move_mechanism_observed"
    assert outcome(fired_at_requested_target_on_move=False, fired=True) == "not_demonstrated"
    assert outcome(destination_preserved=False) == "not_demonstrated"
    assert outcome(drive_head_unchanged=False) == "not_demonstrated"
    assert outcome(status="inconclusive") == "inconclusive"
    assert outcome(before=dict(before, frame=11)) == "inconclusive"
    assert outcome(original_text_unchanged=False) == "inconclusive"
    initial = dict(position=[1, 2, 3])
    row = dict(position=[2, 2, 3], mission=2, nav=7, target_ptr=9,
               frame=11, logic_frame=10)
    fired = dict(frame=10, target=9, bullet=1)
    assert moving_shots(initial, [row], [fired], 7, 9) == [fired]
    assert not moving_shots(initial, [row], [dict(fired, frame=11)], 7, 9)
    assert not moving_shots(initial, [dict(row, position=initial["position"])], [fired], 7, 9)
    assert not moving_shots(initial, [dict(row, mission=1)], [fired], 7, 9)
    assert not moving_shots(initial, [row], [dict(fired, target=8)], 7, 9)
    print("PASS opportunity-fire result classifier and native Logic frame alignment (synthetic; no native execution)")
    return 0

def main():
    if sys.argv[1:] == ["--self-test"]:
        return self_test()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vera", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--goal", type=int, nargs=2, default=(87, 53))
    parser.add_argument("--enemy", type=int, nargs=2, default=(87, 52))
    parser.add_argument("--previous-enemy", type=int, nargs=2,
                        help="Second enemy; require a genuine passive target on it before replacement")
    parser.add_argument("--warmup", type=int, default=90)
    parser.add_argument("--follow", type=int, default=90)
    args = parser.parse_args()
    sys.path.insert(0, str(args.vera.resolve()))
    previous_cell = tuple(args.previous_enemy) if args.previous_enemy is not None else None
    if previous_cell is not None and previous_cell == tuple(args.enemy):
        parser.error("previous enemy and requested enemy must occupy distinct cells")
    rows = []
    for mode in ("control", "combined_move", "attack_only"):
        try:
            rows.append(run_case(mode, tuple(args.goal), tuple(args.enemy), args.warmup, args.follow, previous_cell))
        except Exception as exc:
            rows.append(dict(mode=mode, status="error", error=repr(exc)))
    payload = dict(schema="ra2toolbox.opportunity-fire-oracle.v1", fixture="VERA20K MTNK",
                   goal=args.goal, enemy=args.enemy, previous_enemy=args.previous_enemy,
                   scenario="replace_native_passive" if previous_cell is not None else "first_acquisition",
                   cases=rows, assessment=assess(rows))
    args.output.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    for row in rows:
        print(row["mode"], row["status"], row.get("reason", row.get("error", "")))
    print("assessment:", payload["assessment"])
    # A mechanism observation still does not establish production acceptance.
    return 0 if payload["assessment"] == "combined_move_mechanism_observed" else 1

if __name__ == "__main__":
    raise SystemExit(main())
