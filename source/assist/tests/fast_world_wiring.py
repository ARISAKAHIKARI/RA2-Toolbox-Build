#!/usr/bin/env python3
"""Production boundaries: camera-only path consumes the existing viewport slot."""
from pathlib import Path
root=Path(__file__).resolve().parents[2]
main=(root/'assist/source/main.cpp').read_text()
fast=(root/'assist/source/fast_world_overlay.h').read_text()
transport=(root/'shared/source/world_frame_transport.h').read_text()
scene=(root/'shared/source/overlay_compositor.h').read_text()
assert 'c.client->tryCamera(c.world,observed)' in fast
for forbidden in ('ReadProcessMemory(', 'beginWorldFrame(', 'acquireDisplay(', 'readFresh(', 'rasterize('):
    assert forbidden not in fast, forbidden
camera=transport.split(' CameraRead tryCamera(',1)[1].split(' // Import into private storage',1)[0]
assert 'std::try_to_lock' in camera and 'slot.frame.view' in camera and 'expected.sameWorld(observed)' in camera
assert 'open()' not in camera and 'acquireDisplay' not in camera and 'heartbeat(' not in camera
assert 'if(upload){' in fast and fast.index('if(upload){')<fast.index('UpdateLayeredWindow(')
assert 'else if(reposition&&!upload)' in fast and 'SetWindowRgn' in fast
assert 'SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE' in fast
assert 'if(recut||!shown.visible)' in fast and 'if(recut||upload)' not in fast
assert 'cadence.due(now)' in fast and 'r=active;' in fast
assert 'epoch_!=epoch' in fast and 'std::chrono::milliseconds(17)' in fast
assert 'worldmap::service(viewportReady?&viewport:nullptr,viewportTransform,r)' in main
assert main.index('worldmap::service(viewportReady?&viewport:nullptr,viewportTransform,r)')<main.index('if(passive==overlaydisplay::State::Hold)')
assert 'auto job=makeJob(map,std::move(draw))' in main and 'auto job=makeJob(other,std::move(draw))' in main
assert 'specialoverlayhost::draw(g,specialDrawing,false)' in main and 'fastworld::covers(drawnCoverage' in main
assert 'layer.cameraOffset=' in main and 'placeSource(source,context,placed)' in scene
assert 'worldmap::shutdown();renderupgrade::shutdown()' in main
print('PASS independent cached map path; existing shared viewport only; fixed/scene layers separate; no new wire or RPM')
