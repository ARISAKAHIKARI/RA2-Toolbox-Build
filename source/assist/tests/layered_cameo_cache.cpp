#include "../../unit_monitor/source/layered_cameo_cache.h"
#include <cassert>
#include <cstdio>
int main(){
 um::LayeredCameos c;c.identity(1,7);
 unsigned disks=0,lives=0;
 auto disk=[&](auto&p){++disks;p.fill(0xff112233);return true;};
 auto live=[&](auto&p){++lives;p.fill(0xff445566);return true;};
 auto bad=[&](auto&p){++lives;p.fill(0);return false;};
 auto failDisk=[&](auto&p){++disks;p.fill(0);return false;};
 auto r=c.prepare(3,0,"FUTURE",100,1,0,false,disk,live);
 assert(r.pixels&&r.provisional&&r.changed&&(*r.pixels)[0]==0xff112233&&disks==1&&lives==0);
 const auto rev=c.revision();
 r=c.prepare(3,0x10000,"FUTURE",101,1,2,true,disk,bad);
 assert(r.pixels&&r.provisional&&!r.changed&&c.revision()==rev&&disks==1&&lives==1);
 r=c.prepare(3,0x10000,"FUTURE",102,1,3,true,disk,live);
 assert(r.pixels&&!r.provisional&&r.changed&&(*r.pixels)[0]==0xff445566&&disks==1&&lives==2);
 r=c.prepare(3,0x10000,"FUTURE",103,2,4,true,failDisk,bad);
 assert(r.pixels&&!r.provisional&&!r.changed&&(*r.pixels)[0]==0xff445566);
 r=c.prepare(3,0,"FUTURE",104,2,0,false,disk,live);
 assert(r.pixels&&!r.provisional&&!r.changed&&(*r.pixels)[0]==0xff445566);
 r=c.prepare(3,0x20000,"FUTURE",105,2,4,false,disk,live);
 assert(r.pixels&&r.provisional&&r.changed&&(*r.pixels)[0]==0xff112233);
 r=c.prepare(3,0x20000,"FUTURE",1103,2,4,false,disk,live);
 assert(disks==3&&r.pixels&&r.provisional);
 auto blank=[](auto&p){p.fill(0);return true;};
 r=c.prepare(3,0x20000,"FUTURE",1104,3,9,true,blank,blank);
 assert(r.pixels&&r.provisional&&(*r.pixels)[0]==0xff112233&&!r.changed);
 c.identity(1,8);assert(!c.get(3,"FUTURE"));
 std::puts("PASS disk baseline without native pointer, per-type live upgrade, failed refresh retention, retry and identity isolation");
}
