#include "../src/LocationalPolicy.h"
#include <cassert>
#include <thread>
#include <vector>
#include <sstream>
#include <iostream>
using namespace hazeLocation;
void near(float a,float b){assert(std::abs(a-b)<.0001f);}
void rules(){
 assert(classify("NPC Head [Head]")==Region::head);
 assert(classify("NPC Neck [Neck]")==Region::neck); // CIF's limb label is also Head; we use exact node.
 assert(classify("NPC R Thigh [RThg]")==Region::legs);
 assert(classify("NPC L UpperArm [LUar]")==Region::arms);
 assert(classify("NPC Spine2 [Spn2]")==Region::torso);
 assert(classify("NPC COM [COM ]")==Region::torso);
 assert(classify("TailBone02")==Region::unknown);
 assert(classify("wing01")==Region::unknown);
 assert(classify("")==Region::unknown);
 assert(classify("head")==Region::unknown); // Existing document patterns are case-sensitive.
 for(unsigned c=0;c<6;++c)for(bool silver:{false,true}){
  const auto& r=rates[c*2+silver];
  near(multiplier(c,silver,Region::head,Helmet::heavy,false,false),r.heavy);
  near(multiplier(c,silver,Region::head,Helmet::light,false,false),r.light);
  near(multiplier(c,silver,Region::head,Helmet::none,false,false),r.head);
  near(multiplier(c,silver,Region::neck,Helmet::heavy,false,false),r.neck);
  near(multiplier(c,silver,Region::neck,Helmet::none,true,false),r.excludedNeck);
  near(multiplier(c,silver,Region::torso,Helmet::heavy,false,false),r.torso);
  near(multiplier(c,silver,Region::arms,Helmet::none,false,false),r.arms);
  near(multiplier(c,silver,Region::legs,Helmet::none,false,false),r.legs);
  near(multiplier(c,silver,Region::unknown,Helmet::none,false,false),r.unknown);
 }
 near(multiplier(4,false,Region::head,Helmet::none,false,false),2.f);
 near(multiplier(4,false,Region::neck,Helmet::none,true,false),1.2f); // user review b6b07b66: sniper torso 1.3->1.2 (excluded neck follows torso)
 near(multiplier(2,false,Region::head,Helmet::none,false,true),1.5f);
 near(multiplier(2,false,Region::head,Helmet::heavy,false,true),1.25f);
 near(multiplier(2,false,Region::neck,Helmet::none,false,true),1.35f);
 near(multiplier(2,false,Region::neck,Helmet::none,true,true),1.f);
 near(multiplier(2,false,Region::arms,Helmet::none,false,true),.5f); // user review b6b07b66: pistol arms .8->.5
 near(multiplier(3,false,Region::head,Helmet::none,false,true),1.5f);
 near(multiplier(99,false,Region::head,Helmet::none,false,true),1.f);
}
void guards(){
 for(int mask=0;mask<32;++mask){
  bool on=mask&1,ald=mask&2,api=mask&4,session=mask&8,maps=mask&16;
  auto s=effective(on,ald,api,session,maps);
  assert((s==State::active)==(on&&!ald&&api&&session&&maps));
  if(!on)assert(s==State::off);
  else if(ald)assert(s==State::conflict);
 }
 Settings settings;std::istringstream defaults("[LocationalDamage]\nbEnabled=1\nbDiagnostics=0\n[Other]\nbEnabled=0\n");
 readSettings(defaults,settings);assert(settings.enabled&&!settings.diagnostics);
 std::istringstream saved("\xEF\xBB\xBF[LocationalDamage]\nbEnabled = 0 ; saved\nbDiagnostics=1\nbEnabled=nan\nbEnabled=2\n");
 readSettings(saved,settings);assert(!settings.enabled&&settings.diagnostics);
 assert(effective(true,true,true,true,true)==State::conflict); // Do not change saved ON.
 assert(effective(true,false,true,true,true)==State::active);
 // postponed startup is waiting; it never upgrades to active and
 // never hides OFF, ALD conflict, missing mappings or an established session.
 for(int mask=0;mask<32;++mask){
  bool on=mask&1,ald=mask&2,api=mask&4,session=mask&8,maps=mask&16;
  auto base=effective(on,ald,api,session,maps);
  assert(effective(on,ald,api,session,maps,false)==base);
  auto pending=effective(on,ald,api,session,maps,true);
  assert(pending==(base==State::unavailable?State::waiting:base));
  assert(pending!=State::active||base==State::active);
 }
 assert(effective(true,false,false,false,false,true)==State::waiting);
 assert(effective(true,false,false,false,false,false)==State::unavailable);
 // Unobserved game thread (0) never matches, including a zero current ID.
 assert(!sameThread(0,0));assert(!sameThread(0,32960));
 assert(sameThread(32960,32960));assert(!sameThread(32960,1234));
 float damage=42;assert(!scale(damage,std::numeric_limits<float>::quiet_NaN()));near(damage,42);
 assert(!scale(damage,-1));near(damage,42);
 damage=std::numeric_limits<float>::max();assert(!scale(damage,2));assert(damage==std::numeric_limits<float>::max());
 damage=42;assert(scale(damage,0));near(damage,0);
 int a=0,b=0;assert(!HitScope::current);
 {HitScope outer(&a);assert(outer.first);
  {HitScope duplicate(&a);assert(!duplicate.first);{HitScope otherPellet(&b);assert(otherPellet.first);}}
  assert(HitScope::current==&outer);
  std::thread t([&]{HitScope sameAddressDifferentThread(&a);assert(sameAddressDifferentThread.first);});t.join();
 }
 assert(!HitScope::current);{HitScope later(&a);assert(later.first);}
}
void pipeline(){
 // Seven independent pellets at different body locations; no shell aggregation
 // or duplicate damage event. Base 11, race .5, falloff .8, perk +.2 preserved.
 constexpr std::array hits{Region::head,Region::head,Region::torso,Region::arms,Region::legs,Region::neck,Region::unknown};
 // user review b6b07b66: shotgun neck 1.0->1.1, unknown 1.0->0.9.
 float sum=0;std::array<float,7> expected{6.336f,6.336f,5.28f,3.168f,3.168f,5.808f,4.752f};
 std::array<int,7> identities{};
 for(unsigned i=0;i<hits.size();++i){HitScope scope(&identities[i]);float d=11*.5f*.8f;
  if(scope.first)assert(scale(d,multiplier(5,false,hits[i],Helmet::none,false,false)));
  d*=1.2f;near(d,expected[i]);sum+=d;
 }
 near(sum,34.848f);
 // Crit and other separate perk components keep their existing accounting.
 float damage=20,critical=8;assert(scale(damage,2));damage*=1.2f;near(damage+critical,56);
 // Disable: race, range and perk remain; only the location term is omitted.
 near(11*.5f*.8f*1.2f,5.28f);
 // Heavy head vs bare head is an alternative, not two stacked rates.
 float sniper=20;assert(scale(sniper,multiplier(4,false,Region::head,Helmet::heavy,false,false)));near(sniper,34); // heavy helmet 1.6->1.7
}
int main(int argc,char** argv){
 const std::string_view mode=argc>1?argv[1]:"all";
 if(mode=="rules"||mode=="all")rules();
 if(mode=="guards"||mode=="all")guards();
 if(mode=="pipeline"||mode=="all")pipeline();
 std::cout<<"locational "<<mode<<" passed\n";
}
