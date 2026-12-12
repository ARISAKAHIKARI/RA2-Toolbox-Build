from pathlib import Path
r=Path(__file__).resolve().parents[2]
bank=(r/'unit_monitor/source/disk_cameo_library.h').read_text()
assert 'disk.update(reader,1,1,true)' in bank
assert 'BuildingTypes","InfantryTypes","VehicleTypes","AircraftTypes' in bank
assert 'asyncwork::Latest<Request,Library>' in bank
assert 'disk-cameo-library root=' in bank and 'locations=' in bank
assert 'NWEPICON.SHP' in bank and 'headerHex(*raw)' in bank
assert 'worker_.invalidate()' in bank and 'sameRoot(current->root,root)' in bank
assert 'diskcameos::service().requestPath(std::wstring(imagePath,pathLength))' in (r/'assist/source/main.cpp').read_text()
assert 'paintDiskLibrary->get(id)' in (r/'assist/source/construction_host.h').read_text()
assert 'library->get(r.id)' in (r/'assist/source/host_cameo_worker.h').read_text()
assert 'diskLibrary_->get(t.id)' in (r/'unit_monitor/source/sampling_task.h').read_text()
assert 'baseline.iconReady&&visibleIndices(baseline.icon)' in (r/'unit_monitor/source/sampler.h').read_text()
print('PASS dynamic install path, shared preload wiring and source isolation; not live MIX coverage')
