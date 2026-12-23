#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include <atomic>
#include <cmath>
#include <cstring>
namespace hazeAmmoDisplay {
inline std::array<RE::TESAmmo*,12> forms{};
inline bool available=false;
inline void init(){
 auto d=RE::TESDataHandler::GetSingleton();
 for(unsigned i=0;i<forms.size();++i)forms[i]=d->LookupForm<RE::TESAmmo>(0x2800+i,"Haze_Arsenal.esp");
 available=std::all_of(forms.begin(),forms.end(),[](auto a){return a!=nullptr;});
}
inline void hide(RE::Actor* actor){
 if(!available||!actor)return;
 auto ammo=actor->GetCurrentAmmo();
 if(!ammo||std::find(forms.begin(),forms.end(),ammo)==forms.end())return;
 // Only the actor's equipped clone. Never edit the shared model, world references,
 // quiver attachment node, or vanilla ammunition visibility.
 for(bool first:{false,true}){
  if(first&&!actor->IsPlayerRef())break;
  auto& biped=actor->GetBiped(first);if(!biped)continue;
  auto& object=biped->objects[RE::BIPED_OBJECT::kQuiver];
  if(object.item==ammo&&object.partClone&&!object.partClone->GetAppCulled())object.partClone->SetAppCulled(true);
 }
}
// (tester: a box intermittently stood at the character's feet until the ammo was re-equipped): the
// nocked-arrow attach (Actor::AttachArrow) clones the equipped AMMO model as one round, which detaches ArrowQuiver.
// The boxes changed in 0.99.6 (TACyrim, fixed original) keep their mesh directly under "Arrow" (count rule,
// ), so that clone is the whole box, and Haze guns have no ArrowBone to hold it. Haze guns show no nocked
// round: after the engine attach, cull every "Arrow" node in the actor's 3D while a Haze ammo is equipped (no Haze
// weapon or body NIF has a node of that name; the quiver clone is culled by hide() anyway).
inline std::atomic<unsigned> nockedCulled{0},npcCulled{0};   // NPC lines counted apart
// only an "Arrow" node of a Haze ammo box is
// culled - every Haze box NIF (Haze\AmmoBoxes\*.nif, TACyrim 0.99.6) keeps its shapes "AmmoBox_<calibre>" (and "_rounds")
// under "Arrow", and a clone keeps the names. A vanilla arrow (stuck in the body, another quiver) has no such shape: it stays.
inline bool boxName(const RE::NiAVObject* o){const char* n=o?o->name.c_str():nullptr;return n&&std::strncmp(n,"AmmoBox_",8)==0;}
inline bool hazeBox(RE::NiAVObject* arrow){
 auto node=arrow?arrow->AsNode():nullptr;if(!node)return false;
 for(auto& c:node->GetChildren()){
  if(!c)continue;if(boxName(c.get()))return true;
  if(auto sub=c->AsNode())for(auto& g:sub->GetChildren())if(g&&boxName(g.get()))return true;   // one level deeper (a wrapper node)
 }
 return false;
}
inline void cullNocked(RE::Actor* actor){
 if(!available||!actor)return;
 auto ammo=actor->GetCurrentAmmo();
 if(!ammo||std::find(forms.begin(),forms.end(),ammo)==forms.end())return;
 for(bool first:{false,true}){
  if(first&&!actor->IsPlayerRef())break;
  auto root=actor->Get3D(first);if(!root)continue;
  RE::BSVisit::TraverseScenegraphObjects(root,[&](RE::NiAVObject* o){
   if(o->name=="Arrow"&&!o->GetAppCulled()&&hazeBox(o)){   // Haze boxes only
    o->SetAppCulled(true);
    if((actor->IsPlayerRef()?nockedCulled:npcCulled).fetch_add(1)<8)HAZE_DIAG_INFO("Haze nocked ammo clone culled actor={:08X} firstPerson={} parent={} ammo={:08X}",
     actor->GetFormID(),first,o->parent?o->parent->name.c_str():"",ammo->GetFormID());
   }
   return RE::BSVisit::BSVisitControl::kContinue;
  });
 }
}
// ("이 동작이 ... 게임 안정성
// 측면에서 문제가 되지 않은지"): an NPC's nocked clone was never culled (no NPC "nocked ammo clone culled" line in the 12-16 log
// while the box stood at the NPC's feet) - the NPC attach does not always pass the AttachArrow vfunc, or builds the clone after
// it. On the main thread (the player update, as the NPC gun AI tick), 4 times a second, the loaded high-process NPCs with an
// equipped Haze ammo get the same cull as the player's attach: only the AppCulled flag of nodes named "Arrow" (nothing is
// detached or freed). Not in the Character::Update vfunc: actor updates may run off the main thread.
inline float npcSweep=0.f;
inline void sweepNpcs(float dt){
 if(!available||!std::isfinite(dt)||dt<=0)return;npcSweep+=std::min(dt,.1f);if(npcSweep<.25f)return;npcSweep=0.f;
 auto lists=RE::ProcessLists::GetSingleton();if(!lists)return;
 lists->ForEachHighActor([](RE::Actor* a){
  if(a&&!a->IsPlayerRef()&&a->Is3DLoaded()&&!a->IsDead()){auto ammo=a->GetCurrentAmmo();if(ammo&&std::find(forms.begin(),forms.end(),ammo)!=forms.end())cullNocked(a);}
  return RE::BSContainer::ForEachResult::kContinue;});
}
inline REL::Relocation<void(*)(RE::Character*,float)> original;
inline void update(RE::Character* a,float dt){original(a,dt);hide(a);}
using AttachArrow=void(*)(RE::Actor*,const RE::BSTSmartPointer<RE::BipedAnim>&);
inline REL::Relocation<AttachArrow> characterAttach,playerAttach;
// (23:44:13 CTD): the player gave all equipped shells (4784 of CB00280A) to a follower in the
// trade menu while the Saiga-12 stayed drawn; at the menu close the graph's arrowAttach ran the engine attach, which read the
// equipped ammo's inventory entry that had gone with the stack (EXCEPTION_ACCESS_VIOLATION in SkyrimSE+0x1792B8, an extra-data
// presence test on 0x3). A Haze gun shows no nocked round anyway (cullNocked), so when the actor no longer carries the equipped
// Haze ammo the engine attach is skipped. Other ammunition is never touched.
inline std::atomic<unsigned> attachSkipped{0};
inline bool carriesHazeAmmo(RE::Actor* actor){
 if(!available||!actor)return true;
 auto ammo=actor->GetCurrentAmmo();
 if(!ammo||std::find(forms.begin(),forms.end(),ammo)==forms.end())return true;   // not ours: the engine as before
 auto changes=actor->GetInventoryChanges();
 if(changes&&changes->GetCount(ammo,[](const RE::InventoryEntryData*){return true;})>0)return true;
 if(attachSkipped.fetch_add(1)<8)SKSE::log::warn("Haze ammo attach skipped: actor={:08X} has no {:08X} left (equipped ammo given away or used up)",
  actor->GetFormID(),ammo->GetFormID());
 return false;
}
// (CTD: the shells given to a follower taken back; crash- -00-28-30, same engine function 12329 as
// the attach crash): after the player hands away every round of the equipped Haze ammo, the player's process keeps its
// equipped-ammo entry (middleHigh->bothHands; GetCurrentAmmo still names the ammo with none left - log), and that entry
// still points at the extra-data list that went to the follower. The next engine look at it (the take-back add) walks freed
// data. When a Haze ammo leaves the player and none is left, that stale entry is dropped on the next task (left allocated on
// purpose: it may point at freed lists), as if the rounds had been unequipped. Other ammunition is never touched.
inline std::atomic<unsigned> staleDropped{0};
inline void playerRemoved(RE::FormID baseObject){
 if(!available||std::none_of(forms.begin(),forms.end(),[baseObject](auto a){return a&&a->GetFormID()==baseObject;}))return;
 SKSE::GetTaskInterface()->AddTask([baseObject]{
  auto p=RE::PlayerCharacter::GetSingleton();if(!p)return;
  auto ammo=p->GetCurrentAmmo();if(!ammo||ammo->GetFormID()!=baseObject)return;
  auto changes=p->GetInventoryChanges();
  if(!changes||changes->GetCount(ammo,[](const RE::InventoryEntryData*){return true;})>0)return;
  auto process=p->GetActorRuntimeData().currentProcess;auto mid=process?process->middleHigh:nullptr;if(!mid||!mid->bothHands)return;
  mid->bothHands=nullptr;
  if(staleDropped.fetch_add(1)<8)SKSE::log::warn("Haze ammo entry dropped: the player has no {:08X} left (given away or used up) - equipped-ammo entry cleared",baseObject);
 });
}
inline void attachCharacter(RE::Actor* a,const RE::BSTSmartPointer<RE::BipedAnim>& b){if(!carriesHazeAmmo(a))return;characterAttach(a,b);cullNocked(a);}
inline void attachPlayer(RE::Actor* a,const RE::BSTSmartPointer<RE::BipedAnim>& b){if(!carriesHazeAmmo(a))return;playerAttach(a,b);cullNocked(a);}
inline void install(){
 REL::Relocation<std::uintptr_t> table{RE::VTABLE_Character[0]};
 original=table.write_vfunc(hazeRuntime::slot::actorUpdate,update);
 characterAttach=table.write_vfunc(hazeRuntime::slot::attachArrow,attachCharacter);
 REL::Relocation<std::uintptr_t> player{RE::VTABLE_PlayerCharacter[0]};
 playerAttach=player.write_vfunc(hazeRuntime::slot::attachArrow,attachPlayer);
}
}
