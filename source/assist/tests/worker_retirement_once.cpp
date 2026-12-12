#include "../../shared/source/latest_worker.h"
#include "../../shared/source/recurring_worker.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <thread>

// The production Zig/libc++ standard library may retain a small moved-from
// std::function. Test the actual scheduling contract, not a particular
// library's moved-from representation. Each retired session must drain
// exactly once; continued work and shutdown cannot spin on the old callback.
template<class Predicate>void eventually(Predicate predicate){
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);
 while(!predicate()){
  assert(std::chrono::steady_clock::now()<deadline);
  std::this_thread::yield();
 }
}
template<class Worker,class Submit>void repeatedRetirement(Worker&worker,Submit submit){
 const auto owner=std::this_thread::get_id();
 std::atomic<unsigned> retired{0};
 auto completed=[&](int expected){
  eventually([&]{const auto v=worker.get();return v&&*v==expected;});
 };
 submit(worker,1);completed(1);
 for(int session=2;session<=12;++session){
  // A small callback like the HUD's [this] retirement.
  worker.retire([&retired]{++retired;});
  assert(!worker.get());
  submit(worker,session);completed(session);
  assert(retired==unsigned(session-1));
 }
 // Retirement without replacement work also runs once, then the worker
 // becomes idle rather than repeatedly destroying the same resources.
 std::atomic<bool> onWorker{false};
 worker.retire([&]{onWorker=std::this_thread::get_id()!=owner;++retired;});
 eventually([&]{return retired.load()>=12;});
 assert(onWorker&&!worker.get());
 std::this_thread::sleep_for(std::chrono::milliseconds(30));
 assert(retired==12);
 submit(worker,13);completed(13);
 worker.shutdown();
 assert(retired==12);
}
int main(){
 auto work=[](const int&value){return std::make_shared<const int>(value);};
 {
  asyncwork::Latest<int,int> worker(work);
  repeatedRetirement(worker,[](auto&w,int i){w.submit(i);});
  std::puts("PASS Latest: 12 one-shot retirements, idle wait, next-session completion, shutdown");
 }
 {
  asyncwork::Recurring<int,int> worker(work);
  repeatedRetirement(worker,[](auto&w,int i){w.submit(i,60);});
  std::puts("PASS Recurring: 12 one-shot retirements, idle wait, next-session completion, shutdown");
 }
}
