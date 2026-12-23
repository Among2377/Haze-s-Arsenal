#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "NativeFire.h"
#include "PackAudio.h"
// suppressor part (flag "silent"). The deleted Suppressed variant guns differed from their base guns by the
// suppressed attack sounds (SNAM/XNAM) and the Silent detection level (VNAM). The part reproduces both for the player's
// held instance only, by changing the shared base WEAP while the player fires it.
// H5: the change no longer lasts while the gun is held (NPCs with the same gun were silenced meanwhile):
//  - verified native fire (the usual path): applied around the synchronous Weapon.Fire call only (Shot scope);
//  - Papyrus bridge fallback for one shot: applied from the dispatch until that shot's transaction completes;
//  - native fire unavailable on this runtime: the previous hold-time behaviour.
// Restored on game load as before. Sounds: Haze_Arsenal.esp 0x2007 (former M4/UMP45 Suppressed) for every gun, 0x2011
// (former L118A2 Suppressed) for bolt-audio rifles.
// a pack gun's own sounds through the same per-shot ownership:
//  - SOUND|...|silent: with the suppressor its 2D / 3D pair replaces 0x2007 / 0x2011 (level Silent as before);
//  - SOUND|...|fire: without the suppressor its pair is the attack sound of the shot (level unchanged). Per-shot and
//    bridge-shot modes only: the hold-time fallback never changes an unsuppressed gun (no leak to NPCs of the same form).
// A pair that does not resolve keeps the Haze behaviour (common suppressed sound / the WEAP's own sound).
namespace hazeSuppressor {
struct Saved{RE::BGSSoundDescriptorForm* attack=nullptr;RE::BGSSoundDescriptorForm* attack2D=nullptr;RE::SOUND_LEVEL level=RE::SOUND_LEVEL::kNormal;};
struct Want{RE::BGSSoundDescriptorForm* threeD=nullptr;RE::BGSSoundDescriptorForm* twoD=nullptr;bool silent=false;};
inline RE::TESObjectWEAP* changed=nullptr;
inline Saved saved;
inline RE::BGSSoundDescriptorForm* rifleSound=nullptr;
inline RE::BGSSoundDescriptorForm* boltSound=nullptr;
inline RE::TESObjectWEAP* armed=nullptr;     // the held gun whose shot sounds are changed (set every update)
inline Want armedWant;
inline bool asyncShot=false;
inline unsigned logs=0;
inline void init(){
 auto d=RE::TESDataHandler::GetSingleton();if(!d)return;
 rifleSound=d->LookupForm<RE::BGSSoundDescriptorForm>(0x2007,"Haze_Arsenal.esp");
 boltSound=d->LookupForm<RE::BGSSoundDescriptorForm>(0x2011,"Haze_Arsenal.esp");
 SKSE::log::info("Suppressor sounds: rifle={} bolt={}",rifleSound!=nullptr,boltSound!=nullptr);
}
inline void restore(){
 if(!changed)return;
 changed->attackSound=saved.attack;changed->attackSound2D=saved.attack2D;changed->soundLevel=saved.level;
 if(logs<8){++logs;HAZE_DIAG_INFO("Suppressor restored on {:08X}",changed->GetFormID());}
 changed=nullptr;asyncShot=false;
}
inline bool apply(RE::TESObjectWEAP* weapon,const Want& w){
 if(!weapon||changed||!w.threeD||!w.twoD)return false;
 saved={weapon->attackSound,weapon->attackSound2D,weapon->soundLevel.get()};
 weapon->attackSound=w.threeD;weapon->attackSound2D=w.twoD;if(w.silent)weapon->soundLevel=RE::SOUND_LEVEL::kSilent;changed=weapon;
 if(logs<8){++logs;HAZE_DIAG_INFO("Suppressor applied on {:08X} silent={} pack={} mode={}",weapon->GetFormID(),w.silent,
   w.threeD!=rifleSound&&w.threeD!=boltSound,hazeNativeFire::verified?"per-shot":"hold");}
 return true;
}
// The sounds a shot of this gun should use (pack = the held gun's pack data or nullptr).
inline Want wanted(bool silent,bool bolt,const hazePack::Gun* pack){
 Want w;
 if(silent){
  if(pack&&pack->silentSound&&hazePackAudio::resolve(*pack->silentSound,w.twoD,w.threeD)){w.silent=true;return w;}
  auto sound=bolt&&boltSound?boltSound:rifleSound;w={sound,sound,true};return w;
 }
 if(pack&&pack->fireSound)hazePackAudio::resolve(*pack->fireSound,w.twoD,w.threeD);
 return w;
}
// Main thread, every player update (under the Plugin lock). shotInFlight = a Fire transaction is still pending.
inline void update(RE::TESObjectWEAP* weapon,bool silent,bool bolt,bool shotInFlight,const hazePack::Gun* pack=nullptr){
 armedWant=weapon?wanted(silent,bolt,pack):Want{};
 armed=armedWant.threeD?weapon:nullptr;
 const bool hold=armed&&!hazeNativeFire::verified&&armedWant.silent;   // the fallback holds a suppressor only
 if(changed&&(changed!=armed||(!hold&&!(asyncShot&&shotInFlight))))restore();
 if(hold&&!changed)apply(armed,armedWant);
}
// Around one synchronous native Weapon.Fire call.
struct Shot{
 bool owned=false;
 explicit Shot(RE::TESObjectWEAP* weapon){owned=armed&&weapon==armed&&apply(weapon,armedWant);}
 ~Shot(){if(owned)restore();}
 Shot(const Shot&)=delete;Shot& operator=(const Shot&)=delete;
};
// A Papyrus-bridge shot: kept until update() sees the transaction finish.
inline void beginAsyncShot(RE::TESObjectWEAP* weapon){if(armed&&weapon==armed&&apply(weapon,armedWant))asyncShot=true;}
}
