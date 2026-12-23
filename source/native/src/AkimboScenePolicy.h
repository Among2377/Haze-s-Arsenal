#pragma once
#include <chrono>
#include <optional>
#include <string_view>

// Shared by the scene updater and muzzle lookup. No actor ownership, weapon
// state, firing transaction, or saved state is introduced here.
namespace hazeAkimboScene {
enum class Hand {right,left};
inline constexpr std::string_view visualPrefix="HazeVisual|";
inline constexpr std::string_view rightAttachPrefix="HazeAttach|",leftAttachPrefix="HazeAttachL|";
inline constexpr std::string_view leftMagicName="NPC L MagicNode [LMag]";
inline constexpr std::string_view leftRootName="HazeAkimboLeftRoot";
inline constexpr std::string_view leftMarkerName="HazeAkimboLeftMuzzle",rightMarkerName="HazeAkimboRightMuzzle";
inline constexpr std::optional<Hand> hand(std::string_view tag){
 if(tag=="ADD")return Hand::right;
 if(tag=="ADDL")return Hand::left;
 return {};
}
inline constexpr std::string_view attachPrefix(Hand side){return side==Hand::left?leftAttachPrefix:rightAttachPrefix;}
template<class Node,class Parent>
bool beneath(Node* object,Node* ancestor,Parent parent){
 if(!ancestor)return false;
 for(unsigned depth=0;object&&depth<128;++depth,object=parent(object))if(object==ancestor)return true;
 return false;
}
template<class Node,class Parent,class Name>
bool underLeftMagic(Node* object,Node* scene,Parent parent,Name name){
 if(!object||!scene||object==scene)return false;
 bool magic=false;
 for(unsigned depth=0;object&&depth<128;++depth,object=parent(object)){
  if(object==scene)return magic;
  if(name(object)==leftMagicName)magic=true;
 }
 return false;
}
// Prefer the active Haze replacement over culled original geometry carrying an
// identically named marker. IED models never enter this biped-owned subtree.
template<class Node,class Children,class Name>
Node* activeRightModel(Node* root,Children children,Name name){
 Node* found=nullptr;
 if(root)children(root,[&](Node* child){if(!found&&child&&name(child).starts_with(visualPrefix))found=child;});
 return found?found:root;
}
template<class Node,class Find,class Parent>
Node* heldMarker(Node* scene,Node* rightModel,Node* leftMagic,bool left,Find find,Parent parent){
 auto holder=left?leftMagic:rightModel;
 if(!scene||!holder||holder==scene||!beneath(holder,scene,parent))return nullptr;
 auto result=find(holder,left?leftMarkerName:rightMarkerName);
 return result&&result!=holder&&beneath(result,holder,parent)?result:nullptr;
}
// A missing late-created engine art node is retried at most four times per
// second. A new equip/3D/session resets the small budget immediately.
struct ProbeBudget {
 using Clock=std::chrono::steady_clock;
 Clock::time_point next{};
 void reset(){next={};}
 bool acquire(Clock::time_point now){
  if(now<next)return false;
  next=now+std::chrono::milliseconds(250);return true;
 }
};
}
