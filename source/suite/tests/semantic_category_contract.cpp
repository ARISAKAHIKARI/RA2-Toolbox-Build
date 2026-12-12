#include <cassert>
#include "../source/settings_categories.h"
#include "../source/tactical_console_layout.h"
int main(){
 using namespace suite::categories;
 const int sim[]={9494},autoFilter[]={9182,9183},repair[]={780,312},load[]={700,701},combat[]={458},tech[]={9097};
 assert(row(3,sim,1)==Rules); // simulation rate is distinct from rendering FPS
 assert(row(2,autoFilter,2)==Automatic); // native targeting stays by low-damage filter
 assert(row(2,repair,2)==Automatic);
 assert(row(2,load,2)==Entry); // AutoBoard is part of the entry and unload workflow
 const auto* boarding=suite::consolelayout::feature(111);
 assert(boarding&&boarding->page==Entry&&boarding->primary);
 assert(suite::consolelayout::feature(assist::uilayout::BoardingPickup)==boarding);
 assert(suite::consolelayout::feature(assist::uilayout::BoardingPickupVehiclesOnly)==boarding);
 assert(row(1,combat,1)==Control);
 assert(row(4,tech,1)==Rules); // keep native technology eligibility in rules
 const int aircraft[]={803},airStatus[]={866};
 assert(row(4,aircraft,1)==Rules&&row(4,airStatus,1)==Rules);
 const auto* air=suite::consolelayout::feature(803);
 assert(air&&air->page==Rules&&air->primary&&suite::consolelayout::feature(866)==air);
 const int child[]={9790};
 assert(row(4,child,1)==Rules);
 const auto* childRule=suite::consolelayout::feature(9790);
 assert(childRule&&childRule->page==Rules&&childRule->primary&&childRule->key==9790);
 assert(row(6,nullptr,0)==Rules); // anonymous explanatory rows with their rule controls
 assert(row(6,aircraft,1)==Rules&&row(6,airStatus,1)==Rules&&row(6,child,1)==Rules);
}
