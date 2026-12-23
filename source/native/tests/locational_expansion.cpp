// additional hit locations (generated data + pure policy).
#include "../src/LocationalExpansion.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>
using namespace hazeLocation;
using namespace hazeLocation::expansion;
static bool near(float a,float b){return std::fabs(a-b)<1e-5f;}
static int profile(std::string_view id){for(std::size_t i=0;i<profileIDs.size();++i)if(profileIDs[i]==id)return int(i);return -1;}
void classification(){
 assert(locationCount==25&&nodes.size()==276&&skeletons.size()==69&&profileIDs.size()==48);
 for(const auto& row:skeletons)assert(profileForSkeleton(row.path)==row.profile);
 assert(profileForSkeleton("actors\\character\\character assets\\skeleton.nif")==profile("BM_NPCs.json:0"));
 assert(profileForSkeleton("Actors\\Character\\Character Assets\\skeleton.nif")==-1); // caller lower-cases first
 assert(npcFallbackProfile==profile("Haze_HumanoidFallback.json:0"));
 for(const auto& row:nodes){
  assert(classifyNode(row.profile,row.node,row.limb)==row.location);
  assert(classifyNode(row.profile,row.node,"NotTheRecordedLimb")==Location::none); // exact CIF limb only
  assert(!equipment(row.location));                                                 // rows never produce equipment
 }
 assert(classifyNode(-1,"NPC Tail1","Tail")==Location::none&&classifyNode(0,"","Tail")==Location::none);
 // Same node name, different anatomy by profile and CIF limb.
 assert(classifyNode(profile("BM_Creatures.json:11"),"NPC COM","Tail")==Location::mechanical_com);
 assert(classifyNode(profile("BM_Creatures.json:11"),"NPC ChassisLid","Tail")==Location::mechanical_chassis_lid);
 assert(classifyNode(profile("BM_Creatures.json:8"),"NPC COM","Torso")==Location::torso_lower);
 assert(classifyNode(profile("BM_Creatures.json:8"),"NPC Tail3","Tail")==Location::tail);
 assert(classifyNode(profile("BM_Creatures.json:8"),"NPC Jaw","Head")==Location::jaw);
 assert(classifyNode(profile("BM_Creatures.json:8"),"NPC LUpArm1","ArmLeft")==Location::wing_left);
 assert(classifyNode(profile("BM_Animals.json:10"),"Mammoth Trunk 4","Head")==Location::mammoth_trunk);
 assert(classifyNode(profile("BM_Animals.json:11"),"Mcrab_RClaw","ArmRight")==Location::claw_right);
 assert(classifyNode(profile("BM_Creatures_Dragonborn.json:4"),"NetchMidRightArm03","Torso")==Location::netch_tentacle_mid_right);
 assert(classifyNode(profile("BM_Creatures.json:14"),"NPC R Toe0 [LToe]","LegRight")==Location::toe_right);
 assert(classifyNode(profile("BM_NPCs.json:0"),"NPC Spine2 [Spn2]","Torso")==Location::torso_upper);
 assert(classifyNode(profile("Haze_HumanoidFallback.json:0"),"NPC COM [COM ]","Torso")==Location::torso_lower);
 // Steam centurion's head-mapped Spine2 is not a torso part.
 assert(classifyNode(profile("BM_Creatures.json:10"),"NPC Spine2 [Spn2]","Head")==Location::none);
 // User decision: Storm Atronach L Finger 1~3 (both arm groups) are not classified.
 for(const char* n:{"L Finger 1","L Finger 2","L Finger 3"})for(const char* limb:{"ArmLeft","ArmRight"})
  assert(classifyNode(profile("BM_Creatures.json:3"),n,limb)==Location::none);
 assert(classifyNode(profile("BM_Creatures.json:3"),"L Finger 4","ArmLeft")==Location::finger_left);
}
void dragonAliases(){
 // Exact path aliases share the original dragon profile and every existing
 // damage coefficient. No race-name inference or runtime skeleton scan.
 const auto dragon=profile("BM_Creatures.json:8");assert(dragon==33);
 struct Sample {std::string_view node,limb;Region region;Location extra;};
 const Sample samples[]{
  {"NPC Head","Head",Region::head,Location::none},
  {"NPC Jaw","Head",Region::head,Location::jaw},
  {"NPC Neck2","Head",Region::neck,Location::none},
  {"NPC Neck3","Head",Region::neck,Location::none},
  {"NPC Neck4","Head",Region::neck,Location::none},
  {"NPC Neck5","Head",Region::neck,Location::none},
  {"NPC Neck1","Torso",Region::torso,Location::none},
  {"NPC COM","Torso",Region::torso,Location::torso_lower},
  {"NPC Spine1","Torso",Region::torso,Location::torso_upper},
  {"NPC Spine2","Torso",Region::torso,Location::torso_upper},
  {"NPC Spine3","Torso",Region::torso,Location::torso_upper},
  {"NPC LUpArm1","ArmLeft",Region::arms,Location::wing_left},
  {"NPC LForearm1","ArmLeft",Region::arms,Location::wing_left},
  {"NPC LHand","ArmLeft",Region::arms,Location::wing_left},
  {"NPC RUpArm1","ArmRight",Region::arms,Location::wing_right},
  {"NPC RForearm1","ArmRight",Region::arms,Location::wing_right},
  {"NPC RHand","ArmRight",Region::arms,Location::wing_right},
  {"NPC LLegThigh","LegLeft",Region::legs,Location::none},
  {"NPC LLegCalf","LegLeft",Region::legs,Location::none},
  {"NPC LLegFoot","LegLeft",Region::legs,Location::none},
  {"NPC RLegThigh","LegRight",Region::legs,Location::none},
  {"NPC RLegCalf","LegRight",Region::legs,Location::none},
  {"NPC RLegFoot","LegRight",Region::legs,Location::none},
  {"NPC Tail1","Tail",Region::unknown,Location::tail},
  {"NPC Tail2","Tail",Region::unknown,Location::tail},
  {"NPC Tail3","Tail",Region::unknown,Location::tail},
  {"NPC Tail4","Tail",Region::unknown,Location::tail},
  {"NPC Tail5","Tail",Region::unknown,Location::tail},
  {"NPC Tail6","Tail",Region::unknown,Location::tail},
  {"NPC Tail7","Tail",Region::unknown,Location::tail},
  {"NPC Tail8","Tail",Region::unknown,Location::tail}};
 unsigned aliases=0;
 for(const auto& row:skeletons){
  if(!row.path.starts_with("actors\\dragon\\character assets\\tier "))continue;
  ++aliases;assert(profileForSkeleton(row.path)==dragon);
  for(const auto& sample:samples){
   const std::array keys{sample.limb};
   const auto resolved=resolve(sample.node,sample.limb,keys);
   const auto extra=classifyNode(row.profile,sample.node,sample.limb);
   assert(resolved.region==sample.region&&extra==sample.extra);
   assert(classifyNode(row.profile,sample.node,"WrongLimb")==Location::none);
   for(unsigned cls=0;cls<6;++cls)for(bool silver:{false,true})for(bool cqc:{false,true}){
    const auto result=multiplier(cls,silver,resolved,extra,Helmet::none,true,cqc);
    // No coefficient or dragon neck exception changes: fine parts inherit the
    // original coarse result. Tail remains its existing unknown inheritance.
    assert(near(result,resolvedMultiplier(cls,silver,resolved,Helmet::none,true,cqc)));
    if(sample.region==Region::neck)assert(near(result,rates[cls*2+silver].excludedNeck));
   }
  }
 }
 assert(aliases==13);
 assert(profileForSkeleton("actors\\dragon\\character assets\\tier 99\\skeleton.nif")==-1);
 assert(profileForSkeleton("actors\\dragon\\character assets\\tier 1\\other.nif")==-1);
}
void verifiedCreatureAliases(){
 // The alias and canonical skeleton files were byte-identical in the audited
 // final VFS. Dispatch every existing exact node row through the same profile.
 struct Alias{std::string_view path,canonical;};
 const Alias aliases[]{
  {"actors\\dlc01\\chaurusflyer\\character assets\\mnc_skeleton.nif","actors\\dlc01\\chaurusflyer\\character assets\\skeleton.nif"},
  {"actors\\dlc02\\scrib\\character assets\\mnc_skeleton.nif","actors\\dlc02\\scrib\\character assets\\skeleton.nif"},
  {"actors\\horker\\character assets\\mnc_skeleton.nif","actors\\horker\\character assets\\skeleton.nif"},
  {"mihail monsters and animals\\chicken\\chicks\\skeletonchick.nif","actors\\ambient\\chicken\\character assets\\skeleton.nif"}};
 for(const auto& alias:aliases){
  const auto p=profileForSkeleton(alias.path),canonical=profileForSkeleton(alias.canonical);
  assert(p>=0&&p==canonical);
  for(const auto& row:nodes){
   if(row.profile!=p)continue;
   const auto actual=classifyNode(p,row.node,row.limb);
   assert(actual==row.location);
   const std::array keys{row.limb};const auto current=resolve(row.node,row.limb,keys);
   for(unsigned cls=0;cls<6;++cls)for(bool silver:{false,true})for(bool cqc:{false,true})
    assert(near(multiplier(cls,silver,current,actual,Helmet::none,false,cqc),multiplier(cls,silver,current,classifyNode(canonical,row.node,row.limb),Helmet::none,false,cqc)));
  }
 }
 assert(profileForSkeleton("mihail monsters and animals\\other\\skeletonchick.nif")==-1);
}
void equipmentDecision(){
 assert(ancestorKind("SHIELD")==Ancestor::shield&&ancestorKind("ShieldBack")==Ancestor::shield);
 assert(ancestorKind("WEAPON")==Ancestor::weapon&&ancestorKind("WeaponBow")==Ancestor::weapon&&ancestorKind("weaponSword")==Ancestor::weapon);
 assert(ancestorKind("Object01")==Ancestor::object&&ancestorKind("NPC R Hand [RHnd]")==Ancestor::none&&ancestorKind("")==Ancestor::none);
 // set-based decision (tree scans are in equipment_scan.cpp).
 auto scan=[](bool complete,bool found,bool evidence,bool bare,std::uint8_t kinds){EquipmentScan s;s.complete=complete;s.found=found;s.evidence=evidence;s.bare=bare;s.kinds=kinds;return s;};
 assert(decideEquipment(scan(true,false,false,false,0),true,true)==Location::none);   // node not found
 assert(decideEquipment(scan(true,true,false,true,0),true,true)==Location::none);     // no equipment ancestry
 assert(decideEquipment(scan(false,true,true,false,1),true,true)==Location::none);    // incomplete scan
 assert(decideEquipment(scan(true,true,true,false,1),true,false)==Location::equipment_shield);
 assert(decideEquipment(scan(true,true,true,false,2),false,true)==Location::equipment_weapon);
 assert(decideEquipment(scan(true,true,true,false,1),false,true)==Location::equipment_other); // ancestry vs equipped disagree
 assert(decideEquipment(scan(true,true,true,false,2),true,false)==Location::equipment_other);
 assert(decideEquipment(scan(true,true,true,false,4),true,true)==Location::equipment_other);  // object
 assert(decideEquipment(scan(true,true,true,false,3),true,true)==Location::equipment_other);  // shield+weapon names
 assert(decideEquipment(scan(true,true,true,true,1),true,true)==Location::equipment_other);   // equipment + bare duplicate
 assert(extraOnly(std::string_view{},std::vector<std::string>{"Extra"}));
 assert(!extraOnly(std::string_view{},std::vector<std::string>{}));
 assert(!extraOnly(std::string_view{},std::vector<std::string>{"Extra","Head"}));
 assert(!extraOnly(std::string_view{"ArmLeft"},std::vector<std::string>{"Extra"}));
}
void coefficientsFromReview(){
 // User expansion review c8e1d7b9: shield/weapon per class; every other location null.
 const float shield[6]{.1f,.05f,.1f,.3f,.6f,.1f},weapon[6]{.1f,.05f,.1f,.3f,.3f,.5f};
 for(unsigned c=0;c<6;++c){
  assert(near(coefficient(c,Location::equipment_shield),shield[c])&&near(coefficient(c,Location::equipment_weapon),weapon[c]));
  for(std::size_t l=0;l<locationCount;++l){
   const auto loc=static_cast<Location>(l);
   if(loc!=Location::equipment_shield&&loc!=Location::equipment_weapon)assert(coefficient(c,loc)<0);
  }
  for(bool silver:{false,true}){
   // Equipment replaces the unclassified rate; standard and silver share it.
   assert(near(multiplier(c,silver,{},Location::equipment_shield,Helmet::none,false,true),shield[c]));
   assert(near(multiplier(c,silver,{},Location::equipment_weapon,Helmet::heavy,false,true),weapon[c]));
   assert(near(multiplier(c,silver,{},Location::equipment_other,Helmet::none,false,false),rates[c*2+silver].unknown));
  }
 }
 assert(coefficient(6,Location::equipment_shield)<0&&coefficient(0,static_cast<Location>(99))<0);
}
void inheritanceAndPrecedence(){
 const std::array<Region,6> regions{Region::unknown,Region::head,Region::neck,Region::arms,Region::legs,Region::torso};
 // Netch tentacles: arm-common rate of the class, no detail, from a torso node.
 for(auto t:{Location::netch_tentacle_front_left,Location::netch_tentacle_front_right,Location::netch_tentacle_mid_left,
             Location::netch_tentacle_mid_right,Location::netch_tentacle_back_left,Location::netch_tentacle_back_right}){
  assert(effectiveLocation({Region::torso,DetailRegion::none},t).region==Region::arms);
  for(unsigned c=0;c<6;++c)for(bool s:{false,true})
   assert(near(multiplier(c,s,{Region::torso,DetailRegion::none},t,Helmet::none,false,true),rates[c*2+s].arms));
 }
 // Every other null location keeps the exact current result for every input.
 for(std::size_t l=0;l<locationCount;++l){
  const auto loc=static_cast<Location>(l);
  if(equipment(loc)||inheritRegion[l]>=0)continue;
  for(unsigned c=0;c<7;++c)for(bool s:{false,true})for(auto r:regions)for(unsigned d=0;d<13;++d)
   for(auto h:{Helmet::none,Helmet::light,Helmet::heavy})for(bool n:{false,true})for(bool q:{false,true}){
    const ResolvedRegion at{r,static_cast<DetailRegion>(d)};
    assert(multiplier(c,s,at,loc,h,n,q)==resolvedMultiplier(c,s,at,h,n,q));
   }
 }
 // Explicit coefficient precedence (helmet and CQC stay).
 for(unsigned c=0;c<6;++c)for(bool s:{false,true}){
  const auto& r=rates[c*2+s];const float cqc=c==2?cqcBonus:0.f;const float k=.77f;
  assert(near(multiplierWith(k,c,s,{Region::head,DetailRegion::none},Helmet::none,false,false),k));
  assert(near(multiplierWith(k,c,s,{Region::head,DetailRegion::none},Helmet::heavy,false,false),r.heavy));
  assert(near(multiplierWith(k,c,s,{Region::head,DetailRegion::none},Helmet::light,false,true),r.light+cqc));
  assert(near(multiplierWith(k,c,s,{Region::head,DetailRegion::none},Helmet::none,false,true),k+cqc));
  assert(near(multiplierWith(k,c,s,{Region::neck,DetailRegion::none},Helmet::none,true,true),r.excludedNeck));
  assert(near(multiplierWith(k,c,s,{Region::neck,DetailRegion::none},Helmet::none,false,true),k+cqc));
  // Limb details (incl. explicit hand/foot values) are replaced, not multiplied.
  assert(near(multiplierWith(k,c,s,{Region::arms,DetailRegion::leftHand},Helmet::none,false,true),k));
  assert(near(multiplierWith(k,c,s,{Region::legs,DetailRegion::rightFoot},Helmet::none,false,true),k));
  assert(near(multiplierWith(0.f,c,s,{Region::torso,DetailRegion::none},Helmet::none,false,false),0.f)); // explicit zero
  assert(near(multiplierWith(-1.f,c,s,{Region::arms,DetailRegion::leftHand},Helmet::none,false,false),resolvedMultiplier(c,s,{Region::arms,DetailRegion::leftHand},Helmet::none,false,false)));
 }
}
int main(int argc,char** argv){
 const std::string_view mode=argc>1?argv[1]:"all";
 if(mode=="classify"||mode=="all"){classification();dragonAliases();verifiedCreatureAliases();}
 if(mode=="equipment"||mode=="all")equipmentDecision();
 if(mode=="coefficients"||mode=="all")coefficientsFromReview();
 if(mode=="precedence"||mode=="all")inheritanceAndPrecedence();
 std::cout<<"locational expansion "<<mode<<" passed\n";
}
