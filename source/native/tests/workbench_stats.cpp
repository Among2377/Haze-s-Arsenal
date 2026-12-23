#include "../src/WorkbenchStatsPolicy.h"
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
unsigned checks=0;
void expect(bool pass,const char* why){++checks;if(!pass){std::cerr<<"FAILED: "<<why<<'\n';std::exit(1);}}
bool near(double a,double b){return std::abs(a-b)<.0002;}
}
int main(){
 using namespace hazeWorkbenchStats;
 using hazeMods::Field;
 hazeMods::Modifiers m;
 auto d=damage(40,1,m,0);expect(d&&near(d->base,41)&&near(d->total,41),"base includes the selected ammunition");
 m.tier[static_cast<std::size_t>(Field::damage)]=1.5f;
 d=damage(40,1,m,0);expect(d&&near(d->total,61),"tier changes WEAP damage; AMMO does not receive the tier factor");
 m.percent[static_cast<std::size_t>(Field::damage)]=-15;
 d=damage(40,1,m,.4f);expect(d&&near(d->base,41)&&near(d->total,72.59),"tier -> part percent -> passive Haze hit multiplier");
 m.tier[static_cast<std::size_t>(Field::damage)]=0;
 d=damage(40,1,m,0);expect(d&&near(d->total,.85),"zero weapon tier target keeps ammunition contribution");
 expect(!damage(-1,1,m,0),"invalid weapon damage is unknown");
 expect(!damage(40,-1,m,0),"invalid ammunition damage is unknown");
 expect(!damage(40,1,m,std::numeric_limits<float>::quiet_NaN()),"invalid passive snapshot is unknown");
 m={};
 // Compare the preview's floor/cap with the REAL existing bloom policy rather
 // than a duplicate equation: state advances only in these local test objects.
 ufg::GunTuning authored{.5f,.2f,.12f,1.2f,.4f,.7f,1.5f};
 for(float baseFactor:{0.f,.1f,.7f,1.f})for(float maxFactor:{0.f,.1f,.5f,1.f}){
  auto preview=spread(authored,baseFactor,maxFactor,1);
  expect(preview.has_value(),"finite authored spread is displayable");
  ufg::Bloom b;
  expect(near(b.fire(authored,100,false,false,baseFactor,maxFactor),preview->base),"preview floor matches live first-shot cone");
  float final=0;for(unsigned n=0;n<100;++n)final=b.fire(authored,100,false,false,baseFactor,maxFactor);
  expect(near(final,preview->maximum),"preview cap matches saturated live cone");
 }
 const auto before=authored;
 m.tier[static_cast<std::size_t>(Field::spread)]=.5f;
 m.tier[static_cast<std::size_t>(Field::maxSpread)]=.5f;
 m.tier[static_cast<std::size_t>(Field::bloom)]=.75f;
 m.percent[static_cast<std::size_t>(Field::bloom)]=-20;
 m.tier[static_cast<std::size_t>(Field::recovery)]=2;
 const auto tuned=modifiedTuning(authored,m);
 expect(near(tuned.spread,.1)&&near(tuned.maximum,.6),"modified floor/cap follow the tier targets");
 expect(near(tuned.bloom,.072)&&near(tuned.recovery,.8),"bloom and recovery keep their own part/tier modifiers");
 expect(near(authored.spread,before.spread)&&near(authored.maximum,before.maximum),"preview does not mutate the authored gun tuning");
 auto hip=spread(tuned,1,1,.5f),ads=spread(tuned,.1f,.5f,.5f);
 expect(hip&&ads&&near(hip->bloom,ads->bloom)&&near(hip->recovery,ads->recovery),"ADS floor/cap never scale the fixed increments/recovery");
 ufg::Bloom h,a;
 const auto h0=h.fire(tuned,10,false,false,1,1)*.5f;
 const auto a0=a.fire(tuned,10,false,false,.1f,.5f)*.5f;
 const auto h1=h.fire(tuned,10,false,false,1,1)*.5f;
 const auto a1=a.fire(tuned,10,false,false,.1f,.5f)*.5f;
 expect(near(h1-h0,hip->bloom)&&near(a1-a0,ads->bloom),"reported fixed increments equal actual unsaturated shot-to-shot angular change");
 const auto h2=h.fire(tuned,10.05,false,false,1,1)*.5f;
 expect(near((h1+hip->bloom-h2)/.05,hip->recovery),"reported recovery equals actual real-time angular decay below cap");
 expect(!spread(tuned,-1,1,1),"invalid floor factor is unknown");
 expect(!spread(tuned,1,std::numeric_limits<float>::quiet_NaN(),1),"invalid cap factor is unknown");
 m={};
 for(const auto& v:variants){
  const auto sg=hazeShotgun::specification(v.id);
  const auto rpm=rate(v,600,m,sg);
  expect(rpm&&*rpm>0,"every existing behavior profile has a valid configured RPM");
 }
 const auto semi=variants[14]; // G28: 0.25 sec (v17 06: 240 RPM; G16: 0.3 sec, 200 RPM), not rate*600. was 0.4 sec.
 expect(near(*rate(semi,600,m,nullptr),240),"semi firing uses the authored semi interval");
 expect(near(*rate(semi,900,m,nullptr),240),"global automatic RPM does not alter the fixed semi interval");
 m.percent[static_cast<std::size_t>(Field::rpm)]=20;
 expect(near(*rate(semi,600,m,nullptr),288),"part RPM scales the semi interval's resulting rate");
 expect(!rate(semi,0,m,nullptr),"invalid global RPM is unknown");
 m={};
 auto move=movement(m,.6f);expect(near(move.normal,100)&&near(move.aimed,40),"MCM sixty percent ADS reduction baseline");
 m.percent[static_cast<std::size_t>(Field::moveSpeed)]=-6;
 m.percent[static_cast<std::size_t>(Field::adsMoveSpeed)]=10;
 move=movement(m,.6f);
 expect(near(move.normal,94)&&near(move.aimed,41.6),"normal and ADS parts sum BEFORE the distinct ADS slowdown");
 m.percent[static_cast<std::size_t>(Field::moveSpeed)]=-500;
 {const auto e=movement(hazeMods::Modifiers{},.6f,-5.f);expect(near(e.normal,95)&&near(e.aimed,38),"Z72 equip movement: added before the ADS reduction");}
 {const auto e=movement(hazeMods::Modifiers{},0.f,std::nanf(""));expect(near(e.normal,100),"Z72 equip movement: a bad base is none");}
 move=movement(m,.95f);expect(near(move.normal,10)&&near(move.aimed,.5),"display respects the runtime speed clamp");
 expect(ufg::revolver(0x1019)&&ufg::revolver(0x1021)&&!ufg::revolver(0x1028),"pistol artwork uses actual revolver feed classification");
 expect(hazeGun::machineGun(0x102E)&&!hazeGun::machineGun(0x102F)&&!ufg::revolver(0x102E),"M249 SAW uses the machine-gun artwork; Beryl stays an assault rifle");
 expect(hazeShotgun::effectivePellets({63},3)==64,"display uses the actual saturating per-shell pellet bound");
 std::cout<<"workbench_stats: "<<checks<<" checks passed\n";
}
