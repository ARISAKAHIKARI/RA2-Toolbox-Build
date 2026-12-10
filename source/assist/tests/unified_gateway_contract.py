"""Static safety invariants for the unified command gateway (not an ABI test)."""
from pathlib import Path
root=Path(__file__).resolve().parents[1]/'source'
bridge=(root/'bridge.cpp').read_text(encoding='utf-8')
input_hooks=(root/'native_input_hooks.h').read_text(encoding='utf-8')
cs_hooks=(root/'auto_cs_bridge.h').read_text(encoding='utf-8')
policy=(root/'hook_policy.h').read_text(encoding='utf-8')
load=(root/'autoload_bridge.h').read_text(encoding='utf-8')
native=(root/'native_orders_bridge.h').read_text(encoding='utf-8')
coop=(root/'cooperative_bridge.h').read_text(encoding='utf-8')
ui=(root/'main.cpp').read_text(encoding='utf-8')
protocol=(root/'protocol.h').read_text(encoding='utf-8')
reader=(root/'../../external_reader/source/process_discovery.h').read_text(encoding='utf-8')
# The wire version moves on every ABI update; asserting an obsolete fixed
# numeric value makes a command-safety regression meaningless.
assert 'Version=' in protocol
assert 'AssistProtocolInfo[2]={Version,sizeof(Shared)}' in bridge
assert 'MappingPrefixValue' in bridge
assert bridge.count('static bool nativeMission(')==1
assert 'static bool nativeObjectEvent(' in bridge
assert 'static bool nativeProduceEvent(' in bridge
assert 'submitProvenMission(house,infantry,7,0,vehicle,0x34' in load
assert 'static bool submitProvenMission(' in bridge
assert 'executionproof::verify(*proof' in bridge
assert 'executionproof::ordered(*proof' in bridge
assert 'static bool nativeMission(' not in native
assert 'if(nativeObjectEvent(' in (root/'pointer_bridge.h').read_text()
assert '++snap.queuedEvents' in bridge and 'snap.observedEvents+=missionObserver.pollWithIdentityReceipts(' in bridge
assert 'missionObserver.clear()' in bridge
assert 'unloadCount=0;' not in input_hooks and 'writeInputCodeGuarded' not in input_hooks
for body in (cs_hooks,policy):
    assert '(AutoCS|AdvancedInput|MagnetronInput|CustomCS|AutoOreReturn)' not in body
assert '(NativeOrders|CustomCS|AutoOreReturn)' not in input_hooks
assert 'if(!scan.best.pid)' in ui
assert 'if(!scan.best.pid)' in (root/'../../unit_monitor/source/main.cpp').read_text(encoding='utf-8')
assert 'result.uniqueWindowless=ids.size()==1;' in reader
assert 'snap.bridgeStatus' in ui and 'snap.readStatus' in ui
assert 'DirectProduce",0)' in ui
assert 'gateway::validate(ctx,intent,3500)' in bridge
assert 'actorFrameArbiter.record(' in bridge
assert 'recordReceipt(receipt)' in bridge
assert 'eventdelivery::mayQueue(get<int>(0xA8B238))' in bridge
assert 'resetRepairBatch()' in bridge
assert 'manualRepairPending=manualRepairNeedsInput=false' in bridge
assert 'pendingRepairs.clear()' in bridge
print('PASS: one engine order gateway, passive PID reader, hook isolation, version separation and observed/queued telemetry')
