// keyword weapon registry, pure policy (RegistryPolicy.h).
// `weapon_registry --emit <file>` also writes the per-original keyword list the
// ESP builder (project/weapon_registry/build_registry_esp.py) consumes, so
// the ESP and the runtime check share one definition.
#include "../src/RegistryPolicy.h"
#include <cassert>
#include <cstring>
#include <fstream>
#include <iostream>
#include <set>
using namespace hazeRegistry;
static std::size_t row(unsigned local){for(std::size_t i=0;i<originals;++i)if(variants[i].id==local)return i;assert(false);return 0;}
static void defaultsMatchCode(){
 std::array<unsigned,6> cls{};std::array<unsigned,static_cast<unsigned>(Anim::count)> anim{};unsigned active=0;
 for(std::size_t i=0;i<originals;++i){
  const auto& v=variants[i];if(retired(v.id))continue;++active;
  const auto d=defaults(v);++cls[d.cls];++anim[static_cast<unsigned>(d.anim)];
  assert(d.caliber==d.cls);                                     // separate dimensions, same default value
  // Same answers the existing runtime derives (Plugin.cpp fireMode/cyclingWeapon/pumpWeapon, ReloadMechanism).
  const auto sg=hazeShotgun::specification(v.id);
  assert((d.trigger==Trigger::automatic)==(sg?hazeShotgun::automaticAction(sg):v.mode==ufg::FireMode::automatic));
  assert((d.action==Action::bolt)==(v.mode==ufg::FireMode::bolt)&&(d.action==Action::pump)==hazeShotgun::isPump(v.id));
  assert((d.feed==Feed::revolver)==ufg::revolver(v.id)&&(d.feed!=Feed::magazine)==ufg::individualRounds(v.id));
  assert(d.longGun==(v.cal!=2));
 }
 assert(active==hazeGun::registeredRows);   // from gun_table.json (was 44)
 assert((cls==std::array<unsigned,6>{13,8,7,8,5,7}));
 assert(hazeGun::machineGun(0x102E)&&!hazeGun::machineGun(0x102F)&&!hazeGun::machineGun(0x801)&&variants[row(0x102E)].cal==0&&defaults(variants[row(0x102E)]).anim==Anim::rifle);
 assert(hazeGun::akimbo(0x1031)&&!hazeGun::akimbo(0x1007)&&baseKeyword(row(0x1031))==0x3480);
 const auto minigun=defaults(variants[row(0x1030)]);
 assert(hazeGun::machineGun(0x1030)&&minigun.cls==0&&minigun.caliber==0&&minigun.anim==Anim::rifle&&
        minigun.trigger==Trigger::automatic&&minigun.feed==Feed::magazine);
 // OAR-verified clip families (oar/OAR_REVIEW_KO.md).
 assert((anim==std::array<unsigned,12>{21,8,3,1,1,5,2,2,2,1,1,1}));
 assert(defaults(variants[row(0x102C)]).anim==Anim::boltSniper&&defaults(variants[row(0x1011)]).anim==Anim::mosin&&defaults(variants[row(0x1012)]).anim==Anim::huntingRifle);
 const auto m1887=defaults(variants[row(0x101E)]);assert(m1887.anim==Anim::m1887&&m1887.action==Action::pump&&m1887.feed==Feed::shellInsert&&m1887.trigger==Trigger::semi);
 const auto r870=defaults(variants[row(0x101B)]);assert(r870.anim==Anim::pump870&&r870.action==Action::pump);
 const auto db=defaults(variants[row(0x1025)]);assert(db.anim==Anim::breakShotgun&&db.trigger==Trigger::automatic&&db.feed==Feed::shellInsert&&db.action==Action::selfLoading);
 const auto aa=defaults(variants[row(0x101A)]);assert(aa.anim==Anim::shotgunMag&&aa.feed==Feed::magazine&&!aa.fireOnly);
 assert(defaults(variants[row(0x1024)]).fireOnly&&defaults(variants[row(0x1005)]).boltAudio&&!defaults(variants[row(0x1012)]).boltAudio);
 assert(defaults(variants[row(0x1011)]).scope&&!defaults(variants[row(0x100A)]).scope&&defaults(variants[row(0x1019)]).feed==Feed::revolver);
 const auto mk14=defaults(variants[row(0x100A)]);assert(mk14.cls==3&&mk14.trigger==Trigger::semi&&mk14.anim==Anim::dmr);
}
static void keywordLayout(){
 std::set<std::uint32_t> seen;
 for(std::size_t i=0;i<originals;++i){
  const auto k=baseKeyword(i);
  if(retired(variants[i].id)){assert(k==0);continue;}
  assert(((k>=0x3401&&k<=0x342F)||(k>=0x3480&&k<=0x34EF))&&seen.insert(k).second);   // 0x342D M249 SAW, 0x342E Beryl; second block 0x3480..0x34EF
 }
 assert(baseKeywordSlot(0)==0x3401&&baseKeywordSlot(46)==0x342F&&baseKeywordSlot(47)==0x3480&&baseKeywordSlot(158)==0x34EF&&baseKeywordSlot(159)==0&&baseKeywordCapacity==159);
 assert(seen.size()==hazeGun::registeredRows&&baseKeyword(0)==0x3401&&baseKeyword(row(0x102D))==0x342C&&baseKeyword(row(0x102E))==0x342D&&baseKeyword(row(0x102F))==0x342E&&baseKeyword(row(0x1030))==0x342F);
 // Dimension ranges never overlap each other or the base range.
 assert(kwClassFirst+5<kwTriggerFirst&&kwTriggerFirst+1<kwActionFirst&&kwActionFirst+2<kwFeedFirst&&
        kwFeedFirst+2<kwAnimFirst&&kwAnimFirst+11<kwBoltAudio&&kwLongGun==0x3463);
 // Caliber = the existing HazeAmmoClass* keywords (no duplicate set).
 for(unsigned c=0;c<6;++c)assert(caliberKeyword(c)==0x2820+c);
}
static void originalKeywords(){
 std::size_t total=0;
 for(std::size_t i=0;i<originals;++i){
  const auto k=keywordsOf(i);
  if(retired(variants[i].id)){assert(k.count==0);continue;}
  assert(k.count>=7&&k.count<=k.ids.size());total+=k.count;
  std::set<std::uint32_t> one(k.ids.begin(),k.ids.begin()+k.count);assert(one.size()==k.count);
  // Feeding the list back through the runtime reader gives "consistent".
  const auto d=defaults(variants[i]);
  Tags t;t.isOriginal=true;t.profiles=1;t.profile=static_cast<unsigned>(i);
  t.cls=d.cls;t.caliber=d.caliber;t.trigger=d.trigger;t.action=d.action;t.feed=d.feed;t.anim=d.anim;
  t.boltAudio=d.boltAudio;t.fireOnly=d.fireOnly;t.scope=d.scope;t.longGun=d.longGun;
  assert(checkOriginal(t,i)==Mismatch::none);
  assert(one.contains(baseKeyword(i))&&one.contains(caliberKeyword(d.caliber))&&one.contains(kwClassFirst+d.cls));
 }
 assert(total>=hazeGun::registeredRows*7);
 // Mismatch cases (log only at runtime).
 const auto i=row(0x801);const auto d=defaults(variants[i]);
 Tags t;t.profiles=1;t.profile=static_cast<unsigned>(i);t.cls=d.cls;t.caliber=d.caliber;t.trigger=d.trigger;t.action=d.action;t.feed=d.feed;t.anim=d.anim;t.longGun=true;
 assert(checkOriginal(t,i)==Mismatch::none);
 {auto x=t;x.managed=true;assert(checkOriginal(x,i)==Mismatch::managed);}
 {auto x=t;x.profiles=0;assert(checkOriginal(x,i)==Mismatch::profile);x.profiles=1;x.profile=0;assert(checkOriginal(x,row(0x1004))==Mismatch::profile);}
 {auto x=t;x.conflict=true;assert(checkOriginal(x,i)==Mismatch::conflict);}
 {auto x=t;x.anim.reset();assert(checkOriginal(x,i)==Mismatch::dimension);}           // stale record: keyword missing
 {auto x=t;x.scope=true;assert(checkOriginal(x,i)==Mismatch::dimension);}
}
static Tags clone(unsigned local){Tags t;t.managed=true;t.profiles=1;t.profile=static_cast<unsigned>(row(local));return t;}
static void validation(){
 auto t=clone(0x801);assert(validate(t,0)==Reject::none);
 {auto x=t;x.managed=false;assert(validate(x,0)==Reject::notManaged);}
 {auto x=t;x.isOriginal=true;assert(validate(x,0)==Reject::original);}
 {auto x=t;x.profiles=0;assert(validate(x,0)==Reject::profileCount);x.profiles=2;assert(validate(x,0)==Reject::profileCount);}
 {auto x=clone(0x1014);assert(validate(x,0)==Reject::retiredProfile);}
 {auto x=t;x.sameWeaponType=false;assert(validate(x,0)==Reject::weaponType);}
 {auto x=t;x.conflict=true;assert(validate(x,0)==Reject::conflict);}
 // Restating the profile's own values is allowed; any different value is an override (not yet supported).
 {auto x=t;x.cls=0;x.caliber=0;x.trigger=Trigger::automatic;x.action=Action::selfLoading;x.feed=Feed::magazine;x.anim=Anim::rifle;x.longGun=true;assert(validate(x,0)==Reject::none);}
 {auto x=clone(0x100A);x.trigger=Trigger::automatic;assert(validate(x,0)==Reject::overrideUnsupported);} // automatic DMR: later, with review
 {auto x=t;x.cls=3;assert(validate(x,0)==Reject::overrideUnsupported);}
 {auto x=t;x.caliber=4;assert(validate(x,0)==Reject::overrideUnsupported);}
 {auto x=t;x.anim=Anim::dmr;assert(validate(x,0)==Reject::overrideUnsupported);}
 {auto x=t;x.scope=true;assert(validate(x,0)==Reject::overrideUnsupported);}
 {auto x=clone(0x101C);x.longGun=true;x.fireOnly=true;x.feed=Feed::shellInsert;assert(validate(x,0)==Reject::none);}
 assert(validate(t,extraCapacity-1)==Reject::none&&validate(t,extraCapacity)==Reject::capacity);
}
// F1/F2: the same helpers syncWeapon and the firearm set use, on the
// real slot layout (originals [0,46) then extras contiguous, unused extras = nullptr;
// Plugin.cpp fills guns exactly like this at DataLoaded). Form/Weapon mirror the
// TESForm* (equipped object) vs TESObjectWEAP* (slot) comparison.
struct Form{int id=0;};
struct Weapon:Form{};
static void slotSelection(){
 static std::array<Weapon,slots> pool{};
 static Weapon foreign;                           // a non-Haze weapon
 static Form spell;                               // a non-weapon equipped object
 for(std::size_t extras:{std::size_t{0},std::size_t{1},std::size_t{63},std::size_t{64}}){
  std::array<Weapon*,slots> guns{};
  for(std::size_t i=0;i<originals;++i)guns[i]=&pool[i];
  for(std::size_t k=0;k<extras;++k)guns[originals+k]=&pool[originals+k];
  // Empty right hand: never a slot, whatever the number of unused (null) slots.
  assert(!slotOfEquipped(guns,static_cast<const Form*>(nullptr)));
  assert(!slotOfEquipped(guns,static_cast<const Weapon*>(nullptr)));
  // Non-Haze weapon / non-weapon object: no slot.
  assert(!slotOfEquipped(guns,static_cast<const Form*>(&foreign))&&!slotOfEquipped(guns,&spell));
  // Every original (retired rows included, as in the ESP) and every registered extra selects its own slot.
  for(std::size_t i=0;i<originals+extras;++i){auto s=slotOfEquipped(guns,static_cast<const Form*>(&pool[i]));assert(s&&*s==i);}
  // A weapon whose extra slot is not filled is not a Haze gun here.
  if(extras<extraCapacity)assert(!slotOfEquipped(guns,static_cast<const Form*>(&pool[originals+extras])));
  // Firearm set: only real weapons, all of them.
  std::set<const Weapon*> firearms;std::size_t calls=0;
  forEachWeapon(guns,[&](Weapon* w){++calls;firearms.insert(w);});
  assert(calls==originals+extras&&firearms.size()==originals+extras&&!firearms.contains(nullptr));
  for(std::size_t i=0;i<originals+extras;++i)assert(firearms.contains(&pool[i]));
 }
}
static void emit(const char* path){
 std::ofstream out(path,std::ios::binary);
 out<<"{\"rows\":[\n";
 bool first=true;
 for(std::size_t i=0;i<originals;++i){
  const auto k=keywordsOf(i);if(!k.count)continue;
  out<<(first?"":",\n")<<" {\"local\":"<<variants[i].id<<",\"cal\":"<<variants[i].cal<<",\"keywords\":[";first=false;
  for(std::size_t j=0;j<k.count;++j)out<<(j?",":"")<<k.ids[j];
  out<<"]}";
 }
 out<<"\n]}\n";
}
int main(int argc,char** argv){
 defaultsMatchCode();keywordLayout();originalKeywords();validation();slotSelection();
 if(argc==3&&std::strcmp(argv[1],"--emit")==0){emit(argv[2]);std::cout<<"emitted "<<argv[2]<<"\n";}
 std::cout<<"weapon registry passed\n";
}
