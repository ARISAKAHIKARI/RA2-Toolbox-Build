"""Guard the default game-core lease and every Runtime-owned worker entry."""
from pathlib import Path

root = Path(__file__).resolve().parents[1] / "source"
shared = root.parent.parent / "shared" / "source"
runtime = root.parent.parent / "game_runtime" / "source" / "runtime.cpp"

main_text = (root / "main.cpp").read_text(encoding="utf-8")
host_text = (root / "game_core_isolation_host.h").read_text(encoding="utf-8")
win_text = (shared / "game_core_isolation_win.h").read_text(encoding="utf-8")
runtime_text = runtime.read_text(encoding="utf-8")

assert 'value(L"Performance",L"GameCoreIsolation",1)' in main_text
assert "gameCoreIsolation.attach(pid,gameThread)" in main_text
assert "gameCoreIsolation.reset()" in main_text
assert "coreLease.maintain(controllerID,controller)" in runtime_text
assert "coreLease.maintain(controllerID,controller,true)" in runtime_text

# Host excludes the reserved core, but only restores a process mask it still owns.
assert "SetProcessAffinityMask(GetCurrentProcess(),host&~best)" in host_text
assert "current==appliedHost_" in host_text
assert "SetProcessAffinityMask(GetCurrentProcess(),originalHost_)" in host_text

# Runtime pins only the game thread, keeps an owner handle for recovery, and
# refuses unsupported processor topologies instead of guessing a CPU layout.
assert "SetThreadAffinityMask(thread_,mask)" in win_text
assert "WaitForSingleObject(owner_,0)" in win_text
assert "GetActiveProcessorGroupCount()==1&&GetActiveProcessorCount(0)<=32" in win_text
assert "if(!restore())return" in win_text

# All persistent Runtime worker entry points must move to the background mask.
for name in (
    "world_frame_async_win.h",
    "world_frame_command_worker_win.h",
    "world_frame_display_worker_win.h",
):
    source = (shared / name).read_text(encoding="utf-8")
    assert "coreisolation::applyRuntimeWorker();" in source, name

print("PASS default game-core isolation, ownership-safe restoration and Runtime worker affinity")
