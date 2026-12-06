#include "../source/runtime_async_scheduler.h"
#ifdef _WIN32
#include "../source/runtime_async_worker_win.h"
#endif
#include <cassert>
#include <chrono>
#include <cstdio>
#include <thread>
using namespace assist::runtimeasync;
struct Input {int value=0;bool fail=false,hold=false;};
struct Output {int value=0;};
static std::atomic<bool> entered{false},proceed{false};
static bool calculate(const Input& in,Output&out,const Cancellation&cancel)noexcept{
 if(in.hold){
  entered.store(true,std::memory_order_release);
  while(!proceed.load(std::memory_order_acquire)&&!cancel.cancelled())std::this_thread::yield();
 }
 if(cancel.cancelled()||in.fail)return false;
 out.value=in.value*2;return true;
}
template<class Predicate>static void until(Predicate test){
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 while(!test()){assert(std::chrono::steady_clock::now()<deadline);std::this_thread::yield();}
}
static void coreTest(){
 Lane<Input,Output> a(calculate),b(calculate),c(calculate);
 Scheduler<2> s;assert(s.attach(a)&&s.attach(b)&&!s.attach(c)&&!s.attach(a));
 const Key k{7,1,2,3,50};Key newer=k;++newer.frame;
 Input* in=nullptr;const Output* out=nullptr;
 assert(s.begin(a,k,in)==Begin::Acquired);*in={5,false,true};assert(s.submit(a));
 std::thread worker([&]{assert(s.runOne());});
 until([]{return entered.load(std::memory_order_acquire);});
 assert(s.begin(a,newer,in)==Begin::Busy&&in==nullptr);
 assert(s.poll(a,out)==Result::Pending&&out==nullptr);
 assert(s.begin(b,k,in)==Begin::Acquired);*in={8,false,false};assert(s.submit(b));
 proceed.store(true,std::memory_order_release);worker.join();
 Key source{};assert(s.poll(a,out,&source)==Result::Complete&&out->value==10&&source==k);
 assert(s.begin(a,newer,in)==Begin::Busy); // immutable, unconsumed result
 assert(s.release(a,true));assert(s.begin(a,k,in)==Begin::Duplicate);
 // A newer frame did not cancel earlier work; queued lane gets next turn.
 assert(s.begin(a,newer,in)==Begin::Acquired);*in={11,true,false};assert(s.submit(a));
 assert(s.runOne());assert(s.poll(b,out)==Result::Complete&&out->value==16);assert(s.release(b,true));
 assert(s.runOne());assert(s.poll(a,out)==Result::Failed&&!out);assert(s.release(a,true));
 assert(s.begin(a,newer,in)==Begin::Acquired);*in={11,false,false};assert(s.submit(a));assert(s.runOne());
 assert(s.poll(a,out)==Result::Complete&&out->value==22);assert(s.release(a,false));
 assert(s.begin(a,newer,in)==Begin::Acquired);assert(s.abandon(a));
 // Retire a queued input and an already-published result with no frame wait.
 assert(s.begin(a,newer,in)==Begin::Acquired);*in={99,false,false};assert(s.submit(a));
 assert(s.runOne());s.invalidate();assert(s.poll(a,out)==Result::Cancelled&&!out);
 assert(s.begin(a,k,in)==Begin::Acquired);*in={3,false,false};assert(s.submit(a));
 s.invalidate();assert(s.runOne());assert(s.poll(a,out)==Result::Cancelled&&!out);assert(s.release(a));
 // In-flight work cannot publish after world/config retirement.
 entered=false;proceed=false;
 assert(s.begin(a,k,in)==Begin::Acquired);*in={4,false,true};assert(s.submit(a));
 std::thread inflight([&]{assert(s.runOne());});until([]{return entered.load(std::memory_order_acquire);});
 s.invalidate();inflight.join();assert(s.poll(a,out)==Result::Cancelled&&!out);assert(s.release(a));
 assert(s.begin(a,k,in)==Begin::Acquired);s.invalidate();assert(!s.submit(a));
 assert(s.begin(a,k,in)==Begin::Acquired);*in={5,false,false};assert(s.submit(a));
 s.requestStop();assert(!s.runOne());assert(s.begin(b,k,in)==Begin::Unavailable);
 s.retireStopped();s.resumeStopped();assert(s.begin(a,k,in)==Begin::Acquired);assert(s.abandon(a));
 std::puts("PASS bounded lanes, round robin, immutable result, retry, invalidation, stop/restart");
}
#ifdef _WIN32
static void windowsTest(){
 static Lane<Input,Output> a(calculate),b(calculate);
 static Worker<2> w;
 assert(w.attach(a)&&w.attach(b)&&!w.started()); // no task, no thread
 const Key k{1,1,1,1,1};Input*in=nullptr;const Output*out=nullptr;
 assert(w.begin(a,k,in)==Begin::Acquired&&!w.started());*in={4,false,false};
 assert(w.submit(a)&&w.started());until([&]{return w.poll(a,out)==Result::Complete;});
 assert(out&&out->value==8&&w.release(a,true));
 entered=false;proceed=false;
 assert(w.begin(b,k,in)==Begin::Acquired);*in={7,false,true};assert(w.submit(b));
 until([]{return entered.load(std::memory_order_acquire);});
 until([&]{return w.stop();});assert(!w.started());assert(w.resume());
 assert(w.begin(b,k,in)==Begin::Acquired);*in={9,false,false};assert(w.submit(b));
 until([&]{return w.poll(b,out)==Result::Complete;});assert(out->value==18&&w.release(b,true));
 until([&]{return w.stop();});
 std::puts("PASS real Windows lazy worker, event publication, cancellation and nonblocking stop/restart");
}
#endif
int main(){coreTest();
#ifdef _WIN32
 windowsTest();
#endif
}
