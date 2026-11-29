"""Audit original aircraft waypoint decisions without changing Runtime or game code.

Requires an owner-supplied reference game executable and a DLL matching the
existing native fixture ABI. All calls execute in Unicorn, never in a live
game. The synthetic world is not complete gameplay. Any incomplete, stubbed
or faulted path is reported, not treated as proof of a native action.
"""
import argparse
import hashlib
import importlib.util
import json
import struct
from pathlib import Path

from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_WRITE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EIP, UC_X86_REG_ESP

HERE = Path(__file__).resolve().parent
# YRpp ObjectClass MouseOverCell/MouseOverObject precede one another in
# the vtable; the project's existing object query uses +0x74.
CELL_QUERY, OBJECT_QUERY = 0x70, 0x74
DISPLAY, DECIDE_ACTION = 0x87F7E8, 0x692610
AIR_TYPE_VTABLE, AIR_VTABLE = 0x7E2868, 0x7E22A4
AIR_GATE_SLOT = 0x7E2908
AIR_GATE_REFERENCE = 0x41CB50
ACTION_NAMES = {0:'None', 1:'Move', 2:'NoMove', 3:'Enter', 5:'Attack',
                7:'Select', 26:'GuardArea', 42:'PlaceWaypoint',
                44:'EnterWaypointMode', 45:'FollowWaypoint',
                46:'SelectWaypoint', 47:'LoopWaypointPath',
                48:'DragWaypoint', 49:'AttackWaypoint',
                50:'EnterWaypoint', 51:'PatrolWaypoint',
                52:'AreaAttack', 58:'SelectNode',
                62:'AttackMoveNav', 63:'AttackMoveTar'}

def load_fixture(game, dll):
    spec = importlib.util.spec_from_file_location('air_native_fixture', HERE/'entry_runtime_regression.py')
    m = importlib.util.module_from_spec(spec)
    m.fixture_paths = [game, dll]
    spec.loader.exec_module(m)
    # Never use the existing fake ground MouseOverObject outcomes as a
    # reference for native action classification.
    for address in (0x51E3B0, 0x73FD50):
        hook = m.native_stub_hooks.pop(address, None)
        if hook is not None:
            m.u.hook_del(hook)
    return m

def setup(m, actor_kind, planning):
    if actor_kind == 'air':
        typ = m.alloc(0x2000)
        m.w(typ, AIR_TYPE_VTABLE)
        actor = m.obj(AIR_VTABLE, typ, m.house, 40, selected=True)
        m.w(actor+0xAC, 0)
    else:
        actor = m.unit
    for obj in (m.unit, m.eng, m.building, m.enemyUnit):
        m.b(obj+0x83, obj == actor)
    m.vector(0xA8ECB8, [actor])
    m.vector(0xA8EC78, [m.unit, m.eng, m.building, m.enemyUnit] + ([actor] if actor_kind == 'air' else []))
    m.b(DISPLAY+0x11B3, planning)
    m.b(0xAC4CF4, planning)
    m.vector(0xAC4C78, [])
    m.vector(0xAC4B30, [])
    m.vector(0xAC4C18, [])
    m.vector(0xAC4C98, [])
    cell = m.alloc(4)
    m.u.mem_write(cell, struct.pack('<hh', 20, 30))
    return actor, cell

def run_case(game, dll, actor_kind, planning, hover, query, flag):
    row = dict(actor=actor_kind, planning=bool(planning), hover=hover,
               query=query, input_flag=flag, status='BLOCKED')
    try:
        m = load_fixture(game, dll)
        actor, cell = setup(m, actor_kind, planning)
        target = {'empty':0, 'enemy':m.enemyUnit, 'friendly':m.building}[hover]
        base = m.game.OPTIONAL_HEADER.ImageBase
        original = m.game.get_memory_mapped_image()
        stubbed = set()
        executed = {}
        writes = []
        gate_hits = []
        slot = m.r(AIR_GATE_SLOT)
        row['air_gate_slot_target'] = hex(slot)
        row['air_gate_reference_matches'] = slot == AIR_GATE_REFERENCE
        def trace(uc, address, size, data):
            if address in m.native_stub_hooks or address == 0x4068E0:
                stubbed.add(address)
            if address == slot:
                gate_hits.append(address)
            if base <= address and address+size <= base+len(original):
                executed[address] = max(executed.get(address,0),size)
            else:
                stubbed.add(address)
        def write(uc, access, address, size, value, data):
            if not (m.STACK-0x100000 <= address and address+size <= m.STACK+0x20000):
                writes.append((hex(address),size))
        m.u.hook_add(UC_HOOK_CODE, trace)
        m.u.hook_add(UC_HOOK_MEM_WRITE, write)
        if query == 'display':
            entry, this, args = DECIDE_ACTION, DISPLAY, (cell,target,flag)
        elif query == 'actor_object':
            entry, this, args = m.r(m.r(actor)+OBJECT_QUERY), actor, (target,flag)
        else:
            entry, this, args = m.r(m.r(actor)+CELL_QUERY), actor, (cell,flag,0)
        row['entry'] = hex(entry)
        try:
            m.run(entry,args,this)
            action = m.u.reg_read(UC_X86_REG_EAX)
            row['action'] = action
            row['action_name'] = ACTION_NAMES.get(action,'Other')
            row['status'] = 'OBSERVED_STUBBED' if stubbed else 'OBSERVED_NATIVE_PATH'
        except Exception as exc:
            row['error'] = str(exc)
            row['stop_eip'] = hex(m.u.reg_read(UC_X86_REG_EIP))
        finally:
            spans = []
            for at,size in sorted(executed.items()):
                end = at+size
                if spans and at <= spans[-1][1]:
                    spans[-1] = (spans[-1][0],max(spans[-1][1],end))
                else:
                    spans.append((at,end))
            row['executed_code'] = [
                dict(address=hex(at),bytes=end-at,
                     sha256=hashlib.sha256(original[at-base:end-base]).hexdigest())
                for at,end in spans
            ]
            row['fixture_boundaries'] = [hex(at) for at in sorted(stubbed)]
            row['non_stack_writes'] = writes
            row['air_gate_hits'] = len(gate_hits)
    except Exception as exc:
        row['error'] = str(exc)
    return row

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('game')
    p.add_argument('dll')
    p.add_argument('--output', required=True)
    a = p.parse_args()
    rows = []
    for actor in ('ground','air'):
        for planning in (0,1):
            for hover in ('empty','enemy','friendly'):
                for flag in (0,1):
                    for query in ('display','actor_cell' if hover=='empty' else 'actor_object'):
                        row = run_case(a.game,a.dll,actor,planning,hover,query,flag)
                        rows.append(row)
                        print(actor,planning,hover,query,flag,row['status'],row.get('action_name',row.get('error','')),flush=True)
    output = dict(scope=__doc__, reference_sha256=hashlib.sha256(Path(a.game).read_bytes()).hexdigest(),
                  fixture_dll_sha256=hashlib.sha256(Path(a.dll).read_bytes()).hexdigest(),
                  cases=rows, qualification='Observed paths only. No production whitelist, attack-event mapping, force-key or loop behavior is certified by this report.')
    Path(a.output).write_text(json.dumps(output,indent=2)+'\n',encoding='utf-8')
    return 0 if any(row['status']=='OBSERVED_NATIVE_PATH' for row in rows) else 2

if __name__ == '__main__':
    raise SystemExit(main())
