"""Host GPU admission contract; not a live game presentation measurement."""
from pathlib import Path
root=Path(__file__).resolve().parents[2]
s=(root/'shared/source/gpu_compositor.h').read_text()
assert 'WaitForSingleObject(frameReady_,0)' in s
assert 'GetFrameLatencyWaitableObject()' in s and 'CloseHandle(frameReady_)' in s
p=s.split(' bool present(HWND window',1)[1]
assert p.index('if(!admit())')<p.index('SharedReads reads')<p.index('ClearRenderTargetView')
assert p.index('Present(0,DXGI_PRESENT_DO_NOT_WAIT)')<p.index('admitted_=false;')
assert p.index('if(visualDirty_)')<p.index('composition_->Commit()')<p.index('visualDirty_=false;')
assert 'std::try_to_lock' in p and 'GPU frame not ready' in p
main=(root/'assist/source/main.cpp').read_text()
assert 'host-display-admission windowMs=' in main and 'scope=host-only' in main
print('PASS zero-timeout GPU admission before drawing, retained admission on skipped work, nonblocking present, change-only visual commit and Host-only counters')
