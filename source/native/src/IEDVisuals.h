#pragma once
#include "ModRuntime.h"
#include "IEDVisualPolicy.h"
#include <chrono>
#include <charconv>
#include <unordered_set>
// Optional IED-only bridge: publish scalar conditions, let IED select/clone/
// retire passive models through its own AO and official Evaluate API. Never
// traverse IED scene nodes, mutate base weapons, or retain ExtraData pointers.
namespace hazeIEDVisuals {
struct Row{RE::TESObjectWEAP* weapon=nullptr;RE::TESGlobal* state=nullptr;std::unordered_set<unsigned> masks;};
inline std::vector<Row> rows;
inline std::unordered_map<std::string,unsigned> bits;
inline std::unordered_set<RE::FormID> tracked;
inline std::atomic_bool dirty=true,resetWanted=true;
inline std::shared_ptr<const hazeModRuntime::Active> published;
inline std::chrono::steady_clock::time_point next{},safety{};
inline unsigned warnings=0;
inline bool wasReady=false;
inline void reset(){resetWanted.store(true);dirty.store(true);}
inline void inventoryChanged(RE::FormID item){if(tracked.contains(item))dirty.store(true);}
inline void init(){
 rows.clear();bits.clear();tracked.clear();reset();warnings=0;
 if(!GetModuleHandleW(L"ImmersiveEquipmentDisplays.dll"))return;
 auto d=RE::TESDataHandler::GetSingleton();if(!d)return;
 std::ifstream f("Data/SKSE/Plugins/HazeIEDVisuals.txt",std::ios::binary);std::string line;
 if(!std::getline(f,line))return;
 if(!line.empty()&&line.back()=='\r')line.pop_back();
 if(line!="VERSION|1")return;
 std::vector<Row> parsed;std::unordered_map<std::string,unsigned> parsedBits;
 bool bad=false;
 auto integer=[](std::string_view text)->std::optional<unsigned>{unsigned n=0;auto [end,ec]=std::from_chars(text.data(),text.data()+text.size(),n);if(ec!=std::errc{}||end!=text.data()+text.size()||!n||n>1023)return {};return n;};
 while(std::getline(f,line)){
  if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.empty()||line.front()=='#')continue;
  auto c=hazeMods::splitBar(line);
  if(c.size()==3&&c[0]=="PART"){
   auto b=integer(c[2]);if(!b||(*b&(*b-1))||c[1].empty()||parsedBits.size()>=16||!parsedBits.emplace(std::string(c[1]),*b).second){bad=true;break;}
  }else if(c.size()==4&&c[0]=="GUN"){
   auto w=hazeMods::hexLocal(c[1]),g=hazeMods::hexLocal(c[2]);
   Row row;row.weapon=w?d->LookupForm<RE::TESObjectWEAP>(*w,"Haze_Arsenal.esp"):nullptr;row.state=g?d->LookupForm<RE::TESGlobal>(*g,"Haze_Arsenal_IED.esp"):nullptr;
   if(!row.weapon||!row.state||parsed.size()>=variants.size()){bad=true;break;}
   for(const auto& prior:parsed)if(prior.weapon==row.weapon||prior.state==row.state)bad=true;
   std::string_view rest=c[3];for(;;){const auto comma=rest.find(',');auto n=integer(rest.substr(0,comma));if(!n||!row.masks.insert(*n).second){bad=true;break;}if(comma==rest.npos)break;rest.remove_prefix(comma+1);}
   parsed.push_back(std::move(row));
  }else {bad=true;break;}
 }
 if(bad||parsed.empty()||parsedBits.empty()){SKSE::log::warn("IED appearances: mapping missing/incompatible; base appearance retained");return;}
 rows=std::move(parsed);bits=std::move(parsedBits);for(auto& r:rows)tracked.insert(r.weapon->GetFormID());
 SKSE::log::info("IED appearances: {} weapons; unique inventory item only",rows.size());
}
inline bool evaluate(RE::PlayerCharacter* p){
 auto vm=RE::BSScript::Internal::VirtualMachine::GetSingleton();RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb;
 // IED::Evaluate queues its own safe controller evaluation. An older queued
 // evaluation can only read the newest globals; it cannot apply stale parts.
 return vm&&vm->DispatchStaticCall("IED","Evaluate",RE::MakeFunctionArguments(static_cast<RE::Actor*>(p)),cb);
}
inline void update(RE::PlayerCharacter* p,bool ready){
 auto main=RE::Main::GetSingleton();if(rows.empty()||!p||!main||main->threadID!=GetCurrentThreadId())return;
 auto active=std::atomic_load(&hazeModRuntime::published);if(active!=published){if(!hazeModRuntime::sameLook(active.get(),published.get()))dirty.store(true);published=active;}
 bool clear=resetWanted.exchange(false);if(ready!=wasReady){wasReady=ready;clear=true;dirty=true;}
 bool changed=false;
 if(clear){for(auto&r:rows){changed|=r.state->value!=0.f;r.state->value=0.f;}next={};safety={};}
 const auto now=std::chrono::steady_clock::now();
 if(ready&&now>=next&&(dirty.load()||now>=safety)){
  dirty=false;next=now+std::chrono::milliseconds(200);safety=now+std::chrono::seconds(30);
  auto inventory=p->GetInventory([](RE::TESBoundObject& item){return tracked.contains(item.GetFormID());});
  std::scoped_lock guard(hazeModRuntime::lock);
  for(auto&r:rows){
   unsigned mask=0;const auto found=inventory.find(r.weapon);
   if(found!=inventory.end()&&found->second.first==1&&found->second.second){
    const auto entry=found->second.second.get();int listed=0,marked=0;std::uint32_t id=0;
    if(entry->extraLists)for(auto x:*entry->extraLists){if(!x)continue;const auto count=x->GetCount();if(count<=0||count>1){listed=2;break;}listed+=count;if(auto n=hazeModRuntime::idOf(x)){++marked;id=n;}}
    const auto instance=hazeModRuntime::find(id);const bool valid=instance&&instance->weapon==r.weapon->GetFormID()&&hazeModRuntime::catalog.valid();
    if(hazeIEDPolicy::unique(found->second.first,listed,marked,valid)){
     const auto row=hazeModRuntime::rowOf(r.weapon);
     if(row)for(auto pi:hazeMods::effective(hazeModRuntime::catalog,instance->loadout,*row).parts)if(pi!=hazeMods::none){
      const auto& part=hazeModRuntime::catalog.parts[static_cast<std::size_t>(pi)];const auto b=bits.find(part.id);if(b!=bits.end())mask|=b->second;
     }
    }
   }
   if(!r.masks.contains(mask)||hazeRegistry::replaced(r.weapon))mask=0;   // the pre-built part NIFs show the old model
   if(r.state->value!=static_cast<float>(mask)){r.state->value=static_cast<float>(mask);changed=true;}
  }
 }
 if((changed||clear)&&!evaluate(p)){
  // Refuse modified appearances when the optional API cannot be dispatched.
  for(auto&r:rows)r.state->value=0.f;
  if(warnings++<3)SKSE::log::warn("IED appearances: Evaluate dispatch failed; reverting to base models");
  // bounded safety scan, no per-frame retry loop
 }
}
}
