// Candidate copy of work/cif_damage_editor_0995_1014/region_resolution.cpp, updated for data.
#include "../src/LocationalResolution.h"
#include "../src/AmmoRacePolicy.h"
#include "../src/BallisticPolicy.h"
#include <cassert>
#include <vector>
#include <iostream>
using namespace hazeLocation;
void near(float a,float b){assert(std::abs(a-b)<.00001f);}
int main(){
 const std::vector<std::string> lower{"ArmLeftLower","ArmLeft"},head{"Head"},none;
 auto neck=resolve("NPC Neck [Neck]","Head",head);assert(neck.region==Region::neck&&neck.detail==DetailRegion::none);
 auto hand=resolve("NPC L Hand [LHnd]","ArmLeft",lower);assert(hand.region==Region::arms&&hand.detail==DetailRegion::leftHand);
 auto forearm=resolve("NPC L Forearm [LLar]","ArmLeft",lower);assert(forearm.detail==DetailRegion::leftForearm);
 const std::array nodes{"NPC L UpperArm [LUar]","NPC L Forearm [LLar]","NPC L Hand [LHnd]","NPC R UpperArm [RUar]","NPC R Forearm [RLar]","NPC R Hand [RHnd]","NPC L Thigh [LThg]","NPC L Calf [LClf]","NPC L Foot [Lft ]","NPC R Thigh [RThg]","NPC R Calf [RClf]","NPC R Foot [Rft ]"};
 for(unsigned i=0;i<nodes.size();++i){
  auto result=resolve(nodes[i],"",none);assert(static_cast<unsigned>(result.detail)==i);assert(result.region==(i<6?Region::arms:Region::legs));
  // user review b6b07b66 sets explicit hand/foot details; others still inherit.
  for(unsigned c=0;c<6;++c)for(bool silver:{false,true}){const float o=detailRates[c*2+(silver?1:0)][i];near(resolvedMultiplier(c,silver,result,Helmet::none,false,false),o<0?multiplier(c,silver,result.region,Helmet::none,false,false):o);}
 }
 auto horse=resolve("HorseScull","Head",head);assert(horse.region==Region::head);
 assert(resolve("[body]","Torso",std::vector<std::string>{"Torso"}).region==Region::torso);
 assert(resolve("SPINE1","Torso",std::vector<std::string>{"Torso"}).region==Region::torso);
 assert(resolve("UnknownCustom","",none).region==Region::unknown);
 assert(resolve("","Head",head).region==Region::unknown);
 assert(resolve("Wing02","Wing",std::vector<std::string>{"Wing"}).region==Region::unknown);
 assert(resolve("Tail02","Tail",std::vector<std::string>{"Tail"}).region==Region::unknown);
 // Mapping anatomy outranks generic node tokens; no duplicate hit or query.
 assert(resolve("NPC Spine2 [Spn2]","Head",head).region==Region::head);
 assert(resolve("NPC Neck [Neck]","Torso",std::vector<std::string>{"Torso"}).region==Region::torso);
 assert(resolve("NPC R Thigh [LThg]","LegRight",std::vector<std::string>{"LegRightUpper","LegRight"}).detail==DetailRegion::rightThigh);
 assert(resolve("NPC R Calf [LClf]","LegRight",std::vector<std::string>{"LegRightLower","LegRight"}).detail==DetailRegion::rightCalf);
 assert(resolve("NPC R Foot [Lft ]","LegRight",std::vector<std::string>{"LegRightLower","LegRight"}).detail==DetailRegion::rightFoot);
 auto mapped=resolve("custom_upper_arm","ArmLeft",std::vector<std::string>{"ArmLeftUpper","ArmLeft"});assert(mapped.detail==DetailRegion::leftUpperArm);
 auto frontLeg=resolve("Canine_LFrontLeg1","ArmLeft",std::vector<std::string>{"ArmLeftUpper","ArmLeft"});assert(frontLeg.region==Region::arms&&frontLeg.detail==DetailRegion::leftUpperArm);
 auto frontBroad=resolve("Canine_LFrontLeg","ArmLeft",std::vector<std::string>{"ArmLeft"});assert(frontBroad.region==Region::arms&&frontBroad.detail==DetailRegion::none);
 for(unsigned c=0;c<6;++c)for(bool silver:{false,true}){
  near(resolvedMultiplier(c,silver,neck,Helmet::heavy,true,true),multiplier(c,silver,Region::neck,Helmet::heavy,true,true));
  near(resolvedMultiplier(c,silver,{Region::head,DetailRegion::leftHand},Helmet::light,false,true),multiplier(c,silver,Region::head,Helmet::light,false,true));
 }
 near(detailMultiplier(.6f,-1),.6f);near(detailMultiplier(.6f,0),0);near(detailMultiplier(.6f,1.2f),1.2f);
 ufg::AmmoRaceRates row;row.cells[0]=.45f;row.cells[1]=0.f;
 unsigned invoked=0;auto fallback=[&]{++invoked;return .9f;};
 near(ufg::ammoRaceRateLazy(&row,0,false,fallback),.45f);near(ufg::ammoRaceRateLazy(&row,0,true,fallback),0.f);assert(invoked==0);
 near(ufg::ammoRaceRateLazy(&row,1,false,fallback),.9f);assert(invoked==1);
 for(unsigned c=0;c<7;++c)for(bool silver:{false,true})for(bool vampire:{false,true})for(bool undead:{false,true}){
  auto old=ufg::damageRate({.75f,1.25f},silver,vampire,undead);
  near(ufg::ammoRaceRateLazy(&row,c,silver,[&]{return old;}),ufg::ammoRaceRate(&row,c,silver,old));
 }
 std::cout<<"CIF detail inheritance, node/group precedence, missing nodes and lazy race fallback passed\n";
}
