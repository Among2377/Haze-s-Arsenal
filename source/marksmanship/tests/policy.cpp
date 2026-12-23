#include "PerkPolicy.h"
#include "RaceCategoryPolicy.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <sstream>
using namespace haze::marksmanship;
unsigned checks=0;
void check(bool ok,const char* msg){++checks;if(!ok){std::cerr<<"FAIL: "<<msg<<'\n';std::exit(1);}}
void near(float a,float b,const char* msg){check(std::abs(a-b)<.00001f,msg);}
ShotScope gun(WeaponClass c){return {true,true,true,true,true,false,c};}
int main(){
    auto ar=gun(WeaponClass::assault),smg=gun(WeaponClass::smg),pistol=gun(WeaponClass::pistol);
    PhotonCounter photon; ConsecutiveHits<10> fireNet;
    for(unsigned i=1;i<=40;++i){
        check(photon.hit(i*.0625)==(i%20==0),"Photon triggers only on 20/40, not Fire Net 10/30");
        check(fireNet.hit(i*.0625)==(i%10==0),"Fire Net retains its ten-hit cadence");
    }
    photon.clear();
    for(unsigned i=0;i<19;++i)check(!photon.hit(i*.0625),"nineteen hits cannot trigger Photon");
    check(!photon.hit(2.125),"exact one-second gap discards previous nineteen hits");
    for(unsigned i=1;i<19;++i)check(!photon.hit(2.125+i*.0625),"new streak waits for twenty");
    check(photon.hit(3.3125),"twentieth post-gap hit triggers");
    for(unsigned i=0;i<19;++i)photon.hit(4+i*.0625);
    photon.clear();check(!photon.hit(5.1875),"weapon/combat reset discards partial Photon streak");

    near(masteryDamageMultiplier(ar,5),2.f,"mastery replaces previous ranks; does not sum all ranks");
    near(masteryDamageMultiplier(ar,0),1.f,"unowned perk has no effect");
    near(masteryDamageMultiplier(ar,255),1.f,"corrupt rank cannot grant maximum effect");
    near(assaultRecoilMultiplier(ar,5),.7f,"rank five reduces total AR recoil by thirty percent");
    near(assaultRecoilMultiplier(pistol,5),1.f,"AR recoil perk cannot leak to pistols");
    near(assaultRecoilMultiplier(ar,1),.9f,"rank one reduces AR recoil by ten percent");
    near(smgMovementSpreadMultiplier(smg,1,1.5f),1.45f,"ten percent of the extra movement penalty");
    near(smgMovementSpreadMultiplier(smg,5,1.5f),1.05f,"rank five keeps a tenth of the extra movement penalty");
    near(smgMovementSpreadMultiplier(ar,5,1.5f),1.5f,"SMG movement perk cannot leak to AR");
    near(smgMovementSpreadMultiplier(smg,5,.8f),.8f,"do not amplify or remove an existing movement bonus");
    near(smgMovementSpreadMultiplier(smg,5,std::numeric_limits<float>::quiet_NaN()),1.f,"reject NaN");
    // Every eligibility gate must independently exclude vanilla/unsupported hits.
    for(unsigned i=0;i<7;++i){
        auto s=smg;
        switch(i){case 0:s.patchEnabled=false;break;case 1:s.playerShot=false;break;
            case 2:s.registeredHazeWeapon=false;break;case 3:s.registeredMatchingAmmo=false;break;
            case 4:s.projectileConfirmed=false;break;case 5:s.bash=true;break;case 6:s.weaponClass=WeaponClass::none;break;}
        near(masteryDamageMultiplier(s,5),1.f,"excluded hit damage unchanged");
        near(smgMovementSpreadMultiplier(s,5,1.5f),1.5f,"excluded spread unchanged");
        check(!shouldAwardUseXP(s,true,true,true),"excluded shot awards no custom XP");
    }
    check(shouldAwardUseXP(ar,true,true,true),"eligible live hit can advance custom skill");
    check(!shouldAwardUseXP(ar,false,true,true),"no-use-XP override is explicit and effective");
    check(!shouldAwardUseXP(ar,true,false,true),"corpse hit earns no XP");
    check(!shouldAwardUseXP(ar,true,true,false),"ineligible hit earns no XP");
    FirstRoundAfterReload first;
    first.reloadCompleted(7,WeaponClass::pistol,7);
    auto failed=pistol;failed.projectileConfirmed=false;
    check(!first.consumeOnLaunch(failed,7),"failed projectile must not consume first-round reward");
    check(!first.consumeOnLaunch(pistol,8),"another weapon cannot claim reward");
    bool snapshot=first.consumeOnLaunch(pistol,7);
    check(snapshot,"first actual launch snapshots reward");
    check(!first.consumeOnLaunch(pistol,7),"second bullet gets no reward");
    near(pistolFirstRoundMultiplier(pistol,5,snapshot),1.8f,"projectile snapshot survives consumption");
    first.reloadCompleted(7,WeaponClass::pistol,0);
    check(!first.consumeOnLaunch(pistol,7),"empty reload grants nothing");
    first.reloadCompleted(7,WeaponClass::pistol,7);first.clear();
    check(!first.consumeOnLaunch(pistol,7),"explicit cancellation clears reward");
    IndependentStacks<2> independent;
    check(independent.add(0,10),"first run-and-gun stack");
    check(independent.add(4,10),"second stack at separate time");
    check(!independent.add(8,10),"cap does not refresh existing stacks");
    check(independent.count(10)==1,"first stack expires independently");
    check(independent.count(14)==0,"second expires on its original schedule");
    check(!independent.add(15,-2),"invalid lifetime rejected");
    RefreshingStacks refresh;
    for(int i=0;i<5;++i)check(refresh.add(i,6,5),"hit-and-run stack increase");
    check(refresh.count(5)==5,"max five stacks");
    check(refresh.add(8,6,5),"at cap refreshes remaining time");
    check(refresh.count(13)==5,"all stacks share refreshed expiry");
    check(refresh.count(14)==0,"whole stack expires together");
    refresh.add(15,6,5);check(refresh.count(15)==1,"expired stack starts again at one");
    NonRefreshingWindow window;
    check(window.start(0,8),"CQB starts");
    check(!window.start(7,8),"CQB hit during duration cannot refresh");
    check(!window.active(8),"CQB expires at original eight-second deadline");
    check(window.start(8,8),"new CQB trigger after expiry allowed");
    FullMagazineBurst burst;
    burst.beginPress(smg,12,3,3);
    auto failedSmg=smg;failedSmg.projectileConfirmed=false;
    check(!burst.onLaunch(failedSmg,12),"failed shot not counted toward emptying magazine");
    check(!burst.onLaunch(smg,12),"first burst shot");
    check(!burst.onLaunch(smg,12),"second burst shot");
    check(burst.onLaunch(smg,12),"third empties full magazine");
    check(!burst.onLaunch(smg,12),"reward once only");
    burst.beginPress(smg,12,2,3);
    check(!burst.onLaunch(smg,12)&&!burst.onLaunch(smg,12),"partial magazine cannot qualify");
    burst.beginPress(smg,12,3,3);burst.onLaunch(smg,12);burst.cancel();
    check(!burst.onLaunch(smg,12),"releasing trigger invalidates continuous burst");
    burst.beginPress(smg,12,3,3);burst.onLaunch(smg,13);
    check(!burst.onLaunch(smg,12),"changing weapons invalidates burst");
    // perk rework policies.
    near(masteryGrowth(1,100,.002f),.2f,"growth: Lv100 x 0.2% = +20%");
    near(masteryGrowth(5,100,.002f),.2f,"growth is not repeated by higher Mastery ranks");
    near(masteryGrowth(0,100,.002f),0,"growth needs Gun Mastery");
    near(masteryGrowth(1,150,.002f),.2f,"level clamped to 100");
    near(masteryGrowth(1,50,.5f),.5f,"rate clamped to 1% per level");
    near(masteryGrowth(1,std::numeric_limits<float>::quiet_NaN(),.002f),0,"NaN level rejected");
    {auto s=assaultMasterySpread(1);near(s.base,1,"AR R1 keeps base spread");near(s.maximum,.95f,"AR R1 max -5%");}
    {auto s=assaultMasterySpread(2);near(s.base,1,"AR R2 keeps base");near(s.maximum,.925f,"AR R2 max -7.5%");}
    {auto s=assaultMasterySpread(3);near(s.base,.9f,"AR R3 base -10%");near(s.maximum,.9f,"AR R3 max -10%");}
    {auto s=assaultMasterySpread(5);near(s.base,.85f,"AR R5 base -15%");near(s.maximum,.85f,"AR R5 max -15%");}
    near(reduced(.6f,.15f),.51f,"ADS factor and perk multiply (not percentage points)");
    near(reduced(1,2),0,"reduction never negative");
    near(buttstrokeDamage(10,1000,100,1),50,"5% of 1000 = 50 beats engine 10");
    near(buttstrokeDamage(10,10000,100,3),100,"dragon 10000 hp capped at level 100");
    near(buttstrokeDamage(10,10000,40,3),40,"cap follows Marksmanship level");
    near(buttstrokeDamage(30,100,100,1),30,"engine bash kept when larger");
    near(buttstrokeDamage(30,100,100,0),30,"no rank no change");
    // Desperado = 8 s with the pistol drawn, next shot empowered, then 8 s again.
    DesperadoState desperado;
    check(!desperado.observe(7,0)&&!desperado.active(0,7),"drawing the pistol starts the count");
    check(!desperado.observe(7,7.99)&&desperado.observe(7,8)&&desperado.active(8,7),"activates exactly 8 s after drawing");
    check(!desperado.observe(7,30)&&desperado.active(30,7),"stays active (no timeout) until a shot; no second notice");
    check(!desperado.consumeShot(8,30)&&desperado.active(30,7),"another weapon cannot consume it");
    check(desperado.consumeShot(7,31)&&!desperado.active(31,7),"the next shot carries it, hit or miss");
    check(!desperado.consumeShot(7,32),"following shots are normal");
    check(!desperado.observe(7,38.99)&&desperado.observe(7,39),"count restarts from the empowered shot");
    check(!desperado.observe(7,40,false)&&!desperado.active(40,7),"holstering ends it");
    check(!desperado.observe(7,41)&&!desperado.observe(7,48.99)&&desperado.observe(7,49),"redrawing restarts the full 8 s");
    check(!desperado.observe(9,50)&&!desperado.active(50,9)&&!desperado.observe(9,57.99)&&desperado.observe(9,58),"switching pistols restarts the count");
    desperado.cancel();check(!desperado.active(58,9)&&!desperado.observe(9,59)&&!desperado.observe(9,66.99)&&desperado.observe(9,67),"non-pistol/no-rank cancel restarts");
    check(!sameGunOwner(8,200,8,100)&&sameGunOwner(8,100,8,100),"same WEAP with another instance is a new owner");
    check(!desperado.observe(8,70)&&desperado.observe(8,78)&&desperado.active(78,8),"setup: active on pistol 8");
    if(!sameGunOwner(8,200,8,100))desperado.cancel();   // update(): owner change restarts the count
    check(!desperado.active(78,8)&&!desperado.observe(8,78)&&!desperado.observe(8,85.99)&&desperado.observe(8,86),"instance swap restarts the full 8 s");
    check(!desperado.observe(0,87,false)&&!desperado.active(87,8),"unequip ends it");
    desperado.clear();
    check(!desperado.observe(8,0)&&!desperado.active(0,8),"session reset never starts active");
    RestartingWindow run;
    check(run.restart(0,1),"first SMG hit starts Hit and Run");
    check(!run.restart(.5,1)&&run.active(1.4),"later hit restarts without a fresh notice");
    check(!run.active(1.5),"ends one second after the last hit");
    check(run.restart(2,1.5),"new window after expiry");
    std::istringstream ini("[Other]\nfDamageGrowth=0.9\n[Marksmanship]\nfDamageGrowth = 0.35 ; user\n");
    float rate=.2f;readMarksmanshipFloat(ini,"fDamageGrowth",rate,0,1);near(rate,.35f,"MCM growth read from its section");
    std::istringstream bad("[Marksmanship]\nfDamageGrowth=abc\nfDamageGrowth=5\n");rate=.2f;readMarksmanshipFloat(bad,"fDamageGrowth",rate,0,1);near(rate,.2f,"invalid MCM growth ignored");
    {auto r=parseRaceCategoryRow("Skyrim.esm|0131F9|other\r");check(r&&r->plugin=="Skyrim.esm"&&r->local==0x131F9&&r->category==RaceCategory::other,"race row parsed");}
    for(auto bad:{"","# x","Skyrim.esm|0131F9","Skyrim.esm|XYZ|other","Skyrim.esm|1234567|other","Skyrim.esm|0131F9|giant","|0131F9|other","a|1|other|x"})
        check(!parseRaceCategoryRow(bad),"malformed race row rejected");
    check(humanoidTarget(RaceCategory::humanoid)&&!humanoidTarget(RaceCategory::other)&&!humanoidTarget(RaceCategory::were)&&!humanoidTarget(RaceCategory::vampire),"Anti-personnel: humans only, no giants/werewolves/vampires");
    check(monsterTarget(RaceCategory::other)&&monsterTarget(RaceCategory::were)&&monsterTarget(RaceCategory::animal)&&!monsterTarget(RaceCategory::humanoid)&&!monsterTarget(RaceCategory::undead)&&!monsterTarget(RaceCategory::vampire)&&!monsterTarget(RaceCategory::unknown),"Monster Hunter includes giants and werewolves");
    check(restInPeaceTarget(RaceCategory::undead)&&restInPeaceTarget(RaceCategory::vampire)&&!restInPeaceTarget(RaceCategory::humanoid),"Rest in Peace");
    check(bleedImmune(RaceCategory::dwarven)&&bleedImmune(RaceCategory::undead)&&!bleedImmune(RaceCategory::animal),"Blue Snake exclusions");
    std::cout<<"PASS: "<<checks<<" policy checks. Engine integration not tested.\n";
}
