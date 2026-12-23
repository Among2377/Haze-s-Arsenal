#include "../src/MerchantRefreshPolicy.h"
#include <cassert>
#include <iostream>
#include <limits>
static unsigned checks=0;
static void check(bool x){++checks;assert(x);}
int main(){
 using namespace hazeMerchant;
 check(!activeProgressModule(false,0)&&!activeProgressModule(true,0xFF));
 check(activeProgressModule(true,0xFE)&&activeProgressModule(true,0x20));
 LoadedReferenceBatch batch;check(batch.push(1));check(!batch.push(1));
 for(unsigned i=2;i<=128;++i)check(!batch.push(i));
 check(batch.size==128&&!batch.push(129));batch={};check(batch.push(129)&&batch.size==1);
 RefreshGate g;check(!g.request(0,RefreshReason::session,0));g.reset(7,true);
 check(!g.request(6,RefreshReason::activation,0));check(g.request(7,RefreshReason::session,0));
 check(g.request(7,RefreshReason::dialogue,0));check(g.reasons==5&&g.pending);
 check(g.take(0));check(!g.take(.1));g.finish(true,0);check(!g.pending&&!g.due(10));
 // Any barter defers inventory work, without consuming the automatic budget.
 g.request(7,RefreshReason::progress,10);g.waitForBarter(10);
 check(!g.due(10.24)&&g.attempts==0&&g.pending);check(g.due(10.25));
 g.barterClosed(7,10.25);check(!g.due(10.49)&&g.due(10.5));
 check(g.take(10.5));g.finish(true,10.5);check(!g.due(11));
 // Another merchant alone never creates Haze stock work.
 g.barterOpened(7,false,20);g.barterClosed(7,21);check(!g.pending&&!g.due(30));
 // A direct Haze ShowBarterMenu creates pending work on open, not mutation.
 g.barterOpened(7,true,30);check(g.pending&&g.hazeBarter&&g.attempts==0);
 g.waitForBarter(30);check(!g.take(30));g.barterClosed(7,31);
 check(!g.take(31.24)&&g.take(31.25));g.finish(true,31.25);check(!g.pending);
 // Failed work retains its request but exhausts bounded automatic retries.
 g.request(7,RefreshReason::activation,40);
 double t=40;
 for(unsigned i=0;i<RefreshGate::retryLimit;++i){check(g.take(t));g.finish(false,t);t=g.next;}
 check(g.pending&&!g.due(t+100)&&g.attempts==RefreshGate::retryLimit);
 check(g.request(7,RefreshReason::dialogue,t+100));check(g.take(t+100));g.finish(true,t+100);check(!g.pending);
 // A session boundary discards all old intents, including menu-close work.
 g.request(7,RefreshReason::progress,200);g.reset(8,false);
 g.barterClosed(7,201);check(!g.pending&&!g.request(7,RefreshReason::activation,201));
 g.reset(9,true);check(!g.request(8,RefreshReason::session,201));check(!g.pending);
 g.request(9,RefreshReason::session,202);check(g.take(202));g.finish(true,202);
 check(!g.request(9,RefreshReason::progress,std::numeric_limits<double>::quiet_NaN()));
 std::cout<<checks<<" merchant refresh lifecycle checks passed\n";
}
