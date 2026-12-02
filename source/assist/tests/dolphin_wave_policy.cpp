#include "../source/dolphin_wave_policy.h"
#include <cassert>
#include <cstdio>
using namespace dolphinwave;
static Proof proof(){
 Proof p{};p.owner={0x20000,1};p.target={0x30000,2};p.epoch=4;p.house=0x40000;p.cellPointer=0x50000;
 p.frame=100;p.slot=0;p.cell={24,20};p.endpoint={24*256+128,20*256+128,0};return p;
}
static Observation observation(const Proof&p){
 Observation o{};o.wave={0x60000,3};o.owner=p.owner;o.target=o.ownerTarget=p.target;o.epoch=p.epoch;o.house=p.house;
 o.frame=p.frame;o.type=0;o.cellPointer=p.cellPointer;o.active=true;o.origin={20*256+128,20*256+128,0};o.endpoint=p.endpoint;return o;
}
int main(){
 const auto p=proof();auto o=observation(p);Lease lease;dolphinpierce::Coord endpoint{};
 assert(lease.update(o,endpoint)==Decision::Native);
 assert(lease.bind(p,o));assert(!lease.bind(p,o));
 assert(lease.update(o,endpoint)==Decision::CellEndpoint&&endpoint.x==p.endpoint.x);
 ++o.frame;assert(lease.update(o,endpoint)==Decision::CellEndpoint);
 // Same shot retains the chosen cell; native target identity is not changed.
 assert(!lease.expire({o.wave.pointer,o.wave.id+1}));
 o.ownerTarget={0x70000,9};assert(lease.update(o,endpoint)==Decision::Retire&&!lease.bound());
 assert(lease.update(o,endpoint)==Decision::Native);
 o=observation(p);o.frame++;assert(!lease.bind(p,o)); // constructor must be same frame
 o=observation(p);o.type=3;assert(!lease.bind(p,o));
 o=observation(p);o.ownerTarget={p.cellPointer,0};assert(!lease.bind(p,o)); // native cell/other target
 o=observation(p);assert(lease.bind(p,o));o.decaying=true;assert(lease.update(o,endpoint)==Decision::Retire);
 o=observation(p);assert(lease.bind(p,o));o.target.id++;assert(lease.update(o,endpoint)==Decision::Retire);
 o=observation(p);assert(lease.bind(p,o));o.wave.id++;assert(lease.update(o,endpoint)==Decision::Retire);
 o=observation(p);assert(lease.bind(p,o));o.epoch++;assert(lease.update(o,endpoint)==Decision::Retire);
 o=observation(p);assert(lease.bind(p,o));o.cellPointer++;assert(lease.update(o,endpoint)==Decision::Retire);
 o=observation(p);assert(lease.bind(p,o));o.origin.x-=4096;assert(lease.update(o,endpoint)==Decision::Retire);
 o=observation(p);assert(lease.bind(p,o));++o.frame;assert(lease.update(o,endpoint)==Decision::CellEndpoint);
 --o.frame;assert(lease.update(o,endpoint)==Decision::Retire);
 o=observation(p);assert(lease.bind(p,o));assert(lease.expire(o.wave)&&!lease.bound());
 std::puts("PASS same-frame Sonic wave binding, endpoint lifetime, target/owner/epoch identity, native retirement and pointer reuse");
}
