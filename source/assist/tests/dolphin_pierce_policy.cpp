#include "../source/dolphin_pierce_policy.h"
#include <cassert>
#include <cstdio>
using namespace dolphinpierce;
static Coord centre(Cell c){return {c.x*CellSize+128,c.y*CellSize+128,0};}
int main(){
 Input i{centre({20,20}),centre({20,20}),centre({23,20}),8*CellSize,0};
 int visits=0;
 auto admit=[&](Cell c,Coord&out){++visits;out=centre(c);return true;};
 auto r=choose(i,admit);
 assert(r.found&&same(r.cell,{28,20})&&visits<=24);
 assert(activePathHits(i.muzzle,r.endpoint,cellOf(i.target)));
 auto rejected=choose(i,[&](Cell c,Coord&out){out=centre(c);return c.x<28;});
 assert(rejected.found&&rejected.cell.x==27);
 auto no=choose(i,[](Cell,Coord&){return false;});assert(!no.found);
 int legality=0;
 auto fire=choose(i,admit,[&](Cell c,Coord endpoint){++legality;assert(activePathHits(i.muzzle,endpoint,cellOf(i.target)));return c.x<28;});
 assert(fire.found&&fire.cell.x==27&&legality>0);
 assert(!choose(i,admit,[](Cell,Coord){return false;}).found);
 i.target=centre({28,20});assert(!choose(i,admit).found);
 i.target=centre({20,20});assert(!choose(i,admit).found);
 i.target=centre({17,17});r=choose(i,admit);
 assert(r.found&&r.cell.x<17&&r.cell.y<17&&activePathHits(i.muzzle,r.endpoint,{17,17}));
 i.target=centre({23,20});i.range=100*CellSize;r=choose(i,admit);
 assert(r.found&&distanceSquared(i.origin,r.endpoint)<=square(RetailTrackingLimit));
 i.range=8*CellSize;i.minimum=i.range+1;assert(!choose(i,admit).found);
 i.minimum=0;
 assert(!choose(i,[](Cell c,Coord&out){out=centre(c);out.z=100000;return true;}).found);
 // Native cell aliases and invalid terrain must not be accepted.
 assert(!choose(i,[](Cell c,Coord&out){out=centre({c.x+1,c.y});return true;}).found);
 // Player-chosen ground attacks never enter this object-target policy.
 assert(!activePathHits(centre({20,20}),centre({28,22}),{23,20}));
 std::puts("PASS sonic candidate strip, native rejection, range, reverse direction, target coverage and fallback");
}
