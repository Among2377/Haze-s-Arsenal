#pragma once
#include "PriceCatalog.h"
#include "PricePolicy.h"
#include "PartItemPolicy.h"
#include "PartKitPolicy.h"
#include "UpgradeKitPolicy.h"
#include <array>
#include <unordered_map>
#include <utility>
namespace hazePrices {
inline float gunScale=1.f,ammoScale=1.f,partScale=1.f;
// P2: prices the registered SHOP pack guns with the gun multiplier, returns how many (null: none).
inline unsigned(*extraGuns)(float)=nullptr;
// pack kits (other plugins) - set by the plugin after hazeModRuntime::init.
inline std::vector<RE::TESObjectMISC*>(*extraKits)()=nullptr;
inline std::unordered_map<const void*,std::int32_t> packKitBases;   // first-seen plugin value per form (forms live for the process; noncompounding)
// Process lifetime only. Capture each real MISC form before its first price write,
// so regenerated ESP prices work with the same DLL. Never clear on load/session
// or reapply: the live form may already contain our multiplied value then.
inline std::unordered_map<unsigned,std::int32_t> partBases;
// Guns/ammo keep their existing table bases. Parts/kits use the one-time ESP
// snapshot below, not the compiled PartItemPolicy/UpgradeKitPolicy price fields.
inline void apply(float guns,float ammo,float parts=1.f) {
 gunScale=multiplier(guns);ammoScale=multiplier(ammo);partScale=multiplier(parts);
 auto data=RE::TESDataHandler::GetSingleton();if(!data)return;
 unsigned count=0;
 for(const auto& entry:catalog){
  RE::TESValueForm* value=nullptr;
  if(entry.ammo)value=data->LookupForm<RE::TESAmmo>(entry.local,"Haze_Arsenal.esp");
  else value=data->LookupForm<RE::TESObjectWEAP>(entry.local,"Haze_Arsenal.esp");
  if(!value){SKSE::log::error("Haze price form missing local={:06X}",entry.local);continue;}
  value->value=scaled(entry.base,entry.ammo?ammoScale:gunScale);++count;
 }
 if(extraGuns)count+=extraGuns(gunScale);   // P2: SHOP pack guns (set by the plugin after the registry)
 std::array<std::pair<RE::TESObjectMISC*,std::int32_t>,hazePartItems::catalog.size()+hazeUpgradeKits::catalog.size()+hazePartKits::catalog.size()> partForms{};
 unsigned partCount=0;
 const auto capturePart=[&](unsigned local){
  auto value=data->LookupForm<RE::TESObjectMISC>(local,"Haze_Arsenal.esp");
  if(!value){SKSE::log::error("Haze part price form missing local={:06X}",local);return;}
  auto found=partBases.find(local);
  if(found==partBases.end()){
   if(value->value<0){SKSE::log::error("Haze part price base invalid local={:06X} value={}",local,value->value);return;}
   found=partBases.emplace(local,value->value).first;
  }
  partForms[partCount++]={value,found->second};
 };
 for(const auto& item:hazePartItems::catalog)capturePart(item.local);
 for(const auto& kit:hazePartKits::catalog)capturePart(kit.local);   // P5a
 for(const auto& kit:hazeUpgradeKits::catalog)capturePart(kit.local);
 // Snapshot every available form before writing any of them. A missing form is
 // added only when it first becomes available; existing bases are never recaptured.
 for(unsigned i=0;i<partCount;++i){
  const auto [value,base]=partForms[i];value->value=base==0?0:scaled(base,partScale);
 }
 if(extraKits)for(auto kit:extraKits()){   // pack kits follow the part price multiplier too
  if(!kit)continue;auto found=packKitBases.find(kit);
  if(found==packKitBases.end()){if(kit->value<0)continue;found=packKitBases.emplace(kit,kit->value).first;}
  kit->value=found->second==0?0:scaled(found->second,partScale);++partCount;
 }
 SKSE::log::info("Haze prices applied: guns={} ammo={} parts={} records={}/{} partRecords={} current bases (noncompounding)",gunScale,ammoScale,partScale,count,catalog.size(),partCount);
}
}
