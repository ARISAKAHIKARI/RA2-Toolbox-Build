#!/usr/bin/env python3
"""Production boundaries: camera-only path consumes the existing viewport slot."""
from pathlib import Path
root=Path(__file__).resolve().parents[2]
main=(root/'assist/source/main.cpp').read_text()
fast=(root/'assist/source/fast_world_overlay.h').read_text()
transport=(root/'shared/source/world_frame_transport.h').read_text()
scene=(root/'shared/source/overlay_compositor.h').read_text()
assert 'c.client->tryCamera(c.world,observed)' in fast
assert 'shown.needsWindowCheck(p,r.pixels.get(),now,windowAt,repair)' in fast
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
assert 'epoch_!=epoch' in fast and 'worldframe::viewportcadence::period(c.refreshHz)' in fast
assert 'config_.refreshHz!=scheduledRate' in fast and 'current.refreshHz=next.refreshHz' in main
assert 'cadence.due(now)' in fast and 'fallbackStage' in fast
assert 'worldmap::service(viewportReady?&viewport:nullptr,viewportTransform,r)' in main
assert main.index('worldmap::service(viewportReady?&viewport:nullptr,viewportTransform,r)')<main.index('if(passive==overlaydisplay::State::Hold)')
assert 'auto job=makeJob(map,std::move(draw))' in main and 'auto job=makeJob(other,std::move(draw))' in main
assert 'specialoverlayhost::draw(g,specialDrawing,false)' in main and 'fastworld::covers(drawnCoverage' in main
assert 'worldmap::clearContent();drawnSpecialIds.clear();' in main
assert 'layer.cameraOffset=' in main and 'placeSource(source,context,placed)' in scene
assert 'worldmap::shutdown();renderupgrade::shutdown()' in main
# The preferred lane must never move or recut the HWND for camera-only motion.
retained=(root/'assist/source/fast_world_retained_visual.h').read_text()
preferred=fast.split('if(compositionAllowed){',1)[1].split('const bool upload=shown.upload',1)[0]
assert 'UpdateLayeredWindow' not in preferred and 'SetWindowPos(' not in preferred
assert 'fixedClip.region!=clip.region||fixedClip.hole!=clip.hole' in preferred
assert 'intersection(r.clip,{0,0,c.width,c.height})' in preferred
assert 'if(uploadVisual&&!measured' in preferred and 'visual.upload(' in preferred
assert 'visual.translate(p.image.x,p.image.y)&&visual.commit()' in preferred
assert 'if(!shown.visible||repair||shown.originX!=origin.x||shown.originY!=origin.y)' in preferred
assert 'SetOffsetX(float(x))' in retained and 'SetOffsetY(float(y))' in retained
assert 'WaitForCommitCompletion' not in retained and 'BeginDraw' in retained and 'EndDraw' in retained
assert 'compositionAllowed=false' in fast and 'WS_EX_LAYERED' in fast
print('PASS independent cached map path; existing shared viewport only; fixed/scene layers separate; no new wire or RPM')

# HWND threads must dispatch sent/posted messages even while idle, and
# message delivery must not hold the shared publication mutex.
wake=(root/'shared/source/deadline_wake.h').read_text()
wait=wake.split('void wait_window_until(',1)[1].split('#endif',1)[0]
assert 'MsgWaitForMultipleObjectsEx(count,handles,timeout,QS_ALLINPUT,MWMO_INPUTAVAILABLE)' in wait
assert wait.index('lock.unlock()')<wait.index('MsgWaitForMultipleObjectsEx')<wait.index('pump();')<wait.index('lock.lock()')
assert 'while(!predicate())' in wait and 'Clock::now()>=deadline' in wait
assert 'wake_.wait_window_until(lock,Clock::time_point::max()' in fast
assert 'wake_.wait_window_until(lock,next,' in fast
assert 'cv.wait_window_until(lock,std::chrono::steady_clock::time_point::max()' in scene
assert 'cv.wait_window_until(lock,std::chrono::steady_clock::now()+wait' in scene
assert 'cv.wait_window_until(lock,exceptionRetryAt' in scene
assert 'wake_.wait(lock,' not in fast and 'cv.wait(lock,' not in scene
print('PASS HWND message-aware idle and deadline waits; callbacks outside producer locks; no Windows latency claim')

# A high-refresh camera delta may publish without resampling map/child/cursor data.
viewport=(root/'shared/source/world_frame_display_worker_win.h').read_text()
sample=viewport.split('static void sampleViewport',1)[1].split('struct TacticalReads',1)[0]
assert 'if(!fullDue&&!geometryChanged)' in sample
assert 'frame=prior;frame.world=boundary;frame.view=view;frame.display=display' in sample
assert sample.index('if(!fullDue&&!geometryChanged)')<sample.index('frame.bounds=external::mapbounds::sample')
assert 'children.observe(options.children' in sample
assert 'writer.publishViewport(frame)' in sample
print('PASS fast camera deltas reuse ancillary fields; full cadence and world validation preserved')
