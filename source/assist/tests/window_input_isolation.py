"""Production source guardrails for cosmetic window operations.

This is a source-contract check, not a measurement of real Windows latency.
"""
from pathlib import Path
root=Path(__file__).resolve().parents[2]
runtime=(root/'game_runtime/source/runtime.cpp').read_text()
post=runtime.split('LRESULT CALLBACK GameRuntimePostHook(int code,WPARAM wp,LPARAM lp){',1)[1]
assert post.index('->message!=WM_SETCURSOR')<post.index('RuntimeFPScope fp')
assert post.index('return CallNextHookEx')<post.index('RuntimeFPScope fp')
cursor=(root/'cursor/source/hide.cpp').read_text().split('void CursorRuntimePost(int code,WPARAM wp,LPARAM lp){',1)[1]
assert cursor.index('->message!=WM_SETCURSOR')<cursor.index('fxsave fx')
host=(root/'shared/source/host_game_input.h').read_text()
refresh=host.split('inline bool refreshCursor(',1)[1].split('inline ClickResult clickPair',1)[0]
assert 'SendNotifyMessageW' in refresh and 'SendMessageTimeout' not in refresh
assert 'thread==GetCurrentThreadId()' in refresh and 'foreground!=pid' in refresh
stack=(root/'shared/source/overlay_stack.h').read_text()
audit=stack.split('inline BOOL keepAbove(',1)[1].split('inline BOOL keepAbovePassive(',1)[0]
assert audit.index('if(passive&&!force&&checked')<audit.index('std::vector<Entry> visible')
assert 'DWORD(now-checkedAt)<250' in audit
assert 'return keepAbove(GetForegroundWindow(),!ordered,true);' in stack
comp=(root/'shared/source/overlay_compositor.h').read_text()
assert 'bounds.right-bounds.left!=current.width' in comp and 'bounds.bottom-bounds.top!=current.height' in comp
assert 'else overlaystack::keepAbovePassive(GetForegroundWindow());' in comp
print('PASS cosmetic cursor refresh is asynchronous, unrelated WndProc traffic bypasses Runtime, passive Z-order audit is shared and GPU placement is change-only')
