#pragma once
#include <cstdint>
#include <cstddef>
#include "read_fallback_diagnostics.h"
namespace external {namespace resourceread {
using Location=readfallback::Location;
// Preserve the native decoder's callsite across generic publication-only
// adapters. Keep compatibility with standalone fixture readers.
template<class Read>auto bytes(Read&read,uint32_t p,void*out,size_t n,Location where,int)->decltype(read.resource(p,out,n,where)){return read.resource(p,out,n,where);}
template<class Read>auto bytes(Read&read,uint32_t p,void*out,size_t n,Location,long)->decltype(read.resource(p,out,n)){return read.resource(p,out,n);}
template<class Read>bool bytes(Read&read,uint32_t p,void*out,size_t n,Location,...){return read(p,out,n);}
template<class Reader>auto published(Reader&reader,uint32_t p,void*out,size_t n,Location where,int)->decltype(reader.readPublishedResource(p,out,n,where)){return reader.readPublishedResource(p,out,n,where);}
template<class Reader>auto published(Reader&reader,uint32_t p,void*out,size_t n,Location,long)->decltype(reader.readPublishedResource(p,out,n)){return reader.readPublishedResource(p,out,n);}
template<class Reader>bool published(Reader&reader,uint32_t p,void*out,size_t n,Location,...){return reader.read(p,out,n);}
template<class Read>struct View {
 Read read;
 bool operator()(uint32_t p,void*out,size_t n,Location where=Location::current())const{auto copy=read;return bytes(copy,p,out,n,where,0);}
};
template<class Read>View<Read> view(Read read){return {read};}
}}
