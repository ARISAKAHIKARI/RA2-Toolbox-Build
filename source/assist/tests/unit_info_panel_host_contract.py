#!/usr/bin/env python3
"""Source-bound contract: expanded unit panel automatically shows cargo."""
from pathlib import Path
root=Path(__file__).resolve().parents[1]
host=(root/"source/unit_info_panel_host.h").read_text(encoding="utf-8")
metrics=(root/"source/unit_info_panel_layout.h").read_text(encoding="utf-8")
assert 'int slots()const{return panelmetrics::slots(model_,!folded_,page_);}' in host
assert 'int pages()const{return panelmetrics::pages(model_,!folded_);}' in host
assert 'int entries()const{return panelmetrics::entries(model_,!folded_);}' in host
assert 'if(folded_)return;' in host
assert 'folded_=!folded_;page_=0;focused_=-1;' in host
assert 'details_' not in host and 'expandableCargo' not in host
assert 'page_*panelmetrics::CargoPerPage+slot-2' in host
assert 'panelmetrics::PassengerCameoW,panelmetrics::PassengerCameoH' in host
assert 'x+(CellW-panelmetrics::PassengerCameoW)/2' in host
assert 'if(model_.selected==1)' in host
assert 'label(g,L"i"' not in host
assert 'return m.selected==1?(cargoVisible(m,expanded)?m.passengerCount:0):m.groupCount;' in metrics
assert 'return 2+(cargoVisible(m,expanded)?' in metrics
assert 'PassengerCameoW=44,PassengerCameoH=36' in metrics
print("PASS expanded panel automatically shows cargo; folding hides cargo; passenger Cameos are smaller; redundant info footer removed")

# Cached rendered pixels must be discarded even if the replacement icon fails.
cameos=(root/"source/unit_info_panel_cameos.h").read_text(encoding="utf-8")
assert 'if(icons_.size()>=128){icons_.clear();++revision_;}' in cameos
assert 'if(cameoRevision_!=assets.revision()){cameoRevision_=assets.revision();invalidate();}' in host
assert 'paintBuffer_.valid=false;' in host
print("PASS icon eviction invalidates rendered panel regardless of replacement decode result")
# Lease renewal is before all early request returns and independent of backoff.
assert 'if(needed&&renewResources)renewResources();' in host
assert host.index('if(needed&&renewResources)renewResources();') < host.index('if(assets.request(model.single.type,now))return;')
assert 'needed|=assets.needsResources(model.groups[i].type,now)' in host
assert 'needed|=assets.needsResources(model.passenger[i].type,now)' in host
print("PASS pending visible icons renew resource publication lease before request admission")
# Completion service is owned by the control tick even when draw/selection
# gates skip refreshCameos. A hidden panel must not keep an active art lease.
main=(root/"source/main.cpp").read_text(encoding="utf-8")
tick=main.split("static void tick(){",1)[1]
assert tick.index("hostcameo::manager().poll(now)")<tick.index("if(!enabled&&!secondaryDisplayRequested())")
worker=(root/"source/host_cameo_worker.h").read_text(encoding="utf-8")
for field in ("workerStarts","workerFinishes","workerRetirements","workerTicket"):
 assert f"d.{field}" in main and f"result.{field}=" in worker
print("PASS hidden-panel completion and timeout service; worker admission/finish/cleanup evidence")
