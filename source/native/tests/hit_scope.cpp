// F1 safety regressions compile the real candidate HitConditions.h with only
// game types adapted. No assertion expects the previously observed unsafe result.
#include "../src/HitConditions.h"
#include <cassert>
#include <iostream>
#include <thread>
using namespace hazeHit;
static RE::TESObjectWEAP gun,otherGun;
static void reset(){assert(active==nullptr);clearClosed();}
static RE::HitData make(const RE::Actor& victim,std::uint32_t projectile=1,std::uint32_t shooter=7){
 RE::HitData h{};h.weapon=&gun;h.target.value=victim.handle?victim.handle:victim.id;
 h.sourceRef.value=projectile;h.aggressor.value=shooter;return h;
}
static void located(RE::HitData& h,float damage=20){
 h.totalDamage=damage;record(h,Stage::afterLocation);auto s=current(h);assert(s);
 s->locationKnown=true;s->extra=hazeLocation::expansion::Location::equipment_shield;
}
static void unknown(const RE::HitData& h){auto s=current(h);assert(s&&!s->locationConfirmed()&&!s->damage.has(Stage::afterLocation));}
void hazeOuter(){
 reset();RE::Actor a{100};auto h=make(a);h.flags.set(RE::HitData::Flag::kCritical);
 {Scope haze(h,&a,true,1);h.totalDamage=10;record(h,Stage::engine);h.totalDamage=8;record(h,Stage::race);
  h.totalDamage=9;record(h,Stage::perks);assert(!current(h)->locationConfirmed());
  {Scope cif(h,&a,false,1);assert(current(h)->joins==1);located(h,18);}
  auto s=current(h);assert(s&&s->joins==0&&s->damage.get(Stage::race)==8&&s->damage.get(Stage::afterLocation)==18);
  assert(!s->damage.locationFirst()&&s->critical.flag&&s->cif==Cif::joined&&s->locationConfirmed());
 }
 assert(!current(h)&&!active);
}
void closedCifNeverAdopted(){
 reset();RE::Actor a{100};auto h=make(a);
 {Scope cif(h,&a,false,1);located(h);assert(!current(h)->locationConfirmed());}
 // Same address, target, weapon, projectile/aggressor handles and flags. This
 // could be the same engine hit or a later hit; there is no immutable call token.
 {Scope haze(h,&a,true,1);unknown(h);assert(h.totalDamage==20);record(h,Stage::engine);}
 assert(!active);
 // Address reuse after a skipped hook cannot import the closed callback either.
 {Scope cif(h,&a,false,1);located(h,91);}
 {Scope haze(h,&a,true,1);unknown(h);assert(current(h)->extra==hazeLocation::expansion::Location::none);}
}
void interveningHits(){
 reset();RE::Actor a{101},b{202};auto A=make(a,11),B=make(b,22);
 {Scope ca(A,&a,false,11);located(A,24);}
 {Scope cb(B,&b,false,22);located(B,13);}
 {Scope hb(B,&b,true,22);unknown(B);}
 {Scope ha(A,&a,true,11);unknown(A);}
 // Reversing completion order does not make closed records more trustworthy.
 {Scope ca(A,&a,false,11);located(A,24);}
 {Scope cb(B,&b,false,22);located(B,13);}
 {Scope ha(A,&a,true,11);unknown(A);}
 {Scope hb(B,&b,true,22);unknown(B);}
}
void nestedDifferentHit(){
 reset();RE::Actor a{100},b{200};auto outer=make(a,1),inner=make(b,2);
 {Scope h(outer,&a,true,1);record(outer,Stage::race);auto parent=current(outer);
  {Scope nested(inner,&b,true,2);record(inner,Stage::engine);assert(current(inner)&&!current(outer));
   {Scope cb(inner,&b,false,2);located(inner);}
   assert(current(inner)->locationConfirmed()&&!parent->locationConfirmed());
  }
  assert(current(outer)==parent&&parent->damage.has(Stage::race)&&!parent->locationConfirmed());
  // Closed inner CIF-before-Haze stays unknown even within the same parent frame.
  {Scope cb(inner,&b,false,2);located(inner);}
  {Scope hb(inner,&b,true,2);unknown(inner);}
  assert(current(outer)==parent&&parent->target==100);
 }
 assert(!active);
}
void unmatchedNested(){
 reset();RE::Actor a{101},b{202};auto A=make(a,11),B=make(b,22);
 {Scope ha(A,&a,true,11);record(A,Stage::race);{Scope cb(B,&b,false,22);located(B,91);}
  assert(current(A)&&current(A)->damage.has(Stage::race));}
 B.flags.set(RE::HitData::Flag::kSneakAttack);
 {Scope hb(B,&b,true,22);unknown(B);assert(current(B)->sneakAttack&&current(B)->cif==Cif::none);}
}
void identityChangesDoNotJoin(){
 // Exact identity + live enclosing role is required. Differences in any handle,
 // resolved fallback projectile, target object, weapon or flags isolate a child.
 for(int variant=0;variant<8;++variant){
  reset();RE::Actor a{100},other{100};other.handle=900;auto h=make(a);std::uint32_t p=1;
  {Scope haze(h,&a,true,1);auto parent=current(h);RE::Actor* victim=&a;
   if(variant==0)h.sourceRef.value=99;
   if(variant==1)h.aggressor.value=99;
   if(variant==2)h.target.value=99;
   if(variant==3)victim=&other;
   if(variant==4)h.weapon=&otherGun;
   if(variant==5)h.flags.set(RE::HitData::Flag::kBlocked);
   if(variant==6)p=99;
   if(variant==7){other.id=200;victim=&other;}
   {Scope cif(h,victim,false,p);assert(current(h)!=parent);located(h);assert(!current(h)->locationConfirmed());}
   assert(current(h)==parent);unknown(h);
  }
 }
}
void fallbackProjectileProof(){
 reset();RE::Actor a{100};auto h=make(a,0);
 {Scope haze(h,&a,true,21);auto parent=current(h);
  {Scope cif(h,&a,false,22);assert(current(h)!=parent);located(h);}
  unknown(h);assert(parent->projectile==21&&parent->source==0);
  {Scope cif(h,&a,false,21);located(h);}
  assert(parent->locationConfirmed());
 }
 // Unknown effective projectile cannot confirm even a live matching sourceRef.
 {Scope haze(h,&a,true,0);{Scope cif(h,&a,false,0);located(h);}unknown(h);}
}
void sameRoleReentryIsIsolated(){
 reset();RE::Actor a{100};auto h=make(a);
 {Scope haze(h,&a,true,1);auto parent=current(h);
  {Scope nestedHaze(h,&a,true,1);assert(current(h)!=parent);record(h,Stage::perks);}
  assert(current(h)==parent&&!parent->damage.has(Stage::perks));
  {Scope cif(h,&a,false,1);located(h);assert(parent->joins==1);
   {Scope duplicate(h,&a,false,1);assert(current(h)!=parent&&parent->joins==1);located(h,91);}
   assert(current(h)==parent&&parent->damage.get(Stage::afterLocation)==20);
  }
  assert(parent->joins==0&&parent->locationConfirmed());
 }
 // A CIF function is not a whole engine-call boundary for an inner Haze hook.
 {Scope cif(h,&a,false,1);located(h);auto outer=current(h);
  {Scope haze(h,&a,true,1);assert(current(h)!=outer);unknown(h);}
  assert(current(h)==outer&&!outer->locationConfirmed());}
}
void sessionAndCopies(){
 reset();RE::Actor a{100};auto h=make(a);Snapshot copy;
 {Scope haze(h,&a,true,1);{Scope cif(h,&a,false,1);located(h);}
  auto s=current(h);assert(s->locationConfirmed());copy=*s;assert(!copy.live()&&!copy.locationConfirmed());
  const auto capturedSession=s->session;newSession();assert(s->session==capturedSession);
  assert(!s->live()&&!s->locationConfirmed()&&!current(h));
  record(h,Stage::perks);assert(!s->damage.has(Stage::perks));
  const auto reads=a.reads;health(*s,&a);assert(a.reads==reads);
  {Scope fresh(h,&a,true,1);unknown(h);assert(current(h)->session!=capturedSession);}
  assert(!current(h));
 }
 assert(!copy.locationConfirmed());
 {Scope fresh(h,&a,true,1);{Scope cif(h,&a,false,1);located(h);}assert(current(h)->locationConfirmed());}
}
void boundedNoRetention(){
 reset();RE::Actor a{100};auto h=make(a);
 // No age window or capacity-dependent adoption: repeated callbacks release
 // stack-owned state immediately, even thousands of equal identities later.
 for(unsigned i=0;i<4096;++i){Scope c(h,&a,false,1);located(h);}
 assert(!active);{Scope haze(h,&a,true,1);unknown(h);}
}
void earlyReturns(){
 reset();RE::Actor a{100};auto h=make(a);
 {Scope haze(h,&a,true,1);unknown(h);}
 {Scope haze(h,&a,true,1);unknown(h);}
 {Scope cif(h,&a,false,1);}assert(!active);
 {Scope haze(h,&a,true,1);unknown(h);}
}
void lazyHealth(){
 reset();RE::Actor a{100,180,150},b{200};auto h=make(a);
 {Scope haze(h,&a,true,1);assert(a.reads==0);
  auto hp=health(*current(h),&a);assert(a.reads==2&&hp.current==180&&hp.maximum==180&&hp.lost()==0);
  health(*current(h),&a);assert(a.reads==2);health(*current(h),&b);assert(b.reads==0);}
}
void threadIsolation(){
 reset();RE::Actor a{100};auto h=make(a);
 {Scope haze(h,&a,true,1);auto outer=current(h);
  std::thread t([&]{assert(!current(h)&&!active);Scope cif(h,&a,false,1);located(h);assert(!current(h)->locationConfirmed());});t.join();
  assert(current(h)==outer);unknown(h);}
}
// CIF-before-Haze handoff. The CIF callback offers (only when not joined); the Haze hook takes first.
static CifResult headAt(){CifResult r;r.known=true;r.region=hazeLocation::Region::head;r.factor=2.5f;return r;}
void cifBeforeHazeAdopted(){
 reset();RE::Actor a{100};auto h=make(a,5);
 {Scope cif(h,&a,false,5);located(h);assert(!current(h)->terminal);offerCif(h,5,headAt());}
 const auto taken=takeCif();assert(taken.key==&h&&!takeCif().key);   // taken once, then empty
 {Scope haze(h,&a,true,5);auto s=current(h);assert(adopt(*s,taken)&&s->cif==Cif::adopted&&s->locationConfirmed());
  assert(s->region==hazeLocation::Region::head&&s->locationFactor==2.5f&&!adopt(*s,taken));}   // adopted once
 assert(!active);
}
void cifOfferMismatches(){
 reset();RE::Actor a{100},b{200};auto h=make(a,5),other=make(b,6);
 offerCif(h,5,headAt());auto r=takeCif();
 {Scope haze(h,&a,true,6);assert(!adopt(*current(h),r));unknown(h);}            // other projectile
 {Scope haze(other,&b,true,5);assert(!adopt(*current(other),r));unknown(other);}  // other HitData and target
 {Scope haze(h,&a,true,5);auto s=current(h);newSession();assert(!adopt(*s,r));}   // load in between: snapshot no longer live
 offerCif(h,5,headAt());r=takeCif();newSession();
 {Scope haze(h,&a,true,5);assert(!adopt(*current(h),r));unknown(h);}            // offered in the old session
 {Scope haze(h,&a,true,5);assert(!adopt(*current(h),CifResult{}));unknown(h);}    // nothing offered
 {Scope cif(h,&a,false,5);offerCif(h,5,headAt());r=takeCif();assert(!adopt(*current(h),r));}   // not a Haze hit
 assert(!active);
}
void joinedStillWins(){
 reset();RE::Actor a{100};auto h=make(a,5);
 {Scope haze(h,&a,true,5);{Scope cif(h,&a,false,5);located(h);}auto s=current(h);
  assert(s->cif==Cif::joined&&!adopt(*s,(offerCif(h,5,headAt()),takeCif())));}  // a joined hit never adopts
 assert(!active);
}
static RE::HitData sneakHit(const RE::Actor& victim,std::uint32_t projectile){
 auto h=make(victim,projectile);
 h.flags.set(RE::HitData::Flag::kSneakAttack);
 h.totalDamage=80.f;
 h.bonusHealthDamageMult=2.f;
 return h;
}
static bool damageNear(float damage,float expected){return std::abs(damage-expected)<.0001f;}
void sneakInvocationIsolation(){
 using haze::marksmanship::SneakMode;
 RE::Actor actor{100};
 auto h=sneakHit(actor,1);
 {
  Scope haze(h,&actor,true,1);
  assert(current(h)->sneakMultiplier==2.f);
  assert(applySneak(h,{1.25f,SneakMode::multiply},0.f));
  assert(!applySneak(h,{1.25f,SneakMode::multiply},0.f));
  assert(h.totalDamage==100.f&&h.bonusHealthDamageMult==2.5f&&current(h)->sneakMultiplier==2.5f);
  assert(h.sneakAttackBonus==100.f);
  auto nested=sneakHit(actor,2);
  {
   Scope hit(nested,&actor,true,2);
   assert(!applySneak(h,{1.25f,SneakMode::multiply},0.f));
   assert(applySneak(nested,{1.5f,SneakMode::multiply},0.f));
   assert(nested.totalDamage==120.f&&current(nested)->sneakMultiplier==3.f);
  }
  assert(h.totalDamage==100.f&&current(h)->sneakMultiplier==2.5f);
 }
 // A later engine hit can reuse the address with a fresh damage and metadata.
 h=sneakHit(actor,3);
 Scope reused(h,&actor,true,3);
 assert(applySneak(h,{1.25f,SneakMode::multiply},0.f));
 assert(h.totalDamage==100.f&&h.bonusHealthDamageMult==2.5f);
}
void sneakCifOrderAndOwnership(){
 RE::Actor actor{100};
 auto h=sneakHit(actor,1);
 {
  Scope haze(h,&actor,true,1);
  assert(applySneak(h,{2.8f},3.1f));
  assert(!resolveSneakLocation(h,true));
  {Scope otherProjectile(h,&actor,false,2);assert(!resolveSneakLocation(h,true));}
  {
   Scope cif(h,&actor,false,1);
   h.totalDamage*=1.5f;
   assert(resolveSneakLocation(h,true));
   assert(!resolveSneakLocation(h,true));
  }
  assert(!resolveSneakLocation(h,true));
  assert(damageNear(h.totalDamage,186.f)&&current(h)->sneakMultiplier==h.bonusHealthDamageMult);
  assert(h.bonusHealthDamageMult==3.1f&&h.sneakAttackBonus==100.f);
 }
 h=sneakHit(actor,2);
 {
  Scope cif(h,&actor,false,2);
  assert(!applySneak(h,{3.1f},0.f));
  h.totalDamage*=1.5f;
  offerCif(h,2,headAt());
 }
 const auto offered=takeCif();
 Scope haze(h,&actor,true,2);
 assert(adopt(*current(h),offered)&&current(h)->locationConfirmed());
 assert(applySneak(h,{3.1f},0.f));
 assert(!resolveSneakLocation(h,true));
 assert(damageNear(h.totalDamage,186.f)&&current(h)->sneakMultiplier==3.1f);
}
void sneakInvalidation(){
 RE::Actor actor{100};
 auto h=sneakHit(actor,1);
 {
  Scope haze(h,&actor,true,1);
  assert(applySneak(h,{2.8f},3.1f));
  newSession();
  assert(!applySneak(h,{2.8f},3.1f));
  {Scope cif(h,&actor,false,1);assert(!resolveSneakLocation(h,true));}
  assert(damageNear(h.totalDamage,112.f)&&h.bonusHealthDamageMult==2.8f);
 }
 {
  h=make(actor,2);
  Scope ordinary(h,&actor,true,2);
  assert(!applySneak(h,{2.8f},3.1f)&&std::isnan(current(h)->sneakMultiplier));
 }
 h=sneakHit(actor,3);
 Scope haze(h,&actor,true,3);
 assert(applySneak(h,{2.8f},3.1f));
 {Scope cif(h,&actor,false,3);h.bonusHealthDamageMult=4.f;assert(!resolveSneakLocation(h,true));}
 assert(damageNear(h.totalDamage,112.f)&&current(h)->sneakMultiplier==4.f);
}
int main(){
 hazeOuter();closedCifNeverAdopted();interveningHits();nestedDifferentHit();unmatchedNested();
 identityChangesDoNotJoin();fallbackProjectileProof();sameRoleReentryIsIsolated();sessionAndCopies();
 boundedNoRetention();earlyReturns();lazyHealth();threadIsolation();
 cifBeforeHazeAdopted();cifOfferMismatches();joinedStillWins();
 sneakInvocationIsolation();sneakCifOrderAndOwnership();sneakInvalidation();
 std::cout<<"Hit scope regressions passed, including sneak invocation ownership, CIF order, and session invalidation\n";
}
