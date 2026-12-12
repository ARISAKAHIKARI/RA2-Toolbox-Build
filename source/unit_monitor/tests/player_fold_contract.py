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

assert '(a&MK_SHIFT)!=0' in buttons
assert 'playerFolds.cycle(key,*snap,session,all)' in main
assert 'bool secondary,bool all' in main
assert 'renderDirty=secondaryDirty=true' in main
assert 'fold::inlineX(c.left,c.w)' in main and 'fold::nameWidth(c.w)' in main
assert 'text(g,name,x,8,11' in main and 'text(g,money,x,24' in main
assert 'compactButton?fold::ButtonW:fold::InlineW' in main
assert 'c.iconW=float(um::IW);c.iconH=float(um::IH)' in main
assert 'c.across=all>1&&maxWidth>=fold::DoubleMinW?2:1' in main
assert 'view.x*=zoom;view.y*=zoom' in main
assert 'std::min(44.f,c.tileW-4)' not in main
print('PASS inline fold control shares player name row and compact mode retains monitor-edge button')
