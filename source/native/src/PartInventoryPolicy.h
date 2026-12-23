#pragma once
#include "ModPolicy.h"
#include "PartItemPolicy.h"
#include "PartKitPolicy.h"

// A purchased item can pay for several class-specific effects. Saved loadouts
// still contain the original part ID; only the physical material is shared.
namespace hazePartInventory {
// P5a: a Haze part is paid with its slot's modification kit (one price per slot); a part of another
// plugin (test parts) keeps its own item. The old product of a part (canonical) stays its display identity.
inline unsigned physicalItemLocal(const hazeMods::Part& part){
 return part.itemPlugin.empty()?hazePartKits::forSlot(static_cast<unsigned>(part.slot)):part.item;
}
inline std::vector<unsigned> family(const hazeMods::Catalog& c,std::size_t index){
 std::vector<unsigned> out;
 if(index>=c.parts.size())return out;
 // P5a: the kit only (old part items are converted to kits, never spent as themselves).
 if(const auto local=physicalItemLocal(c.parts[index]))out.push_back(local);
 return out;
}

// Show one row per physical product. Prefer the effect for the selected gun,
// rather than showing six copies of a shared magazine or choosing the AR effect
// for an SMG. Incompatible products remain visible with the existing reason.
inline std::vector<std::size_t> displayParts(const hazeMods::Catalog& c,std::optional<std::size_t> row){
 std::vector<std::size_t> out;
 for(std::size_t i=0;i<c.parts.size();++i){
  const auto& p=c.parts[i];if(!p.usable||!p.item)continue;
  const auto product=hazePartItems::canonical(p.item);
  auto same=std::find_if(out.begin(),out.end(),[&](auto n){return hazePartItems::canonical(c.parts[n].item)==product;});
  if(same==out.end())out.push_back(i);
  else if(row&&*row<hazeRegistry::originals&&p.allowed[*row]&&!c.parts[*same].allowed[*row])*same=i;
 }
 return out;
}
}
