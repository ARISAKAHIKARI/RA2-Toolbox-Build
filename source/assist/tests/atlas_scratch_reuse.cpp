#ifdef NDEBUG
#undef NDEBUG
#endif
#ifndef ATLAS_HEADER
#define ATLAS_HEADER "../../external_reader/source/immutable_atlas_plan.h"
#endif
#include ATLAS_HEADER
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <new>
#include <cstdio>
static size_t allocations=0;
static bool counting=false;
void*operator new(size_t n){if(counting)++allocations;if(auto*p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void*operator new[](size_t n){return ::operator new(n);}
void operator delete(void*p)noexcept{std::free(p);}
void operator delete[](void*p)noexcept{std::free(p);}
void operator delete(void*p,size_t)noexcept{std::free(p);}
void operator delete[](void*p,size_t)noexcept{std::free(p);}
using namespace external::immutableatlas;
int main(){
 constexpr size_t unique=4000,sources=60000,maximum=64*1024*1024;
 std::vector<std::shared_ptr<const std::vector<uint32_t>>>owners;
 for(size_t n=0;n<unique;++n)owners.push_back(std::make_shared<const std::vector<uint32_t>>(32+n%16,uint32_t(n)));
 std::vector<Source>input;input.reserve(sources);
 for(size_t n=0;n<sources;++n){const auto&p=owners[(n*7919)%unique];input.push_back({p,p->data(),p->size()*4,false,n%3});}
 Plan warm;assert(build(input,{},warm,maximum));Plan out;
#ifndef BASELINE_ATLAS
 Scratch scratch;
 auto plan=[&]{return buildWithScratch(input,warm.retained,out,maximum,scratch);};
#else
 auto plan=[&]{return build(input,warm.retained,out,maximum);};
#endif
 assert(plan()&&out.offsets==warm.offsets&&out.dirty.empty()&&out.bytes==0);
 // The same output-owner and index buffers serve the next scene.
 auto run=[&]{allocations=0;counting=true;auto at=std::chrono::steady_clock::now();
  for(int n=0;n<60;++n)assert(plan()&&out.offsets==warm.offsets&&out.dirty.empty());
  double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-at).count()/60;
  counting=false;return elapsed;};
 double elapsed=run();
#ifndef BASELINE_ATLAS
 assert(allocations==0);
 // Exact control-block identity must win even with the same raw address,
 // same word count and signature (hash collision by construction).
 auto same=std::shared_ptr<const void>(owners[0].get(),[](const void*){});
 input={{owners[0],owners[0]->data(),owners[0]->size()*4,false,3},
        {same,owners[0]->data(),owners[0]->size()*4,false,3}};
 assert(plan()&&out.offsets[0]!=out.offsets[1]&&out.dirty.size()==2);
 input[0].bytes=maximum+4;assert(!plan());
 input={{owners[0],owners[0]->data(),owners[0]->size()*4,false,0}};assert(plan()&&out.dirty.empty());
#endif
 std::printf("PASS repeated 60000-source atlas planning, mean_ms=%.6f heap_allocations_per_60=%zu; unchanged offsets and zero uploads\n",elapsed,
#ifndef BASELINE_ATLAS
 size_t(0)
#else
 allocations
#endif
 );
}
