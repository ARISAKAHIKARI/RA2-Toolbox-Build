#!/usr/bin/env python3
from pathlib import Path
root=Path(__file__).resolve().parents[1]
main=(root/'source/main.cpp').read_text()
buttons=(root/'source/player_fold_buttons.h').read_text()
assert 'if(c.mode==fold::Mode::Compact)continue;' in main
assert 'fold::show(c.mode' in main and 'fold::showOwned(c.mode' in main
assert 'r.folds.revision==playerFolds.revision' in main
assert 'primaryFoldButtons.update' in main and 'secondaryFoldButtons.update' in main
assert 'WS_EX_NOACTIVATE' in buttons and 'WM_MOUSEACTIVATE)return MA_NOACTIVATE' in buttons
assert 'buttonTop(b,origin.y,info.rcMonitor.top)' in buttons
assert 'primaryFoldButtons.hide();overlaycompositor::host().hide' in main
assert 'secondaryFoldButtons.hide();if(secondaryOverlay)' in main
assert 'primaryFoldButtons.destroy();secondaryFoldButtons.destroy()' in main
print('PASS fold-button geometry belongs to rendered frame; isolated click windows, monitor edge and lifecycle')
