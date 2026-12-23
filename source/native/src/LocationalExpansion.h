#pragma once
#include "LocationalResolution.h"
#include "LocationalExpansionData.h"
#include <cstdint>
#include <iterator>
#include <string_view>

// Additional hit locations. Pure: no game types, unit-tested.
// CIF still selects the node; Haze only labels an exact registered node of the
// actor's CIF profile, or an equipment node CIF reported as "Extra".
namespace hazeLocation::expansion {
constexpr int profileForSkeleton(std::string_view lowerPath){
 for(const auto& row:skeletons)if(row.path==lowerPath)return row.profile;
 return -1;
}
// Rows are generated sorted by profile: binary search the profile range, then
// compare node + CIF limb exactly. A different installed CIF mapping that
// returns another limb for the same name is left unclassified.
constexpr Location classifyNode(int profile,std::string_view node,std::string_view limb){
 if(profile<0||node.empty())return Location::none;
 std::size_t lo=0,hi=nodes.size();
 while(lo<hi){const auto mid=(lo+hi)/2;if(nodes[mid].profile<profile)lo=mid+1;else hi=mid;}
 for(auto i=lo;i<nodes.size()&&nodes[i].profile==profile;++i)
  if(nodes[i].node==node&&nodes[i].limb==limb)return nodes[i].location;
 return Location::none;
}
constexpr bool equipment(Location l){return l==Location::equipment_shield||l==Location::equipment_weapon||l==Location::equipment_other;}

// CIF "Extra" nodes: CIF itself accepts a node whose own or ancestor name starts
// with weapon/shield/object (case-insensitive). Haze re-reads that ancestry on
// the selected node only; the merged Extra slot list is never used for this.
enum class Ancestor:std::uint8_t{none,shield,weapon,object};
constexpr bool startsWithNoCase(std::string_view text,std::string_view prefix){
 if(text.size()<prefix.size())return false;
 for(std::size_t i=0;i<prefix.size();++i){char c=text[i];if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');if(c!=prefix[i])return false;}
 return true;
}
constexpr Ancestor ancestorKind(std::string_view name){
 if(startsWithNoCase(name,"shield"))return Ancestor::shield;
 if(startsWithNoCase(name,"weapon"))return Ancestor::weapon;
 if(startsWithNoCase(name,"object"))return Ancestor::object;
 return Ancestor::none;
}
// ---- equipment scan (G-11 F1/F2) ------------------------------
// Every live node carrying the selected name is inspected; the result is a set,
// so child order never changes the decision. A bounded scan that had to drop a
// child (stack full) or stop early (visit cap) is incomplete: equipment-specific
// coefficients are then never applied and the hit stays unclassified.
struct EquipmentScan{
 bool complete=true,found=false;
 bool evidence=false; // at least one match under a weapon/shield/object ancestor
 bool bare=false;     // at least one match with no equipment ancestor
 std::uint8_t kinds=0; // 1 shield, 2 weapon, 4 object
};
constexpr std::uint8_t kindBit(Ancestor a){return a==Ancestor::shield?1:a==Ancestor::weapon?2:a==Ancestor::object?4:0;}
constexpr bool equalsNoCase(std::string_view a,std::string_view b){
 if(a.size()!=b.size())return false;
 for(std::size_t i=0;i<a.size();++i){char x=a[i],y=b[i];if(x>='A'&&x<='Z')x=static_cast<char>(x-'A'+'a');if(y>='A'&&y<='Z')y=static_cast<char>(y-'A'+'a');if(x!=y)return false;}
 return true;
}
inline constexpr std::size_t equipmentStack=256;
inline constexpr unsigned equipmentVisits=8192;
// name(n)->string_view, parent(n)->Node*, children(n,push) calls push(child) per child.
template<class Node,class Name,class Parent,class Children,std::size_t StackCap=equipmentStack,unsigned VisitCap=equipmentVisits>
constexpr EquipmentScan scanEquipment(Node* root,std::string_view node,Name name,Parent parent,Children children){
 EquipmentScan s;
 if(!root||node.empty())return s; // found=false
 std::array<Node*,StackCap> stack{};std::size_t top=0;unsigned visited=0;stack[top++]=root;
 while(top){
  if(visited==VisitCap){s.complete=false;break;} // nodes remain unvisited
  Node* object=stack[--top];++visited;if(!object)continue;
  if(equalsNoCase(name(object),node)){
   s.found=true;auto nearest=Ancestor::none;
   for(Node* a=object;a;a=parent(a)){const auto k=ancestorKind(name(a));if(k!=Ancestor::none){nearest=k;break;}if(a==root)break;}
   if(nearest==Ancestor::none)s.bare=true;else{s.evidence=true;s.kinds|=kindBit(nearest);}
  }
  children(object,[&](Node* child){if(!child)return;if(top<StackCap)stack[top++]=child;else s.complete=false;});
 }
 return s;
}
// Incomplete scan, nothing found, or no equipment ancestry -> unclassified (none).
// Equipment evidence plus any same-name conflict (other kind, or a non-equipment
// node) -> other. One kind that matches what is actually equipped -> shield/weapon.
constexpr Location decideEquipment(const EquipmentScan& s,bool shieldEquipped,bool weaponEquipped){
 if(!s.complete||!s.found||!s.evidence)return Location::none;
 if(s.bare)return Location::equipment_other;
 if(s.kinds==kindBit(Ancestor::shield)&&shieldEquipped)return Location::equipment_shield;
 if(s.kinds==kindBit(Ancestor::weapon)&&weaponEquipped)return Location::equipment_weapon;
 return Location::equipment_other;
}
constexpr bool extraOnly(std::string_view limb,auto const& keys){
 if(!limb.empty()||std::begin(keys)==std::end(keys))return false;
 for(const auto& key:keys)if(std::string_view(key)!="Extra")return false;
 return true;
}

// A location may inherit another coarse region (Netch tentacles take
// arm damage). Otherwise the current region/detail stays the base.
constexpr ResolvedRegion effectiveLocation(ResolvedRegion current,Location location){
 const auto i=static_cast<std::size_t>(location);
 if(i>=locationCount||inheritRegion[i]<0)return current;
 return {static_cast<Region>(inheritRegion[i]),DetailRegion::none};
}
constexpr float coefficient(unsigned cls,Location location){
 const auto i=static_cast<std::size_t>(location);
 return cls<6&&i<locationCount?coefficients[i][cls]:-1.f;
}
// User decision: an explicit coefficient replaces the
// bare value of the location's region (and any hand/foot or limb detail). A worn
// helmet still selects the existing helmet rate, an excluded neck still uses the
// excluded-neck rate, and pistol CQC is still added exactly as before.
// null (-1) keeps the current final multiplier. Never multiplied twice.
constexpr float multiplierWith(float c,unsigned cls,bool silver,ResolvedRegion base,Helmet helmet,bool neckExcluded,bool cqc){
 if(c<0||cls>=6)return resolvedMultiplier(cls,silver,base,helmet,neckExcluded,cqc);
 const auto& r=rates[cls*2+(silver?1:0)];
 float value=c;
 if(base.region==Region::head)value=helmet==Helmet::heavy?r.heavy:helmet==Helmet::light?r.light:c;
 else if(base.region==Region::neck&&neckExcluded)value=r.excludedNeck;
 if(cls==2&&cqc&&(base.region==Region::head||(base.region==Region::neck&&!neckExcluded)))value+=cqcBonus;
 return value;
}
constexpr float multiplier(unsigned cls,bool silver,ResolvedRegion location,Location extra,Helmet helmet,bool neckExcluded,bool cqc){
 return multiplierWith(coefficient(cls,extra),cls,silver,effectiveLocation(location,extra),helmet,neckExcluded,cqc);
}
}
