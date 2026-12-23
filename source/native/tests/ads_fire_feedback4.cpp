#include "../src/FirePolicy.h"
#include "../src/GunInputPolicy.h"
#include "../src/Magazine.h"
#include "../src/BallisticPolicy.h"
#include <cassert>
using namespace ufg;
int main(){
 for(unsigned cls=0;cls<6;++cls)for(bool third:{false,true})for(bool enabled:{false,true}){
  assert(pressPrimary(cls,third,enabled)==(enabled&&third&&(cls==2||cls==3||cls==4)));
  assert(pressPrimaryOwned(cls,third,enabled,false)==pressPrimary(cls,third,enabled));   // option off = unchanged
  assert(pressPrimaryOwned(cls,third,enabled,true)==(enabled&&third&&cls<=4));            // on: AR / SMG too, never shotguns
  assert(pressShotgunOwned(cls==5,third,enabled)==(enabled&&third&&cls==5));               // shotguns own their press (own rule)
 }
 for(auto mode:{FireMode::semi,FireMode::bolt}){
  Trigger t;t.input(true,true,true);assert(t.wants(mode,true));
  for(int i=0;i<120;++i){t.input(true,true,true);t.advance(1./60);assert(!t.wants(mode,true));}
  t.input(false,true,true);assert(!t.wants(mode,false));
  t.input(true,true,true);assert(t.wants(mode,true));
  t.input(false,true,true);assert(!t.wants(mode,false)); // never release-fire twice
  t={};t.input(true,false,true);t.input(false,true,true);assert(!t.wants(mode,false));
  t={};t.input(true,true,true);t.clear();t.input(false,true,true);assert(!t.wants(mode,false));
 }
 {Trigger fresh;bool held=false,armed=false;recordPrimaryEdge(fresh,held,armed,true,true,false,true);
  assert(held&&armed&&fresh.wants(FireMode::automatic,held&&armed));}
 // Same input/update batch fast automatic tap makes at most one first shot.
 GunInputContext context;context.observe(0xCC001004,3);PhysicalPrimary physical;Trigger t;
 physical.input(1,true,false,context);t.input(true,true,true);
 physical.input(1,false,true,context);t.input(false,true,true);
 assert(!physical.holding(context)&&t.wants(FireMode::automatic,false));
 for(int i=0;i<300;++i)assert(!t.wants(FireMode::automatic,physical.holding(context)));
 // Suppressed/lost sink up cannot preserve an automatic hold after physical up.
 physical.input(1,true,false,context);t.input(true,true,true);assert(t.wants(FireMode::automatic,true));
 physical.input(1,false,true,context); // custom delayed-up task not run yet
 assert(!t.wants(FireMode::automatic,physical.holding(context)));
 t.input(false,true,true);assert(!t.wants(FireMode::automatic,false));
 physical.input(1,true,false,context);context.invalidate();assert(!physical.holding(context));
 physical.reset();assert(!physical.holding(context));
 // A press in the existing 75ms semi window waits for the full interval.
 Magazine mag;mag.capacity=mag.loaded=30;
 auto token=mag.request(30,.4);assert(token&&mag.authorize(token)&&mag.finish(token,1));
 mag.advance(.25);mag.advance(.10);t={};t.input(true,releaseCadenceAllowed(FireMode::semi,false,mag.cooldown),true);
 assert(!t.wants(FireMode::semi,true,mag.cooldown<=0));
 mag.advance(.025);t.advance(.025);assert(!t.wants(FireMode::semi,true,mag.cooldown<=0));
 mag.advance(.025);t.advance(.025);assert(t.wants(FireMode::semi,true,mag.cooldown<=0));
 token=mag.request(29,.4);assert(token&&mag.authorize(token)&&mag.finish(token,1));
 assert(!t.wants(FireMode::semi,true));
 // ADS scales only base/cap. Bloom keeps its fixed increment and the center
 // cone composes with stance/movement without touching independent pellets.
 for(bool crouch:{false,true})for(bool moving:{false,true})for(float multiplier:{0.f,.25f,.7f,1.f}){
  GunTuning settings;settings.spread=1;settings.maximum=4;settings.bloom=.5f;
  Bloom normal,ads;normal.fire(settings,1,crouch,moving);const auto cone=normal.fire(settings,1.1,crouch,moving);
  ads.fire(settings,1,crouch,moving,multiplier,multiplier);
  const auto aimed=ads.fire(settings,1.1,crouch,moving,multiplier,multiplier);assert(aimed>=0&&aimed<=cone);
  if(multiplier==0)assert(aimed==0);
 }
}
