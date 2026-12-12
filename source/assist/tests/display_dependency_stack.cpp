#include "../../external_reader/source/display_dependency_audit.h"
#include "../../external_reader/source/resource_read.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
using namespace external::displayaudit;
static unsigned captures=0;
static bool probe(StackTrace&t)noexcept{
 ++captures;t.hostPid=77;t.thread=91;t.imageBase=0x140000000ull;t.depth=2;
 t.pcs[0]=0x140001234ull;t.pcs[1]=0x140005678ull;return true;
}
int main(){
 // The leaf location must reach the publication reader, including when
 // the wrapper is used through a generic resource view.
 {
  using Location=external::readfallback::Location;
  struct Read {Location*seen;bool resource(uint32_t,void*,size_t,Location where){*seen=where;return false;}};
  Location seen{};uint32_t value=0;
  auto read=external::resourceread::view(Read{&seen});
  const unsigned line=__LINE__+1;
  assert(!read(0x10000,&value,4));
  if(Location::current().file){assert(seen.file&&seen.line==line&&std::string(seen.file).find("display_dependency_stack.cpp")!=std::string::npos);}
  auto fallback=external::resourceread::view([](uint32_t,void*,size_t){return true;});
  assert(fallback(0x10000,&value,4));
 }
 std::vector<std::wstring> lines;
 auto drain=[&]{lines.clear();collector().drain([&](const std::wstring&line){lines.push_back(line);});};
 Session first,second;first.consumer(L"scene");second.consumer(L"scene");
 first.record(3,4,Reason::Missing,0x10000,36,{"path/scene.h",11},2,3);
 first.flush();drain();assert(captures==0&&lines.size()==2);
 assert(!diagnosticEnabled());
 setStackProbe(probe);
 for(int i=0;i<100000;++i)first.record(3,4,Reason::ResourceMissing,0x10000,36,{"path/scene.h",11},10+i,50+i);
 second.record(3,4,Reason::ResourceMissing,0x10000,36,{"path/scene.h",11},5,6);
 // Successful supplement reads are not logical dependency-failure stacks.
 for(int i=0;i<1000;++i)first.record(3,4,Reason::SupplementResourceOK,0x20000,4,{"other.h",44});
 first.flush();second.flush();drain();
 assert(captures<=17&&captures>0&&!diagnosticEnabled());
 unsigned stackRows=0,resourceRows=0;
 for(const auto&line:lines){
  if(line.find(L"display-dependency-stack ")==0){
   ++stackRows;assert(line.find(L"hostPid=77 tid=91")!=std::wstring::npos&&line.find(L"pc=140001234,140005678")!=std::wstring::npos);
   assert(line.find(L"scope=logical-miss-sample")!=std::wstring::npos);
  }
  if(line.find(L"display-dependency consumer=scene") == 0&&line.find(L"reason=resource-missing")!=std::wstring::npos){
   ++resourceRows;assert(line.find(L"count=100001")!=std::wstring::npos&&line.find(L"firstFrame=5")!=std::wstring::npos);
  }
 }
 assert(stackRows==captures&&resourceRows==1);
 const unsigned prior=captures;setStackProbe(nullptr);
 first.record(3,4,Reason::Missing,0x10000,1);first.flush();drain();assert(captures==prior&&lines.size()==2);
 std::puts("PASS dependency exact counts, bounded sampled stacks, node merge, probe-off and supplement isolation");
}
