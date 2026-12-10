#pragma once
#include <cstddef>
#include <cstring>
#include <algorithm>
namespace worldframe {
// Exact record reuse for producer-owned slot storage; no content hash or old
// membership is used as proof of the current record.
inline size_t copyChangedRecord(void*destination,const void*source,size_t bytes,bool initialized) noexcept {
 if(!bytes)return 0;
 if(initialized&&!std::memcmp(destination,source,bytes))return 0;
 std::memcpy(destination,source,bytes);return bytes;
}
// The destination must be exclusively owned (or guarded by the existing
// publication seqlock). A fresh allocation is never inspected. Reused storage
// is compared byte-for-byte, including padding and inactive array tails.
// Do not use this as proof of source identity or freshness.
inline size_t copyChangedPayload(void*destination,const void*source,size_t bytes,bool initialized) noexcept {
 if(!bytes)return 0;
 if(!initialized){std::memcpy(destination,source,bytes);return bytes;}
 constexpr size_t Block=4096;
 auto*dst=static_cast<unsigned char*>(destination);
 const auto*src=static_cast<const unsigned char*>(source);
 size_t written=0;
 for(size_t at=0;at<bytes;){
  const size_t n=std::min(Block,bytes-at);
  if(std::memcmp(dst+at,src+at,n)!=0){std::memcpy(dst+at,src+at,n);written+=n;}
  at+=n;
 }
 return written;
}
}
