#include <cassert>
#include <initializer_list>
#include "../../shared/source/command_cursor_hint.h"
extern void publishFromTacticalTU();
int main(){publishFromTacticalTU();assert(commandcursor::read(42,1001).mode==commandcursor::Advanced);commandcursor::clear();assert(commandcursor::read(42,1001).mode==commandcursor::None);
 using namespace commandcursor;
 assert(definition(ChildSelect)==17&&definition(ChildMove)==18&&definition(ChildAttack)==20);
 Hint childHint{42,8,1000,0,ChildMove,300,200};
 assert(matchesChild(childHint,0,300,200)&&matchesChild(childHint,18,302,198));
 assert(!matchesChild(childHint,33,300,200)&&!matchesChild(childHint,24,300,200)&&!matchesChild(childHint,0,303,200));
 assert(!matchesChild({42,8,1000,0,Advanced,300,200},0,300,200));
 // Independent child attack replaces native arrow, move or denied cursors.
 // It does not need a native Attack cursor to be present first.
 Hint attackHint{42,8,1000,0,ChildAttack,300,200};
 for(int native:{0,17,18,19,20,21,71})assert(matchesChild(attackHint,native,300,200)&&definition(attackHint.mode)==20);
 assert(!matchesChild(attackHint,24,300,200)&&!matchesChild(attackHint,33,300,200));
 assert(recolor(0xff00ff00,ChildMove,0,0,24,32)==0xff00ff00);
 publish(childHint);assert(read(42,1101).mode==None);clear();
 assert(commandcursor::animationTransition(53,5,53,54,450));
 assert(commandcursor::animationTransition(53,5,57,53,450));
 assert(commandcursor::animationTransition(89,10,97,98,517));
 assert(commandcursor::animationTransition(404,9,411,412,450));
 assert(commandcursor::animationTransition(404,9,412,404,450));
 assert(!commandcursor::animationTransition(53,5,52,53,450));
 assert(!commandcursor::animationTransition(53,5,53,55,450));
 assert(!commandcursor::animationTransition(53,5,57,58,450));
 assert(!commandcursor::animationTransition(404,9,404,405,412));
 assert(!commandcursor::animationTransition(53,1,53,53,450));}
