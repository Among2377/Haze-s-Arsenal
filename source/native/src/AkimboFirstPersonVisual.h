#pragma once
#include "WeaponVisuals.h"
#include "AkimboPolicy.h"
namespace hazeAkimboFirstVisual {
inline hazeAkimbo::AbilityState seen;
inline RE::NiPointer<RE::NiNode> target;
inline RE::NiPointer<RE::NiAVObject> clone,observed;
inline RE::NiPointer<RE::NiNode> modelRoot;
inline std::chrono::steady_clock::time_point retryAfter{};
inline void clear(){
 // Strongly retain only the owned attachment target, not the actor's whole
 // skeleton. Detach only our own clone from that exact target on rebuild.
 hazeWeaponVisuals::forgetAkimboLeftModel(modelRoot.get());
 if(clone&&target&&clone->parent==target.get())target->DetachChild(clone.get());
 modelRoot.reset();clone.reset();observed.reset();target.reset();seen.clear();
}
inline RE::NiNode* model(){return modelRoot.get();}
inline void update(RE::PlayerCharacter* player,bool sessionReady,std::uint64_t session,std::uint64_t equip){
 if(!player)return;
 const auto root=player->Get3D(true);
 const auto item=player->GetEquippedObject(false);const auto weapon=item?item->As<RE::TESObjectWEAP>():nullptr;
 const auto profile=weapon?hazeRegistry::profileOf(weapon):std::nullopt;
 const bool ownedAkimbo=profile&&hazeAkimbo::weapon(variants[*profile].id);
 const bool wanted=sessionReady&&root&&root!=player->Get3D(false)&&ownedAkimbo&&
     player->IsWeaponDrawn()&&!player->IsDead();
 const auto id=reinterpret_cast<std::uintptr_t>(root);
 if(seen.matches(wanted,id,session,equip)&&(!clone||clone->parent==target.get())&&(!observed||observed->parent))return;
 if(!wanted){clear();seen.observe(false,id,session,equip);return;}
 const auto now=std::chrono::steady_clock::now();if(now<retryAfter)return;
 clear();
 static const RE::BSFixedString markerName{"HazeAkimboLeftMuzzle"},magicName{"NPC L MagicNode [LMag]"};
 // If the engine has actually attached this view's effect, reuse that observed
 // scene instead of relying on a possible FP effect or creating a duplicate.
 if(root->GetObjectByName(markerName)){
  static const RE::BSFixedString rootName{"HazeAkimboLeftRoot"};
  if(auto existing=root->GetObjectByName(rootName);existing&&existing->parent&&hazeWeaponVisuals::heldLeftModel(existing,root)){
   observed.reset(existing);modelRoot.reset(existing->AsNode());seen.observe(true,id,session,equip);return;
  }
 }
 auto magic=root->GetObjectByName(magicName);auto attach=magic?magic->AsNode():nullptr;
 if(!attach){retryAfter=now+std::chrono::milliseconds(250);return;}
 auto model=hazeWeaponVisuals::source(R"(Haze\Akimbo\M1911Left.nif)");
 auto copy=model?model->Clone():nullptr;
 clone.reset(copy?netimmerse_cast<RE::NiAVObject*>(copy):nullptr);
 if(!clone){retryAfter=now+std::chrono::milliseconds(250);return;}
 hazeWeaponVisuals::stripCollision(clone.get());
 clone->name="HazeAkimboFirstPersonLeft";
 static const RE::BSFixedString rootName{"HazeAkimboLeftRoot"};
 if(auto object=clone->GetObjectByName(rootName))modelRoot.reset(object->AsNode());
 target.reset(attach);target->AttachChild(clone.get(),true);
 RE::NiUpdateData update{};clone->Update(update);
 seen.observe(true,id,session,equip);retryAfter={};
}
}
