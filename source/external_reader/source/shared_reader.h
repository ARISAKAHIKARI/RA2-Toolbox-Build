#pragma once
#include "process_reader.h"
namespace external {
// Ordinary resource sessions retain task caches; WorldFrameScope pins one
// actual Runtime-produced immutable read set shared across every session.
using ReadSession=ProcessReader;
using SharedProcessReader=ReadSession; // compatibility for external consumers
struct SharedReadView {
 static constexpr bool SealedWorldReads=true;
 using Location=readfallback::Location;
 ReadSession*reader;
 bool operator()(uint32_t p,void*out,size_t n,Location site=Location::current())const{return reader->read(p,out,n,site);}
 bool fresh(uint32_t p,void*out,size_t n,Location site=Location::current())const{return reader->readFresh(p,out,n,site);}
 bool live(uint32_t p,void*out,size_t n,Location site=Location::current())const{return reader->readLive(p,out,n,site);}
 // Only explicitly identified immutable artwork calls use this domain.
 bool resource(uint32_t p,void*out,size_t n,Location site=Location::current())const{return reader->readPublishedResource(p,out,n,site);}
 bool optional(uint32_t p,void*out,size_t n,Location site=Location::current())const{return reader->readOptional(p,out,n,site);}
 template<class Work>bool isolatedVisual(Work work)const{return reader->isolatedVisual(work);}
 void retainWorldPages(const std::vector<uint32_t>&pages)const{reader->retainWorldPages(pages);}
 void prefetch(const std::vector<uint32_t>&addresses,size_t span,Location site=Location::current())const{reader->prefetch(addresses,span,site);}
};
}
