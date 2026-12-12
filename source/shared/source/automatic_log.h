#pragma once
#include <windows.h>
#include <string>
#include <mutex>
#include <cstdio>
#include <condition_variable>
#include <chrono>
#include <thread>
#include <vector>
#include "release_version.h"

// Host-only, bounded critical diagnostics. Never included by GameRuntime.
// Logging preserves GetLastError, including failed rotation/fallback attempts.
namespace autolog {
constexpr LONGLONG Limit=2*1024*1024;
struct ErrorGuard {DWORD value=GetLastError();~ErrorGuard(){SetLastError(value);}};
struct State {std::mutex mutex;std::wstring preferred,fallback,active;};
inline State& state(){static State value;return value;}
inline void initialize(const std::wstring& root){
 ErrorGuard error;auto&s=state();std::lock_guard<std::mutex> lock(s.mutex);
 s.preferred=root+L"\\logs\\Runtime.log";
 CreateDirectoryW((root+L"\\logs").c_str(),nullptr);
 wchar_t local[32768];DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",local,32768);
 if(n&&n<32768){
  std::wstring base=std::wstring(local)+L"\\RA2Toolbox";CreateDirectoryW(base.c_str(),nullptr);
  base+=L"\\logs";CreateDirectoryW(base.c_str(),nullptr);s.fallback=base+L"\\Runtime.log";
 }
}
inline bool append(const std::wstring& path,const std::string& data,LONGLONG limit=Limit){
 if(path.empty())return false;
 HANDLE f=CreateFileW(path.c_str(),FILE_APPEND_DATA|FILE_READ_ATTRIBUTES,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(f==INVALID_HANDLE_VALUE)return false;
 LARGE_INTEGER size{};
 if(!GetFileSizeEx(f,&size)){CloseHandle(f);return false;}
 if(size.QuadPart+LONGLONG(data.size())>limit){
  CloseHandle(f);const auto first=path+L".1",second=path+L".2";
  // Never continue appending to an oversized file when rotation is blocked.
  if(GetFileAttributesW(first.c_str())!=INVALID_FILE_ATTRIBUTES&&
     !MoveFileExW(first.c_str(),second.c_str(),MOVEFILE_REPLACE_EXISTING))return false;
  if(!MoveFileExW(path.c_str(),first.c_str(),MOVEFILE_REPLACE_EXISTING))return false;
  f=CreateFileW(path.c_str(),FILE_APPEND_DATA|FILE_READ_ATTRIBUTES,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(f==INVALID_HANDLE_VALUE)return false;
 }
 DWORD written=0;bool ok=WriteFile(f,data.data(),DWORD(data.size()),&written,nullptr)&&written==data.size();
 CloseHandle(f);return ok;
}
// Stamp at the producer, not at the writer: deferred records retain the
// real observation time and thread ID. Critical callers still write directly.
inline bool format(const std::wstring&message,std::string&bytes){
 SYSTEMTIME time{};GetLocalTime(&time);wchar_t prefix[160];
 swprintf(prefix,160,L"%04u-%02u-%02u %02u:%02u:%02u.%03u v%ls host=%lu tid=%lu ",
  time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,time.wMilliseconds,
  RA2_RELEASE_VERSION_W,GetCurrentProcessId(),GetCurrentThreadId());
 std::wstring line=prefix;line+=message.substr(0,4096);line+=L"\r\n";
 int size=WideCharToMultiByte(CP_UTF8,0,line.data(),int(line.size()),nullptr,0,nullptr,nullptr);
 if(size<=0)return false;bytes.resize(size);
 return WideCharToMultiByte(CP_UTF8,0,line.data(),int(line.size()),bytes.data(),size,nullptr,nullptr)!=0;
}
inline bool writeBytes(const std::string&bytes){
 auto&s=state();std::lock_guard<std::mutex>lock(s.mutex);
 const auto& selected=s.active.empty()?s.preferred:s.active;
 if(append(selected,bytes)){s.active=selected;return true;}
 if(selected!=s.fallback&&append(s.fallback,bytes)){s.active=s.fallback;return true;}
 return false;
}
inline bool write(const std::wstring&message){
 ErrorGuard error;std::string bytes;return format(message,bytes)&&writeBytes(bytes);
}
// The high-volume observation path must not contend on the file mutex or
// execute CreateFile/GetFileSize/WriteFile on the Host/UI tick. The writer
// batches complete records, keeps the same rotation/fallback rules and
// drains on normal shutdown. Critical fault/connection records stay sync.
class Deferred {
 static constexpr size_t MaxQueued=512,MaxBytes=512*1024,BatchBytes=64*1024;
 std::mutex mutex_;std::condition_variable wake_;std::thread thread_;bool stopping_=false;
 std::vector<std::string>pending_;size_t pendingBytes_=0;uint64_t dropped_=0;
 void run(){
  std::vector<std::string>batch;std::string bytes;uint64_t lost=0;
  for(;;){
   uint64_t dropped=0;
   {std::unique_lock<std::mutex>lock(mutex_);
    wake_.wait(lock,[&]{return stopping_||!pending_.empty();});
    if(pending_.empty()&&stopping_)return;
    // Bound batching latency. A full queue or shutdown wakes immediately.
    wake_.wait_for(lock,std::chrono::milliseconds(40),[&]{return stopping_||pendingBytes_>=BatchBytes;});
    batch.swap(pending_);pendingBytes_=0;dropped=dropped_;dropped_=0;
   }
   try{
    if(dropped||lost){std::string note;if(format(L"deferred-log-loss queue="+std::to_wstring(dropped)+L" write="+std::to_wstring(lost),note)&&writeBytes(note))lost=0;else lost+=dropped;}
    bytes.clear();size_t records=0;
    auto flush=[&]{if(bytes.empty())return;if(!writeBytes(bytes))lost+=records;bytes.clear();records=0;};
    for(const auto&line:batch){if(bytes.size()+line.size()>BatchBytes)flush();bytes+=line;++records;}flush();
   }catch(...){lost+=batch.size();}
   batch.clear(); // release record owners, keep vector/string capacity
  }
 }
public:
 Deferred()=default;Deferred(const Deferred&)=delete;Deferred&operator=(const Deferred&)=delete;
 ~Deferred(){shutdown();}
 bool submit(std::string bytes){
  std::lock_guard<std::mutex>lock(mutex_);
  if(stopping_)return false;
  if(pending_.size()>=MaxQueued||bytes.size()>MaxBytes-pendingBytes_){++dropped_;return false;}
  try{
   if(!thread_.joinable())thread_=std::thread([this]{run();});
   pending_.push_back(std::move(bytes));pendingBytes_+=pending_.back().size();
  }catch(...){++dropped_;return false;}
  wake_.notify_one();return true;
 }
 void shutdown(){
  {std::lock_guard<std::mutex>lock(mutex_);stopping_=true;wake_.notify_one();}
  if(thread_.joinable())thread_.join();
 }
};
inline Deferred&deferred(){(void)state();static Deferred queue;return queue;}
inline bool writeDeferred(const std::wstring&message){
 ErrorGuard error;try{std::string bytes;return format(message,bytes)&&deferred().submit(std::move(bytes));}catch(...){return false;}
}
inline void shutdownDeferred(){deferred().shutdown();}
}
