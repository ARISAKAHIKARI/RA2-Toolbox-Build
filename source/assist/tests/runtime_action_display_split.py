"""Source contract for independent Runtime command and display publications."""
from pathlib import Path

source_root = Path(__file__).resolve().parents[2]
assist = source_root / "assist" / "source"
shared = source_root / "shared" / "source"
external = source_root / "external_reader" / "source"

policy = (assist / "compute_policy.h").read_text(encoding="utf-8")
protocol = (assist / "protocol.h").read_text(encoding="utf-8")
main = (assist / "main.cpp").read_text(encoding="utf-8-sig")
runtime = (assist / "world_frame_runtime.h").read_text(encoding="utf-8")
bridge = (assist / "bridge.cpp").read_text(encoding="utf-8")
planner = (assist / "runtime_planner_bridge.h").read_text(encoding="utf-8")
transport = (shared / "world_frame_transport.h").read_text(encoding="utf-8")
reader = (external / "process_reader.h").read_text(encoding="utf-8")
display_worker = (shared / "world_frame_display_worker_win.h").read_text(encoding="utf-8")
worker = (shared / "world_frame_command_worker_win.h").read_text(encoding="utf-8")

# Every feature that can produce an order or mutate game state belongs to Runtime.
assert "constexpr uint32_t Fixed=All;" in policy
assert "computeRequested=compute::Fixed,computeApplied=compute::Fixed" in protocol
assert "p.drop=extra.magnetronDrop&&!compute::inside(shared->computeApplied,compute::MagnetronDrop)" in main
assert "p.observeDrop=extra.magnetronDrop&&!compute::inside(shared->computeApplied,compute::MagnetronDrop)" in main
assert "runtimeActionSampling" in main
assert "shared->computeApplied!=compute::All||runtimeActionSampling" in main
assert "static bool commandRosterReady()" in bridge
assert "return indexedFrame==snap.frame&&indexedCount>=0" in bridge
assert "static void indexWorld(int frame)" in bridge
assert "readLiveWorld(pointer+0x10,&observed,sizeof observed)" in bridge
assert "indexedFrame!=frame||!commandRosterReady()" in planner
assert "runtimeActionDemand" in bridge
assert "runtimeFrameDemand||sh->planRequest!=sh->planAck" in bridge

# Command capture is synchronous in Runtime by default; the optional worker is
# a benchmark seam only. The publisher thread transports immutable bytes only.
assert "RA2TOOLBOX_ASYNC_COMMAND_CAPTURE" in worker
assert "GetEnvironmentVariableA" in worker
assert "const bool asyncCommand=!boundaryOnly&&worldFrameCommandWorker.enabled()" in runtime
assert "using WorldFramePublication=worldframe::AsyncPublisher<>" in runtime
assert "worldframe::CaptureGraph<Live>capture(" in runtime
assert "No production synchronous full-graph path exists" not in runtime
assert "if(boundaryOnly){" in runtime
assert runtime.index("if(boundaryOnly){") < runtime.index("worldframe::CaptureGraph<Live>capture(")

# Display consumers only acquire independent Runtime publications.
assert "worldClient_->acquireDisplay(match,worldDemand_" in reader
assert "worldClient_->visual(frame,worldDemand_" not in reader
assert "DisplaySlots=3" in transport
assert "copy.data[active].pages()" in transport
assert "writer.publishViewport(frame)" in display_worker
assert "sampler->prepareDisplay(*prepared,options,true)" in display_worker

print("PASS Runtime action / display publication split contract")
