#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "CarryPolicy.h"
#include "WeaponRegistry.h"
namespace hazeCarry {
inline RE::TESGlobal* primary=nullptr;
inline RE::TESGlobal* backLeft=nullptr,*backRight=nullptr;   // what the back items draw
inline RE::TESGlobal* rightHip=nullptr;   // what the right hip item draws (the pistol rule = chooseSlot)
inline std::size_t hipSlot=noneSlot;
inline std::array<RE::TESObjectWEAP*,variants.size()> forms{};
inline std::unordered_set<RE::TESBoundObject*> tracked;
inline std::unordered_set<RE::FormID> trackedIDs;
inline std::atomic_bool dirty=true;
inline RE::TESForm* lastEquipped=nullptr;
inline unsigned last=none;
inline std::size_t lastSlot=noneSlot;   // the slot rule (core rows, then registered / pack guns)
inline void init(){
 auto d=RE::TESDataHandler::GetSingleton();primary=d->LookupForm<RE::TESGlobal>(0x800,"Haze_Arsenal_IED.esp");
 backLeft=d->LookupForm<RE::TESGlobal>(0x802,"Haze_Arsenal_IED.esp");backRight=d->LookupForm<RE::TESGlobal>(0x803,"Haze_Arsenal_IED.esp");   // (absent in older IED ESPs); with 0x804 the pistols are tracked too
 rightHip=d->LookupForm<RE::TESGlobal>(0x804,"Haze_Arsenal_IED.esp");
 if(!primary)return;
 for(unsigned i=0;i<variants.size();++i)forms[i]=d->LookupForm<RE::TESObjectWEAP>(variants[i].id,"Haze_Arsenal.esp");
 tracked.clear();trackedIDs.clear();for(unsigned i=0;i<forms.size();++i)if(forms[i]&&(longGun(i)||rightHip)){tracked.insert(forms[i]);trackedIDs.insert(forms[i]->GetFormID());}
 // Registered extras display as their profile (same model);
 // pack guns (hazePacks) are not their base gun's model - the IED keyword rules show them instead.
 // ("헤이즈 장총과 같은 규칙"): pack long guns join (long = the pack perkClass is not pistol).
 for(std::size_t k=0;k<hazeRegistry::extraCount;++k)if(auto f=hazeRegistry::extraForms[k];f&&(rightHip||(hazePacks::isPack(hazeRegistry::originals+k)?
    hazePacks::classOf(hazeRegistry::originals+k,variants[hazeRegistry::extraProfiles[k]].cal)!=2:longGun(hazeRegistry::extraProfiles[k])))){tracked.insert(f);trackedIDs.insert(f->GetFormID());}
 SKSE::log::info("Optional IED inventory selection enabled");
}
inline void reset(){dirty=true;last=none;lastSlot=noneSlot;hipSlot=noneSlot;lastEquipped=nullptr;}
inline void inventoryChanged(RE::FormID item){
 if(!primary)return;
 // Ammunition consumption cannot change which long guns are favorited.
 if(trackedIDs.contains(item))dirty=true;
}
inline void update(RE::PlayerCharacter* p){
 if(!primary||!p)return;
 auto eq=p->GetEquippedObject(false);if(eq!=lastEquipped){lastEquipped=eq;dirty=true;}
 if(!dirty.exchange(false))return;
 ++hazePerf::iedScans;
 // ("헤이즈 장총과 같은 규칙"): one slot list - core rows (REPLACE rows keep their form and id), then every
 // registered / pack gun - and the same rule (hazeCarry::chooseSlot). A new pack form's value is 0x100000 + its local id.
 const std::size_t n=forms.size()+hazeRegistry::extraCount;
 std::vector<bool> isLong(n,false),isPistol(n,false),favourite(n,false);std::vector<float> values(n,0.f);std::size_t equipped=noneSlot,equippedPistol=noneSlot;
 auto inv=p->GetInventory([](RE::TESBoundObject& item){return tracked.contains(&item);});
 auto fav=[&](RE::TESObjectWEAP* f){auto it=inv.find(f);return it!=inv.end()&&it->second.first>0&&it->second.second&&it->second.second->IsFavorited();};
 for(unsigned i=0;i<forms.size();++i){
  if(!forms[i])continue;
  if(!longGun(i)){isPistol[i]=true;values[i]=static_cast<float>(variants[i].id);favourite[i]=fav(forms[i]);if(forms[i]==eq)equippedPistol=i;continue;}
  isLong[i]=true;values[i]=static_cast<float>(variants[i].id);favourite[i]=fav(forms[i]);if(forms[i]==eq)equipped=i;
 }
 for(std::size_t k=0;k<hazeRegistry::extraCount;++k){
  auto f=hazeRegistry::extraForms[k];if(!f)continue;const auto slot=hazeRegistry::originals+k;const unsigned profile=hazeRegistry::extraProfiles[k];
  const bool pack=hazePacks::isPack(slot);
  const std::size_t s=forms.size()+k;
  if(pack?hazePacks::classOf(slot,variants[profile].cal)==2:!longGun(profile)){   // a pistol
   isPistol[s]=true;values[s]=pack?packPrimaryValue(f->GetLocalFormID()):static_cast<float>(variants[profile].id);favourite[s]=fav(f);if(f==eq)equippedPistol=s;continue;}
  isLong[s]=true;values[s]=pack?packPrimaryValue(f->GetLocalFormID()):static_cast<float>(variants[profile].id);
  favourite[s]=fav(f);if(f==eq)equipped=s;
 }
 lastSlot=chooseSlot(equipped,lastSlot,isLong,favourite);
 const float value=lastSlot==noneSlot?0.f:values[lastSlot];
 {const auto b=chooseBack(equipped,lastSlot,isLong,favourite);   // the back items draw by place
  const float lv=b.left==noneSlot?0.f:values[b.left],rv=b.right==noneSlot?0.f:values[b.right];
  if(backLeft&&backRight&&(backLeft->value!=lv||backRight->value!=rv)){backLeft->value=lv;backRight->value=rv;HAZE_DIAG_INFO("IED back left={} right={}",lv,rv);}}
 if(rightHip){hipSlot=chooseSlot(equippedPistol,hipSlot,isPistol,favourite);   // the pistol in the hand, else previous / first favourite
  const float hv=hipSlot==noneSlot?0.f:values[hipSlot];if(rightHip->value!=hv){rightHip->value=hv;HAZE_DIAG_INFO("IED right hip={}",hv);}}
 if(primary->value!=value){primary->value=value;HAZE_DIAG_INFO("IED primary={} equippedSlot={} favourites={}",value,
  equipped==noneSlot?-1:static_cast<long long>(equipped),static_cast<long long>(std::count(favourite.begin(),favourite.end(),true)));}
}
}
