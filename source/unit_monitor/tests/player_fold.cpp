#include "../source/player_fold.h"
#include <cassert>
#include <cstdio>
#include <memory>
int main(){
 using namespace um;using namespace um::playerfold;
 auto s=std::make_unique<Snapshot>();s->playerCount=3;s->players[0].ptr=100;s->players[0].houseIndex=0;s->players[1].ptr=200;s->players[1].houseIndex=4;s->players[2].ptr=300;s->players[2].houseIndex=6;
 State state;auto k=key(s->players[1]),other=key(s->players[2]);auto session=state.session;
 Cell owned{12,0,0,0,0},queued{3,4,1,24,0},active{2,0,1,22,1};
 assert(state.mode(k)==Mode::Expanded&&show(Mode::Expanded,1,owned,false));
 assert(state.cycle(k,*s,session)&&state.mode(k)==Mode::Production&&state.mode(other)==Mode::Expanded);
 assert(!show(state.mode(k),1,owned,false)&&show(state.mode(k),1,queued,false)&&show(state.mode(k),3,active,false));
 assert(!showOwned(state.mode(k),1,true));
 // A rapid second click on the still-displayed first button is allowed.
 assert(state.cycle(k,*s,session)&&state.mode(k)==Mode::Compact);
 assert(!show(state.mode(k),1,queued,true));
 Button button{k,Mode::Compact,0,20,40,22,18};assert(buttonTop(button,50,-1080)==-1080);
 button.mode=Mode::Production;assert(buttonTop(button,50,-1080)==90);
 assert(HeaderH==46&&InlineY+InlineH<24);
 for(float width:{76.f,84.f,112.f}){assert(6+nameWidth(width)+3==inlineX(0,width));assert(inlineX(0,width)+InlineW==width-5);}
 // First player retires; the two remaining columns move left but retain
 // their own fold state (the second house does not inherit another's mode).
 s->players[0]=s->players[1];s->players[1]=s->players[2];s->playerCount=2;
 assert(state.mode(s->players[0])==Mode::Compact&&state.mode(s->players[1])==Mode::Expanded);
 assert(state.cycle(k,*s,session)&&state.mode(k)==Mode::Expanded);
 state.cycle(other,*s,session);state.reset();assert(state.mode(other)==Mode::Expanded&&!state.cycle(other,*s,session));
 std::puts("PASS independent three-state player folds, production-only filter, compact top anchor, reorder and stale-session rejection");
}
