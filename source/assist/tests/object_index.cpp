#include "../source/object_index.h"
#include <cassert>
#include <memory>
static void directoryTests(){
 auto d=std::make_unique<assist::NativeRosterDirectory>();uint32_t raw[]={0x10000,0,0x30000};int reads=0;
 auto read=[&](uint32_t at,void*out,size_t n){++reads;if(at!=0x90000||n!=sizeof raw)return false;std::memcpy(out,raw,n);return true;};
 assert(d->begin(1,2,3,0x90000,3,raw));d->identity(0,10);d->identity(2,30);
 assert(!d->view(1,2,3,0x90000,3,read)&&reads==0);d->publish();
 auto view=d->view(1,2,3,0x90000,3,read);assert(view&&view.count==3&&view.ids[0]==10&&view.ids[1]==0&&view.ids[2]==30);
 assert(!d->view(2,2,3,0x90000,3,read)&&!d->view(1,3,3,0x90000,3,read)&&!d->view(1,2,4,0x90000,3,read));
 raw[2]=0x40000;assert(!d->view(1,2,3,0x90000,3,read)); // same-count replacement
 raw[2]=0x30000;assert(!d->view(1,2,3,0x90000,3,[](uint32_t,void*,size_t){return false;}));
 d->invalidate();assert(!d->view(1,2,3,0x90000,3,read));
 assert(d->begin(3,2,0,0,0,nullptr));d->publish();assert(d->view(3,2,0,0,0,read));
}
int main(){directoryTests();auto index=std::make_unique<assist::ObjectIndex>();for(unsigned i=1;i<16000;++i)index->add(0x10000+i*16,i);for(unsigned i=1;i<16000;++i){assert(index->contains(0x10000+i*16));assert(index->byId(i)==0x10000+i*16);}assert(!index->contains(0x100));index->clear();assert(!index->byId(50));index->add(0x30000,77,3);assert(index->contains(0x30000)&&index->byId(77)==3);index->add(0x30000,77,9);assert(index->byId(77)==9);index->epoch=0xFFFFFFFFu;index->clear();assert(index->epoch==1&&!index->contains(0x30000)&&!index->byId(77));index->add(0x30000,77);assert(index->byId(77)==0x30000);assist::ManualVersions v;v.change(100);v.change(100+8192);assert(v.get(100)==1&&v.get(100+8192)==1);v.change(100);assert(v.get(100)==2&&v.get(100+8192)==1);}
