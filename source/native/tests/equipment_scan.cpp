// (G-11 F1/F2): the real scanEquipment/decideEquipment on mock trees.
// Includes the G-11 reproductions (257 pending children, >8192 visits, duplicate
// names in both child orders) plus exact-limit complete scans.
#include "../src/LocationalExpansion.h"
#include <cassert>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
using namespace hazeLocation::expansion;
struct N{std::string name;N* parent=nullptr;std::vector<N*> children;};
struct Tree{
 std::vector<std::unique_ptr<N>> owned;
 N* add(std::string name,N* parent=nullptr){owned.push_back(std::make_unique<N>());auto p=owned.back().get();p->name=std::move(name);p->parent=parent;if(parent)parent->children.push_back(p);return p;}
};
template<std::size_t S=equipmentStack,unsigned V=equipmentVisits>
EquipmentScan scan(N* root,std::string_view node){
 return scanEquipment<N,decltype([](N* n){return std::string_view{n->name};}),decltype([](N* n){return n->parent;}),
  decltype([](N* n,auto&& push){for(auto c:n->children)push(c);}),S,V>(root,node,{},{},{});
}
Location decide(N* root,std::string_view node,bool shield=true,bool weapon=true){return decideEquipment(scan(root,node),shield,weapon);}
int main(){
 // Single, unambiguous.
 {Tree t;auto r=t.add("Root");auto s=t.add("SHIELD",r);t.add("CollisionShape",s);assert(decide(r,"collisionshape")==Location::equipment_shield);}
 {Tree t;auto r=t.add("Root");auto w=t.add("WeaponSword",r);auto m=t.add("Mesh",w);t.add("Blade",m);assert(decide(r,"Blade")==Location::equipment_weapon);}
 {Tree t;auto r=t.add("Root");auto o=t.add("Object01",r);t.add("Torch",o);assert(decide(r,"Torch")==Location::equipment_other);}
 // Equipped form disagrees with ancestry -> other.
 {Tree t;auto r=t.add("Root");auto s=t.add("ShieldBack",r);t.add("C",s);assert(decide(r,"C",false,true)==Location::equipment_other);}
 // F2: equipment + non-equipment duplicates, both child orders -> other.
 for(bool reverse:{false,true}){
  Tree t;auto r=t.add("Root");
  auto shield=[&]{auto s=t.add("ShieldRoot",r);t.add("CollisionShape",s);};auto bare=[&]{t.add("CollisionShape",r);};
  if(reverse){shield();bare();}else{bare();shield();}
  assert(decide(r,"CollisionShape")==Location::equipment_other);
 }
 // Several same-name nodes, none under equipment -> unclassified, both orders.
 for(bool reverse:{false,true}){
  Tree t;auto r=t.add("Root");auto a=t.add("NPC Spine",r);
  if(reverse){t.add("X",a);t.add("X",r);}else{t.add("X",r);t.add("X",a);}
  assert(decide(r,"X")==Location::none);
 }
 // Shield and weapon both carry the name -> other, both orders.
 for(bool reverse:{false,true}){
  Tree t;auto r=t.add("Root");
  auto s=[&]{t.add("C",t.add("SHIELD",r));};auto w=[&]{t.add("C",t.add("WEAPON",r));};
  if(reverse){w();s();}else{s();w();}
  assert(decide(r,"C")==Location::equipment_other);
 }
 // Empty name / no 3D / name absent.
 {Tree t;auto r=t.add("Root");assert(decide(r,"")==Location::none&&decide(nullptr,"C")==Location::none&&decide(r,"Missing")==Location::none);}
 // F1 reproduction: child 257 cannot be pushed -> incomplete -> unclassified (C02: shield).
 {Tree t;auto r=t.add("Root");auto s=t.add("ShieldRoot",r);t.add("CollisionShape",s);
  for(int i=0;i<255;++i)t.add("filler",r);
  t.add("CollisionShape",t.add("WeaponRoot",r));
  const auto res=scan(r,"CollisionShape");assert(!res.complete);assert(decideEquipment(res,true,true)==Location::none);}
 // F1 reproduction: more than 8192 nodes -> incomplete -> unclassified (C02: shield).
 {Tree t;auto r=t.add("Root");t.add("CollisionShape",t.add("WeaponRoot",r));
  auto b=t.add("chain",r);for(int i=0;i<8300;++i)b=t.add("chain",b);
  t.add("CollisionShape",t.add("ShieldRoot",r));
  const auto res=scan(r,"CollisionShape");assert(!res.complete);assert(decideEquipment(res,true,true)==Location::none);}
 // Exactly 256 stack entries (root's 255 children + 1 already-popped root slot) is complete.
 {Tree t;auto r=t.add("Root");for(int i=0;i<255;++i)t.add("filler",r);t.add("C",t.add("SHIELD",r));
  // root popped (top 0) then 256 children pushed -> exactly the capacity, nothing dropped
  const auto res=scan(r,"C");assert(res.complete&&decideEquipment(res,true,false)==Location::equipment_shield);}
 // Exactly 8192 visits with nothing left is complete.
 {Tree t;auto r=t.add("Root");auto s=t.add("SHIELD",r);t.add("C",s);auto b=r;for(int i=0;i<8189;++i)b=t.add("chain",b);
  assert(t.owned.size()==8192);const auto res=scan(r,"C");assert(res.complete&&decideEquipment(res,true,false)==Location::equipment_shield);}
 // 8193 nodes: one node beyond the cap -> incomplete even though the match was seen.
 {Tree t;auto r=t.add("Root");auto b=r;for(int i=0;i<8190;++i)b=t.add("chain",b);t.add("C",t.add("SHIELD",r));
  assert(t.owned.size()==8193);const auto res=scan(r,"C");assert(!res.complete&&decideEquipment(res,true,false)==Location::none);}
 // Small caps prove the same boundary logic independently of the defaults.
 {Tree t;auto r=t.add("Root");t.add("a",r);t.add("C",t.add("SHIELD",r));
  assert((scan<3,4>(r,"C").complete));assert(!(scan<3,3>(r,"C").complete));assert((scan<2,8>(r,"C").complete));assert(!(scan<1,8>(r,"C").complete));}
 std::cout<<"equipment scan passed\n";
}
