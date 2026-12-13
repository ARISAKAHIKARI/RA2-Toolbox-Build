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
assert 'iconAvailable(baseline)' in (r/'unit_monitor/source/sampler.h').read_text()
print('PASS dynamic install path, shared preload wiring and source isolation; not live MIX coverage')

# Compile and exercise the actual bounded root-discovery helper, not a
# Python reimplementation. The Windows resource scanning and decoding
# remain covered by the matched Windows build and live validation.
import subprocess
import tempfile
roots=bank[bank.index('inline std::vector<std::wstring> candidateRoots('):bank.index('// Ordered, independent verified MIX directories.')]
fixture=r'''
#include <cassert>
#include <string>
#include <vector>
''' + roots + r'''
int main(){
 using V=std::vector<std::wstring>;
 assert(candidateRoots(L"D:\\Ra2Game412\\HT\\") == (V{L"D:\\Ra2Game412\\HT\\",L"D:\\Ra2Game412\\"}));
 assert(candidateRoots(L"E:\\Other Game\\") == (V{L"E:\\Other Game\\"}));
 assert(candidateRoots(L"F:/a/b/c/d/e/") == (V{L"F:/a/b/c/d/e/",L"F:/a/b/c/d/",L"F:/a/b/c/",L"F:/a/b/"}));
 assert(candidateRoots(L"\\\\server\\share\\RA2\\HT\\") == (V{L"\\\\server\\share\\RA2\\HT\\",L"\\\\server\\share\\RA2\\",L"\\\\server\\share\\"}));
 assert(candidateRoots(L"").empty());
 assert(candidateRoots(L"D:\\invalid").empty());
}
'''
with tempfile.TemporaryDirectory() as tmp:
    src=Path(tmp)/'roots.cpp'
    exe=Path(tmp)/'roots'
    src.write_text(fixture)
    subprocess.run(['g++','-std=c++17','-UNDEBUG',str(src),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
assert 'for(const auto&root:candidateRoots(r.root))' in bank
assert 'if(catalog.ready()&&paletteReady&&baseIcon&&yrIcon)break' in bank
assert 'result->ready=catalog.ready()&&!ids.empty()&&disk.verified()' in bank
assert 'result->missing==0' not in bank and 'expectedCoverage' not in bank
assert 'result->types.emplace(kv.first,kv.second)' in bank
assert 'diagnosticArchiveInventory()' in bank
assert 'layer->pinMetadataCopies(n)' in bank and 'local.addPresentationMetadata(rules,bytes)' in bank
assert 'if(!disk.verified())return false' in bank
assert 'for(auto&disk:layers)if(disk->loadValidated(nm,out,valid))return true' in bank
assert 'for(auto&layer:disk.layers)' in bank
assert 'local.presentationCandidates(id,"","",true)' in bank
assert 'DWORD(now-requestedAt_)>=60000' in bank
assert 'resourceRoot=' in bank and 'disk-cameo-root-candidate path=' in bank
print('PASS launcher parent root, arbitrary drive, bounded search, UNC and layered catalogue wiring; real archive coverage pending')
