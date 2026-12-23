#pragma once
#include "LocationalPolicy.h"
#include <utility>

namespace hazeLocation {
// Internal damage detail only. Existing Region/HUD counters stay unchanged.
enum class DetailRegion:unsigned {
 leftUpperArm,leftForearm,leftHand,rightUpperArm,rightForearm,rightHand,
 leftThigh,leftCalf,leftFoot,rightThigh,rightCalf,rightFoot,none
};
struct ResolvedRegion {Region region=Region::unknown;DetailRegion detail=DetailRegion::none;};
constexpr Region parent(DetailRegion detail){
 const auto index=static_cast<unsigned>(detail);
 return index<6?Region::arms:index<12?Region::legs:Region::unknown;
}
constexpr DetailRegion nodeDetail(std::string_view node){
 constexpr std::array nodes{
  std::pair{"NPC L UpperArm",DetailRegion::leftUpperArm},std::pair{"[LUar]",DetailRegion::leftUpperArm},
  std::pair{"NPC L Forearm",DetailRegion::leftForearm},std::pair{"[LLar]",DetailRegion::leftForearm},
  std::pair{"NPC L Hand",DetailRegion::leftHand},std::pair{"[LHnd]",DetailRegion::leftHand},
  std::pair{"NPC R UpperArm",DetailRegion::rightUpperArm},std::pair{"[RUar]",DetailRegion::rightUpperArm},
  std::pair{"NPC R Forearm",DetailRegion::rightForearm},std::pair{"[RLar]",DetailRegion::rightForearm},
  std::pair{"NPC R Hand",DetailRegion::rightHand},std::pair{"[RHnd]",DetailRegion::rightHand},
  std::pair{"NPC L Thigh",DetailRegion::leftThigh},std::pair{"[LThg]",DetailRegion::leftThigh},
  std::pair{"NPC L Calf",DetailRegion::leftCalf},std::pair{"[LClf]",DetailRegion::leftCalf},
  std::pair{"NPC L Foot",DetailRegion::leftFoot},std::pair{"[Lft ]",DetailRegion::leftFoot},
  std::pair{"NPC R Thigh",DetailRegion::rightThigh},std::pair{"[RThg]",DetailRegion::rightThigh},
  std::pair{"NPC R Calf",DetailRegion::rightCalf},std::pair{"[RClf]",DetailRegion::rightCalf},
  std::pair{"NPC R Foot",DetailRegion::rightFoot},std::pair{"[Rft ]",DetailRegion::rightFoot}};
 // Some shipped creature bones have a right-side name but a left-side tag.
 // The complete node name wins; short bracket tags are fallback only.
 for(const auto& [token,detail]:nodes)if(std::string_view(token).starts_with("NPC ")&&node.find(token)!=node.npos)return detail;
 for(const auto& [token,detail]:nodes)if(!std::string_view(token).starts_with("NPC ")&&node.find(token)!=node.npos)return detail;
 return DetailRegion::none;
}
constexpr DetailRegion groupDetail(std::string_view key){
 constexpr std::array groups{
  std::pair{"ArmLeftUpper",DetailRegion::leftUpperArm},std::pair{"ArmLeftLower",DetailRegion::leftForearm},
  std::pair{"ArmRightUpper",DetailRegion::rightUpperArm},std::pair{"ArmRightLower",DetailRegion::rightForearm},
  std::pair{"LegLeftUpper",DetailRegion::leftThigh},std::pair{"LegLeftLower",DetailRegion::leftCalf},
  std::pair{"LegRightUpper",DetailRegion::rightThigh},std::pair{"LegRightLower",DetailRegion::rightCalf}};
 for(const auto& [name,detail]:groups)if(key==name)return detail;
 return DetailRegion::none;
}
constexpr Region groupRegion(std::string_view key){
 if(key=="Head")return Region::head;
 if(key=="Neck")return Region::neck;
 if(key=="Torso"||key=="Body")return Region::torso;
 const auto detailParent=parent(groupDetail(key));
 if(key=="ArmLeft"||key=="ArmRight"||detailParent==Region::arms)return Region::arms;
 if(key=="LegLeft"||key=="LegRight"||detailParent==Region::legs)return Region::legs;
 return Region::unknown;
}
template<class Keys>ResolvedRegion resolve(std::string_view node,std::string_view limb,const Keys& keys){
 if(node.empty())return {}; // No physical node: never guess from a label alone.
 // CIF "Extra" is an equipped weapon/shield/object collision node, not anatomy.
 // With no body group, its mesh name (e.g. an axe "Head") must not pick a region.
 if(limb.empty()&&std::begin(keys)!=std::end(keys)){
  bool anatomy=false;for(const auto& key:keys)if(std::string_view(key)!="Extra"){anatomy=true;break;}
  if(!anatomy)return {};
 }
 ResolvedRegion out{classify(node),DetailRegion::none};
 auto mapped=groupRegion(limb);
 if(mapped==Region::unknown)for(const auto& key:keys){
  const auto candidate=groupRegion(key);if(candidate!=Region::unknown){mapped=candidate;break;}
 }
 // CIF selects anatomy for this race/skeleton. A centurion's Head can be named
 // "NPC Spine2", and quadruped forelimbs can contain "Leg". Names alone cannot
 // override those mappings. Neck remains a supported subregion of Head.
 if(mapped!=Region::unknown)out.region=mapped==Region::head&&out.region==Region::neck?Region::neck:mapped;
 if(out.region==Region::arms||out.region==Region::legs){
  const auto exact=nodeDetail(node);
  if(parent(exact)==out.region)out.detail=exact;
  else for(const auto& key:keys){
   const auto detail=groupDetail(key);if(parent(detail)==out.region){out.detail=detail;break;}
  }
 }
 return out;
}
constexpr float detailMultiplier(float broad,float overrideValue){return overrideValue<0?broad:overrideValue;}
constexpr float resolvedMultiplier(unsigned cls,bool silver,ResolvedRegion location,Helmet helmet,bool neckExcluded,bool cqc){
 const float broad=multiplier(cls,silver,location.region,helmet,neckExcluded,cqc);
 const auto index=static_cast<unsigned>(location.detail);
 if(cls>=6||index>=12||parent(location.detail)!=location.region)return broad;
 return detailMultiplier(broad,detailRates[cls*2+(silver?1:0)][index]);
}
}
