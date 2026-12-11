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

def run_case(mode, goal, enemy_cell, warmup, follow):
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
    target = m.alloc(0x1000)
    q.phase = "setup"
    m.invoke(0x7353C0, target, (q.typ, 0))
    for off in (0x21C, 0x14C):
        u.mem_write(target + off, words(enemy))
    target_coord = m.alloc(12)
    m.invoke(0x486840, q.resident.ptrs[enemy_cell], (target_coord,))
    q.phase = "target_placement"
    assert m.invoke(0x737BA0, target, (target_coord, 0x80)) & 255, "Enemy placement failed"
    actor_id, target_id = m.read32(q.src + 0x10), m.read32(target + 0x10)
    goal_ptr = q.resident.ptrs[goal]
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
                     shots=len(q.shots),
                     target_health=base.i32(u, target + 0x6C))
        return state

    initial = snapshot()
    first = send(2, False, True)
    pre = []
    for _ in range(warmup):
        q.tick()
        pre.append(snapshot())
        # Only test an actual, unretained Move with the original destination
        # after it has visibly advanced. Do not force the actor into this state.
        if (len(pre) >= 2 and pre[-1]["position"] != pre[-2]["position"]
                and pre[-1]["mission"] == 2 and pre[-1]["nav"] == goal_ptr
                and pre[-1]["mega"] != 29 and not pre[-1]["force"]):
            break
    before = snapshot()
    established = (len(pre) >= 2 and before["position"] != pre[-2]["position"]
                   and before["mission"] == 2 and before["nav"] == goal_ptr
                   and before["mega"] != 29 and not before["force"])
    if not established or before["target_ptr"] == target:
        return dict(mode=mode, status="inconclusive", reason="No distinct target during established Move",
                    initial=initial, first_event=first, before=before, pre=pre)
    event_start = len(q.events)
    issued = None
    if mode == "combined_move":
        issued = send(2, True, True)
    elif mode == "attack_only":
        issued = send(1, True, False)
    immediate = snapshot()
    after = []
    for _ in range(follow):
        q.tick()
        after.append(snapshot())
    advanced = any(row["position"] != before["position"] for row in after)
    observed_shot = any(row["shots"] > before["shots"] for row in after)
    result = dict(mode=mode, status="observed", initial=initial, first_event=first,
                  before=before, issued=issued, immediate=immediate, after=after,
                  destination_preserved=immediate["nav"] == goal_ptr,
                  drive_destination_unchanged=immediate["drive_destination"] == before["drive_destination"],
                  drive_head_unchanged=immediate["drive_head"] == before["drive_head"],
                  drive_storage_unchanged=immediate["drive_storage"] == before["drive_storage"],
                  target_assigned=immediate["target_ptr"] == target,
                  continued_motion=advanced, fired=observed_shot,
                  passive_mark_after_assignment=immediate["passive"],
                  move_and_target_observed=any(row["mission"] == 2 and row["target_ptr"] == target
                                               and row["position"] != before["position"] for row in after),
                  events=q.events[event_start:])
    import hashlib
    result["original_text_unchanged"] = hashlib.sha256(bytes(u.mem_read(0x401000, 0x3E0000))).hexdigest() == q.resident.code_hash
    assert result["original_text_unchanged"]
    return result

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--vera", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--goal", type=int, nargs=2, default=(87, 53))
    parser.add_argument("--enemy", type=int, nargs=2, default=(87, 52))
    parser.add_argument("--warmup", type=int, default=90)
    parser.add_argument("--follow", type=int, default=90)
    args = parser.parse_args()
    sys.path.insert(0, str(args.vera.resolve()))
    rows = []
    for mode in ("control", "combined_move", "attack_only"):
        try:
            rows.append(run_case(mode, tuple(args.goal), tuple(args.enemy), args.warmup, args.follow))
        except Exception as exc:
            rows.append(dict(mode=mode, status="error", error=repr(exc)))
    payload = dict(schema="ra2toolbox.opportunity-fire-oracle.v1", fixture="VERA20K MTNK",
                   goal=args.goal, enemy=args.enemy, cases=rows)
    args.output.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    for row in rows:
        print(row["mode"], row["status"], row.get("reason", row.get("error", "")))
    # Capturing a result is not acceptance of the production event path.
    return 0 if all(row["status"] == "observed" for row in rows) else 1

if __name__ == "__main__":
    raise SystemExit(main())
