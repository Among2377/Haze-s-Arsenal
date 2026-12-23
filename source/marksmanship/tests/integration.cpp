#include "MovementPolicy.h"
#include "BleedPolicy.h"
#include "../../native/src/StoryPolicy.h"
#include <iostream>
#include <limits>
#include <cstdlib>
using namespace haze::marksmanship;
int main(){
 int n=0;auto check=[&](bool ok,const char* name){++n;if(!ok){std::cerr<<name<<'\n';std::exit(1);}};
 check(restoreMovementPenalty(100,200,.5f)==150,"recover half of penalty");
 check(restoreMovementPenalty(100,200,.75f)==175,"recover 75 percent");
 check(restoreMovementPenalty(100,200,1)==200,"restore baseline");
 check(restoreMovementPenalty(250,200,1)==250,"do not reduce another movement bonus");
 check(restoreMovementPenalty(0,200,1)==0,"do not bypass immobilization");
 check(restoreMovementPenalty(100,0,1)==100,"no speed sampled: no invented baseline");
 check(restoreMovementPenalty(100,200,std::numeric_limits<float>::quiet_NaN())==100,"reject NaN");
 // Resolved engine values already include external speed and encumbrance.
 for(float scale:{.5f,1.f,1.2f})for(float fraction:{0.f,.5f,.75f,1.f}){
  float speeds[5][2]={{80,120},{80,120},{100,120},{65,65},{1.5f,1.5f}};
  float ready[5][2]={{80,370},{80,370},{120,370},{65,205},{3,3}};
  for(unsigned d=0;d<4;++d)for(unsigned g=0;g<2;++g){speeds[d][g]*=scale;ready[d][g]*=scale;}
  restoreMovementSpeeds(speeds,ready,fraction);
  check(std::abs(speeds[2][1]-(120+250*fraction)*scale)<.001f,"partial/full forward recovery keeps current external multiplier");
  check(std::abs(speeds[3][1]-(65+140*fraction)*scale)<.001f,"backward recovery is directional");
  check(speeds[4][0]==1.5f&&speeds[4][1]==1.5f,"turning speed is untouched");
 }
 check(movementRecovery(WeaponClass::none,true,false,5)==0,"no vanilla-weapon effect");
 check(movementRecovery(WeaponClass::smg,true,false,1)==1,"quick hands");
 check(movementRecovery(WeaponClass::pistol,true,false,2)==1,"moving reload");
 check(movementRecovery(WeaponClass::assault,false,true,3)==0,"AR perk does not alter cycling");
 check(movementRecovery(WeaponClass::sniper,false,true,1)==.5f,"sniper cycling half penalty");
 check(movementRecovery(WeaponClass::sniper,false,false,2)==0,"idle does not gain speed");
 check(blueSnakeTick(WeaponClass::assault,1,10000,false,false)==50,"AR rank1 ticks maxHP0.5 percent");
 check(blueSnakeTick(WeaponClass::assault,2,10000,false,false)==75,"AR rank2 ticks maxHP0.75 percent");
 check(blueSnakeTick(WeaponClass::assault,3,10000,false,false)==100,"AR rank3 ticks maxHP1 percent");
 for(auto cls:{WeaponClass::none,WeaponClass::smg,WeaponClass::pistol,WeaponClass::dmr,WeaponClass::sniper})
  check(blueSnakeTick(cls,3,10000,false,false)==0,"non-AR never triggers Blue Snake");
 check(blueSnakeTick(WeaponClass::assault,0,10000,false,false)==0,"no Blue Snake without perk");
 check(blueSnakeTick(WeaponClass::assault,3,10000,true,false)==0,"excluded undead/machine/ghost get no bleed");
 check(blueSnakeTick(WeaponClass::assault,3,10000,false,true)==0,"active bleed cannot stack or refresh");
 check(blueSnakeTick(WeaponClass::assault,3,std::numeric_limits<float>::quiet_NaN(),false,false)==0,"invalid health rejected");
 hazeStory::State main{};
 hazeStory::evaluate(main,1,100,false,10);check(!main.spawn,"main requires character level2");
 hazeStory::evaluate(main,2,0,false,10);check(main.stage==10,"main intro starts at level2 without Archery gate");
 hazeStory::evaluate(main,10,20,false,10);check(main.silver,"main silver unchanged");
 hazeStory::State custom{};
 hazeStory::evaluate(custom,1,100,false,10,true,5);check(!custom.spawn,"custom level1 locked");
 hazeStory::evaluate(custom,2,0,false,10,true,5);check(custom.stage==10,"custom level2 intro independent of Archery");
 hazeStory::evaluate(custom,100,100,false,10,true,29);check(!custom.silver,"player level100 cannot bypass skill30");
 hazeStory::evaluate(custom,5,0,true,10,true,30);check(custom.silver&&custom.stage==20,"skill30 silver and inn objective");
 check(hazeStory::complete(custom),"complete introduction");
 hazeStory::evaluate(custom,5,0,true,10,true,5);check(!custom.silver&&custom.intro,"skill change cannot replay intro");
 std::cout<<"PASS: "<<n<<" integration policy checks; no in-game verification.\n";
}
