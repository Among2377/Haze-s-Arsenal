#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace ufg {
// ActorState::IsWeaponDrawn includes WantToSheathe and Sheathing. Those are
// presentation states, never permission to fire a release-triggered weapon.
constexpr bool fullyDrawn(unsigned weaponState) { return weaponState==3; }

// Native crossbow down starts an attack animation before Haze decides whether
// a round can fire. Fence an unavailable gun for the whole gesture while
// leaving the restored physical edge available to Haze's reload/pump handler.
// User decision (A): every gun, not only shotguns - an empty / reloading / owed-action / faulted gun's held
// trigger otherwise kept starting engine attacks that went melee (SBF ready). `shotgun` is kept for the call sites.
constexpr bool nativePrimaryAllowed(bool generallyAllowed,bool /*shotgun*/,int loaded,
 bool reloading,bool needsCycle,bool fault) {
 return generallyAllowed&&loaded>0&&!reloading&&!needsCycle&&!fault;
}

// Cancelling shell loading advances the input epoch. A queued up from that
// same physical tap may then be rejected. Consume its down as well, so it
// cannot leave held/trigger.down behind. Pump resume is handled separately.
template<class Trigger>
void recordPrimaryEdge(Trigger& trigger,bool& held,bool& armed,bool pressed,
 bool eligible,bool cancelledLoading,bool onPress=false) {
 if(cancelledLoading){trigger={};held=armed=false;return;}
 trigger.input(pressed,eligible,onPress);held=pressed;if(!pressed||(onPress&&eligible))armed=true;
}

struct GunInputContext {
 std::uint64_t epoch=0;
 std::uint32_t weapon=0;
 unsigned state=0;
 bool observe(std::uint32_t selected,unsigned drawState) {
  if(weapon==selected&&state==drawState)return false;
  weapon=selected;state=drawState;++epoch;return true;
 }
 void invalidate(){++epoch;}
 bool accepts(std::uint64_t eventEpoch,std::uint32_t eventWeapon) const {
  return weapon&&fullyDrawn(state)&&eventWeapon==weapon&&eventEpoch==epoch;
 }
 void reset(){weapon=0;state=0;++epoch;}
};

// a shotgun ADS shot leaves attack state 1 with the drawn-bow movement profile - the released crossbow aim,
// not a melee draw. Only for shotguns; 1 is the melee draw state elsewhere. (Shared by ReleasedAimCleanup and the fence.)
constexpr bool shotgunAimResidue(unsigned attackState,bool shotgun){return shotgun&&attackState==1;}
// F03: a Haze gun is a crossbow. The melee attack states (draw, swing, hit, next attack, follow-through)
// are never one of its actions - except the shotgun aim residue above. Bash (6) and the bow states
// (8..) are not melee here.
constexpr bool foreignMeleeAttack(unsigned attackState,bool shotgun){
 return attackState>=1&&attackState<=5&&!shotgunAimResidue(attackState,shotgun);
}
// (trial, MCM [AutoPressOwned]): an assault rifle / SMG owned like a DMR - no engine crossbow attack per shot.
constexpr bool pressPrimaryOwned(unsigned caliber,bool ordinaryView,bool adsEnabled,bool autoOwned){
 return adsEnabled&&ordinaryView&&(caliber==2||caliber==3||caliber==4||(autoOwned&&(caliber==0||caliber==1)));
}
// a shotgun owns its primary press too (no native crossbow attack per shot - its
// leftover attack state 1 read as a melee ready state by melee mods such as SCAR).
constexpr bool pressShotgunOwned(bool shotgun,bool ordinaryView,bool adsEnabled){return shotgun&&adsEnabled&&ordinaryView;}
constexpr bool pressPrimary(unsigned caliber,bool ordinaryView,bool adsEnabled){
 return adsEnabled&&ordinaryView&&(caliber==2||caliber==3||caliber==4);
}
// The PlayerControls hook sees physical edges before it temporarily suppresses
// their symbolic action. An independently ordered event sink cannot lose our
// release or resurrect an automatic hold from its delayed down task.
struct PhysicalPrimary {
 std::uint64_t key=0,epoch=0;
 std::uint32_t weapon=0;
 bool down=false;
 void input(std::uint64_t physicalKey,bool isDown,bool isUp,const GunInputContext& context){
  if(isDown){key=physicalKey;epoch=context.epoch;weapon=context.weapon;down=true;}
  if(isUp&&key==physicalKey)down=false;
 }
 bool holding(const GunInputContext& context)const{return down&&context.accepts(epoch,weapon);}
 // Device snapshots can only release an existing hold, never create a press.
 bool reconcile(bool known,bool pressed){if(!down||!known||pressed)return false;down=false;return true;}
 void reset(){*this={};}
};

// A native bow/crossbow handler also receives our physical aim gesture. Its
// release must not survive Ready Weapon, an equip change, a menu or sheathing.
// Keep the cancelled gesture until its physical up; a new down starts fresh.
struct NativePrimaryGesture {
 std::uint64_t key=0,epoch=0;
 std::uint32_t weapon=0;
 bool down=false,cancelled=false,delivered=false,cleanup=false,ownedReleaseCleanup=false,ownedReleaseGraphCancelled=false;
 bool active() const{return down&&weapon&&!cancelled;}
 void cancel(){if(weapon&&down){cancelled=true;cleanup=cleanup||delivered;}}
 void observe(const GunInputContext& context){if(weapon&&down&&!context.accepts(epoch,weapon))cancel();}
 bool input(std::uint64_t physicalKey,bool isDown,bool isUp,const GunInputContext& context,bool allowed,bool ownsRelease=false){
  if(isDown){
   key=physicalKey;epoch=context.epoch;weapon=fullyDrawn(context.state)?context.weapon:0;
   down=true;cancelled=weapon&&!allowed;delivered=false;cleanup=false;ownedReleaseCleanup=false;ownedReleaseGraphCancelled=false;
  }
  if(!down||key!=physicalKey||!weapon)return false;
  observe(context);
  // A shotgun's native down is used for aim only. Haze owns its real shot and
  // pump/reload. Cancel before resetting the gesture on up, so PlayerControls
  // never interprets release as a second crossbow shot/automatic reload.
  if(isUp&&ownsRelease&&!cancelled){cancel();ownedReleaseCleanup=cleanup;}
  const bool suppress=cancelled;
  if(isUp){down=false;weapon=0;delivered=false;}
  return suppress;
 }
 void nativeDown(){if(weapon&&down&&!cancelled)delivered=true;}
 bool mayStopGraph(bool ownedActionInFlight) const{return !ownedReleaseCleanup||!ownedActionInFlight;}
 // A foreign gesture can arrive while held-bit cleanup is postponed by a
 // legitimate offhand/bash action. It must also discard that old graph debt.
 void abandonReleaseGraph(){if(ownedReleaseCleanup)ownedReleaseGraphCancelled=true;}
 void cleaned(){cleanup=false;delivered=false;ownedReleaseCleanup=false;ownedReleaseGraphCancelled=false;}
 void reset(){*this={};}
};

// A pump-resume click is fenced for the whole physical gesture. Its key lease
// must be released even when native shotgun up is also suppressed. Perform
// that cleanup before the caller can return early from native input routing.
template<class KeySet>
bool routePrimaryGesture(NativePrimaryGesture& native,KeySet& cycleKeys,
 std::uint64_t key,bool isDown,bool isUp,const GunInputContext& context,bool allowed,bool ownsRelease){
 const bool cycleRelease=isUp&&cycleKeys.erase(key)!=0;
 const bool suppressed=native.input(key,isDown,isUp,context,allowed,ownsRelease);
 return suppressed||cycleRelease;
}

// in an ADS context the off-hand button IS the aim. Its held repeats arrive every frame and
// silently discarded the released-aim debt, so a shotgun kept BowDrawn movement after ADS ended. Only a
// fresh primary down or a real off-hand (block) press discards it; a held ADS pauses it (advance).
constexpr bool inputDiscardsReleasedAim(bool primaryDown,bool offhandPressed,bool adsGesture){
 return primaryDown||(offhandPressed&&!adsGesture);
}
// A shotgun/revolver owns its shot, so its native aim release must not end a
// still-running shot/reload/pump. Held bits are cleaned ONCE elsewhere; this
// bounded lease preserves only the owed graph finish until that action ends.
// It never writes actor state, controls or native held bits. A fresh input or
// different context cancels it, rather than borrowing the next aim's graph.
struct ReleasedAimCleanup {
 enum class Result { none,stopGraph,completed,persistent,exhausted,cancelled };
 std::uint32_t weapon=0;
 std::uint64_t epoch=0;
 int view=-1;
 bool sneak=false,pending=false,verifying=false;
 double age=0,settled=0,verifyWait=0;
 unsigned updates=0,attempts=0;
 static constexpr unsigned maxAttempts=3,minIdleUpdates=2;
 static constexpr double idleSeconds=.1,verifySeconds=.1,maxAgeSeconds=8.;
 void reset(){*this={};}
 bool arm(const GunInputContext& context,int camera,bool crouched){
  reset();
  if(!context.weapon||!fullyDrawn(context.state)||(camera!=0&&camera!=9))return false;
  weapon=context.weapon;epoch=context.epoch;view=camera;sneak=crouched;pending=true;return true;
 }
 bool matches(const GunInputContext& context,int camera,bool crouched) const{
  return context.accepts(epoch,weapon)&&camera==view&&crouched==sneak;
 }
 Result advance(double dt,const GunInputContext& context,int camera,bool crouched,
  bool ownedAction,bool idle,bool safe,unsigned attack,bool shotgun=false,bool aiming=false){
  if(!pending)return Result::none;
  if(!matches(context,camera,crouched)){reset();return Result::cancelled;}
  // r20: the fire button is usually released while ADS is still held. A held ADS pauses the
  // debt (no aging, no idle progress) instead of cancelling it; it is settled once ADS ends.
  // r22: checked before idle/safe — the held aim button itself made the input "unsafe" and cancelled the debt.
  if(aiming){settled=verifyWait=0;updates=0;verifying=false;return Result::none;}
  if(!idle||!safe){reset();return Result::cancelled;}
  if(!std::isfinite(dt)||dt<=0)return Result::none;
  const double step=std::min(dt,.25);age+=step;
  if(age>=maxAgeSeconds){pending=false;return Result::exhausted;}
  if(ownedAction){settled=verifyWait=0;updates=0;verifying=false;return Result::none;}
  if(attack==0){pending=false;return Result::completed;}
  // Only the released native aim states are eligible. A real fire, bash,
  // melee or other graph state belongs to someone else, so discard the debt.
  // a shotgun ADS shot leaves state 1 with the drawn-bow movement profile;
  // only for shotguns is that the released aim (1 is the melee draw state elsewhere).
  if(attack!=8&&attack!=9&&attack!=10&&!shotgunAimResidue(attack,shotgun)){reset();return Result::cancelled;}
  if(verifying){
   verifyWait+=step;
   if(verifyWait<verifySeconds)return Result::none;
   verifying=false;verifyWait=settled=0;updates=0;
   if(attempts>=maxAttempts){pending=false;return Result::exhausted;}
   return Result::persistent;
  }
  if(attempts>=maxAttempts){pending=false;return Result::exhausted;}
  settled+=step;++updates;
  if(settled<idleSeconds||updates<minIdleUpdates)return Result::none;
  settled=0;updates=0;++attempts;verifying=true;verifyWait=0;
  return Result::stopGraph;
 }
};

// A bounded cleanup lease per completed Haze draw. Require an actual stale
// attached state for half a safe, idle second and at least three actual
// updates, including when it arrives late. Drawn state is already required;
// the extra window distinguishes a transient attached state from a stall.
// Rejected graph requests or interrupted verification retain the lease, with
// at most three graph attempts and one narrow fallback. Real owned actions
// retire it. This never enables controls disabled by a quest/another mod.
// ADS after a draw of a DRAWSETTLE pack gun waits for the draw clip's own end marker.
// A new weapon / equip serial starts settled (a gun already drawn at load plays no draw clip); seeing the weapon state
// leave "drawn" arms it; the marker of the same weapon and serial settles it; the timeout is the fallback.
struct DrawSettle {
  std::uint32_t weapon=0;std::uint64_t serial=0;double waited=0;bool settled=true,timedOut=false;
  void observe(std::uint32_t w,std::uint64_t s,bool guard,bool drawn,double dt,double timeout){
   if(!guard||!w){*this={};return;}
   if(w!=weapon||s!=serial){weapon=w;serial=s;settled=true;waited=0;timedOut=false;}
   if(!drawn){settled=false;waited=0;return;}
   if(settled)return;
   if(dt>0&&dt<1)waited+=dt;
   if(waited>=timeout){settled=true;timedOut=true;}
  }
  // true = this draw's marker (weapon + equip serial); a stale / other weapon's marker changes nothing
  bool marker(std::uint32_t w,std::uint64_t s){if(w&&w==weapon&&s==serial){settled=true;timedOut=false;return true;}return false;}
  [[nodiscard]] bool blocks()const{return weapon&&!settled;}
};
struct DrawReadyRecovery {
 std::uint32_t weapon=0;
 bool drawn=false,pending=false;
 double settled=0;
 unsigned settledUpdates=0;
 std::uint64_t verificationEpoch=0;
 bool verification=false;
 double verificationWait=0;
 unsigned attempts=0;
 static constexpr unsigned maxAttempts=3;
 static constexpr double settleSeconds=.5;
 static constexpr unsigned minStableUpdates=3;
 void observe(std::uint32_t selected,bool fullyReady) {
  if(weapon==selected&&drawn==fullyReady)return;
  weapon=selected;drawn=fullyReady;settled=0;settledUpdates=0;verification=false;verificationWait=0;attempts=0;
  pending=weapon&&drawn;
 }
 void action(){pending=false;settled=0;settledUpdates=0;verification=false;verificationWait=0;}
 void pause(){settled=0;settledUpdates=0;verification=false;verificationWait=0;}
 void verify(std::uint64_t epoch){verificationEpoch=epoch;verification=true;verificationWait=0;}
 bool verifyPersistent(double dt,std::uint64_t epoch,bool idleSafe,bool bowAttached){
  if(!verification)return false;
  if(epoch!=verificationEpoch||!idleSafe||!bowAttached){pause();return false;}
  if(!std::isfinite(dt)||dt<=0)return false;
  verificationWait+=std::min(dt,.25);
  if(verificationWait<.1)return false;
  verification=false;return true;
 }
 bool advance(double dt,bool idle,bool safe,bool staleAttached) {
  if(!pending||verification||attempts>=maxAttempts)return false;
  if(!idle||!safe||!staleAttached){pause();return false;}
  if(!std::isfinite(dt)||dt<=0)return false;
  settled+=std::min(dt,.25);
  if(settledUpdates<minStableUpdates)++settledUpdates;
  if(settled<settleSeconds||settledUpdates<minStableUpdates)return false;
  settled=0;settledUpdates=0;++attempts;return true;
 }
 void reset(){*this={};}
};
}
