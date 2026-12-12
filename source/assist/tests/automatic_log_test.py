"""Execute the host logger with fault-injected Win32 file APIs (no Windows OS)."""
from pathlib import Path
import subprocess,tempfile
root=Path(__file__).resolve().parents[2]
header=r'''
#pragma once
#include <cstdint>
#include <cstddef>
using DWORD=unsigned long;using LONGLONG=long long;using LONG=int32_t;using HANDLE=void*;
struct LARGE_INTEGER{LONGLONG QuadPart;};struct SYSTEMTIME{unsigned short wYear,wMonth,wDayOfWeek,wDay,wHour,wMinute,wSecond,wMilliseconds;};
#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
constexpr DWORD FILE_APPEND_DATA=4,FILE_READ_ATTRIBUTES=128,FILE_SHARE_READ=1,OPEN_ALWAYS=4,FILE_ATTRIBUTE_NORMAL=128,INVALID_FILE_ATTRIBUTES=0xffffffff,MOVEFILE_REPLACE_EXISTING=1,CP_UTF8=65001;
DWORD GetLastError();void SetLastError(DWORD);bool CreateDirectoryW(const wchar_t*,void*);
DWORD GetEnvironmentVariableW(const wchar_t*,wchar_t*,DWORD);HANDLE CreateFileW(const wchar_t*,DWORD,DWORD,void*,DWORD,DWORD,HANDLE);
bool GetFileSizeEx(HANDLE,LARGE_INTEGER*);bool CloseHandle(HANDLE);DWORD GetFileAttributesW(const wchar_t*);bool MoveFileExW(const wchar_t*,const wchar_t*,DWORD);
bool WriteFile(HANDLE,const void*,DWORD,DWORD*,void*);void GetLocalTime(SYSTEMTIME*);DWORD GetCurrentProcessId();DWORD GetCurrentThreadId();
int WideCharToMultiByte(unsigned,DWORD,const wchar_t*,int,char*,int,void*,void*);
void QueryPerformanceCounter(LARGE_INTEGER*);void QueryPerformanceFrequency(LARGE_INTEGER*);
void MemoryBarrier();
'''
body=r'''
#include "automatic_log.h"
#include "feature_diagnostics.h"
#include <atomic>
#include <cassert>
#include <map>
#include <cwchar>
#include <cstring>
#include <codecvt>
#include <locale>
#include <thread>
static thread_local DWORD error=77;static bool denyPreferred=false,denyAll=false,denyRotate=false,failWrite=false;
static std::map<std::wstring,std::string> files;
static std::atomic<bool> blockWrites{false},writerEntered{false};static std::atomic<unsigned> writeCalls{0};
static LONGLONG perf=0;
void QueryPerformanceCounter(LARGE_INTEGER*t){t->QuadPart=++perf;}
void QueryPerformanceFrequency(LARGE_INTEGER*t){t->QuadPart=1000000;}
void MemoryBarrier(){std::atomic_thread_fence(std::memory_order_seq_cst);}
DWORD GetLastError(){return error;}void SetLastError(DWORD e){error=e;}
bool CreateDirectoryW(const wchar_t*,void*){error=183;return true;}
DWORD GetEnvironmentVariableW(const wchar_t*,wchar_t*p,DWORD){std::wcscpy(p,L"C:\\Local");return 8;}
HANDLE CreateFileW(const wchar_t*p,DWORD,DWORD share,void*,DWORD,DWORD,HANDLE){assert(share==FILE_SHARE_READ);error=5;if(denyAll||(denyPreferred&&std::wstring(p).find(L"C:\\App")==0))return INVALID_HANDLE_VALUE;files[p];return new std::wstring(p);}
bool GetFileSizeEx(HANDLE h,LARGE_INTEGER*n){n->QuadPart=files[*(std::wstring*)h].size();return true;}
bool CloseHandle(HANDLE h){delete (std::wstring*)h;error=999;return true;}
DWORD GetFileAttributesW(const wchar_t*p){return files.count(p)?128:INVALID_FILE_ATTRIBUTES;}
bool MoveFileExW(const wchar_t*a,const wchar_t*b,DWORD){if(denyRotate)return false;assert(files.count(a));files[b]=files[a];files.erase(a);return true;}
bool WriteFile(HANDLE h,const void*p,DWORD n,DWORD*w,void*){++writeCalls;if(blockWrites){writerEntered=true;while(blockWrites)std::this_thread::yield();}if(failWrite){*w=0;return false;}files[*(std::wstring*)h].append((const char*)p,n);*w=n;return true;}
void GetLocalTime(SYSTEMTIME*t){*t={2026,10,5,16,18,30,12,345};}DWORD GetCurrentProcessId(){return 456;}DWORD GetCurrentThreadId(){return 789;}
int WideCharToMultiByte(unsigned,DWORD,const wchar_t*p,int n,char*out,int cap,void*,void*){std::wstring_convert<std::codecvt_utf8<wchar_t>> c;auto s=c.to_bytes(p,p+n);if(out){assert(cap>=int(s.size()));memcpy(out,s.data(),s.size());}return s.size();}
static void featureWindows(){
 using namespace assist::featurediag;
 Tracker tracker;
 auto effects=[]{return Effects{};};
 assert(tracker.run(Input,[]{return -7;},effects)==-7);
 assert(!tracker.due(10000)&&tracker.data.rows[Input].calls==0);
 tracker.begin(100,3,80);assert(!tracker.due(1200));
 tracker.run(WorldCapture,[&]{
  tracker.read(false,true,4096);
  tracker.run(UnitIndex,[&]{tracker.read(true,false,128);return false;},effects);
 },effects);
 tracker.run(Input,[]{return -46;},effects);
 tracker.run(Input,[]{return 1;},effects);
 Effects hostCounts;hostCounts.liveReads=20;hostCounts.sampleReads=32;hostCounts.readBytes=4096;
 tracker.run(HostSample,[&]{
  hostCounts.liveReads+=3;hostCounts.sampleReads+=8;hostCounts.readBytes+=2048;++hostCounts.readFailures;
 },[&]{return hostCounts;});
 assert(tracker.due(1100));
 Report report;tracker.take(1100,report);
 assert(report.serial==1&&report.match==3&&report.intervalMs==1000);
 assert(report.rows[WorldCapture].liveReads==1&&report.rows[WorldCapture].readBytes==4096);
 assert(report.rows[UnitIndex].sampleReads==1&&report.rows[UnitIndex].readFailures==1);
 assert(report.rows[Input].negativeResults==1&&report.rows[Input].positiveResults==1);
 assert(report.rows[Input].sameFrameCalls==1&&report.rows[Input].totalUs==2);
 assert(report.rows[HostSample].liveReads==3&&report.rows[HostSample].sampleReads==8);
 assert(report.rows[HostSample].readFailures==1&&report.rows[HostSample].readBytes==2048);
 assert(!tracker.due(10000));
 Wire wire;wire.report=report;
 wire.seq=1;assert(!readReport(&wire,report));
 wire.seq=2;assert(readReport(&wire,report)&&report.serial==1);
 tracker.stop();tracker.stop();assert(!tracker.due(20000));
}
int main(){
 featureWindows();
 const std::wstring path=L"C:\\App\\logs\\Runtime.log",fallback=L"C:\\Local\\RA2Toolbox\\logs\\Runtime.log";
 autolog::initialize(L"C:\\App");assert(error==77);assert(autolog::write(L"bridge 回调"));assert(error==77);
 assert(files[path].find("2026-10-16 18:30:12.345")!=std::string::npos&&files[path].find("host=456 tid=789")!=std::string::npos&&files[path].find(u8"回调")!=std::string::npos);
 for(int i=0;i<4;++i){files[path]=std::string(autolog::Limit,'x');assert(autolog::write(L"rotate"));}
 assert(files.size()==3&&files.count(path+L".1")&&files.count(path+L".2")&&files[path].size()<autolog::Limit);
 denyPreferred=true;assert(autolog::write(L"fallback"));assert(autolog::state().active==fallback&&files[fallback].find("fallback")!=std::string::npos&&error==77);
 denyPreferred=false;autolog::state().active=path;files[path]=std::string(autolog::Limit,'x');denyRotate=true;
 assert(autolog::write(L"rotation blocked uses fallback"));assert(files[path].size()==autolog::Limit&&autolog::state().active==fallback);
 denyRotate=false;denyAll=true;assert(!autolog::write(L"no writable path")&&error==77);denyAll=false;
 failWrite=true;assert(!autolog::write(L"write failure")&&error==77);failWrite=false;
 files[fallback].clear();assert(autolog::write(std::wstring(20000,L'A')));assert(files[fallback].size()<4500);
 files[fallback].clear();std::thread workers[4];for(auto&t:workers)t=std::thread([]{for(int i=0;i<50;++i)assert(autolog::write(L"health"));});for(auto&t:workers)t.join();
 int lines=0;for(char c:files[fallback])if(c=='\n')++lines;assert(lines==200&&error==77);
 const std::wstring debug=L"C:\\App\\Assist-debug.log";
 assert(autolog::append(debug,"first",8));
 assert(autolog::append(debug,"second",8));
 assert(files[debug]=="second"&&files[debug+L".1"]=="first");
 // Exercise real production deferred writer: a blocked file sink must not
 // block the producer. Full records retain the original stamp/tid, and
 // normal drain writes them in batches rather than 1 open/write per event.
 files[fallback].clear();error=77;writeCalls=0;blockWrites=true;writerEntered=false;
 assert(autolog::writeDeferred(L"first deferred"));assert(error==77);
 auto until=std::chrono::steady_clock::now()+std::chrono::seconds(2);
 while(!writerEntered){assert(std::chrono::steady_clock::now()<until);std::this_thread::yield();}
 for(int i=0;i<512;++i)assert(autolog::writeDeferred(L"moving-acquisition frame="+std::to_wstring(i)));
 assert(!autolog::writeDeferred(L"overflow")&&error==77);
 blockWrites=false;autolog::shutdownDeferred();
 assert(files[fallback].find("first deferred")!=std::string::npos&&files[fallback].find("frame=511")!=std::string::npos);
 assert(files[fallback].find("deferred-log-loss queue=1")!=std::string::npos);
 assert(files[fallback].find("overflow")==std::string::npos&&writeCalls<10);
 lines=0;for(char c:files[fallback])if(c=='\n')++lines;assert(lines==514);
 assert(error==77);

}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'windows.h').write_text(header);(p/'main.cpp').write_text(body)
 subprocess.run(['g++','-std=c++17','-pthread','-I'+tmp,'-I'+str(root/'shared/source'),'-I'+str(root/'assist/source'),str(p/'main.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
# The actual critical sink must remain independent of the optional verbose sink.
s=(root/'assist/source/main.cpp').read_text();runtime=(root/'game_runtime/source/runtime.cpp').read_text()
assert 'static void critical(const std::wstring& s){autolog::write(s);diag(s);}' in s
assert 'autolog::initialize(root);autolog::write(L"host-start' in s
assert 'autolog::writeDeferred(message);diag(message);' in s and 'autolog::shutdownDeferred();' in s
# Control-entry work is still unconditional and ordered; individual timing
# scopes must not make the wiring check depend on adjacent source tokens.
entry=s[s.index('static void tick(){'):].split('DWORD now=GetTickCount();static DWORD lastControl;',1)[0]
calls=['reapBridges();','logBridgeHealth();','updateDebugEntries();']
assert all(entry.count(call)==1 for call in calls)
assert [entry.index(call) for call in calls]==sorted(entry.index(call) for call in calls)
assert 'automatic_log.h' not in runtime and 'CreateFileW' not in runtime and 'WriteFile' not in runtime
print('PASS automatic/debug log rotation, UTF-8, fallback, write failures, concurrent records, deferred nonblocking producer, bounded batching/drain, and feature report timing, sampling and outcome counters')
