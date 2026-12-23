#pragma once
// Test-only adapter: the few game types HitConditions.h reads.
// Mirrors with real flag values;
// handles expose native_handle() like RE::BSPointerHandle, flags underlying() like stl::enumeration.
#include <cstdint>
namespace RE {
using FormID=std::uint32_t;
enum class ActorValue{kHealth};
struct TESObjectWEAP{FormID id=1;FormID GetFormID()const{return id;}};
struct Handle{std::uint32_t value=0;std::uint32_t native_handle()const{return value;}};
struct Actor{
 FormID id=0;float hp=60,hpMax=100;mutable unsigned reads=0;std::uint32_t handle=0;
 FormID GetFormID()const{return id;}
 Handle GetHandle(){return {handle?handle:id};}
 float GetActorValue(ActorValue)const{++reads;return hp;}
 float GetActorValueMax(ActorValue)const{++reads;return hpMax;}
};
struct HitData{
 enum class Flag:std::uint32_t{kBlocked=1u<<0,kBlockWithWeapon=1u<<1,kCritical=1u<<3,kSneakAttack=1u<<11,kIgnoreCritical=1u<<12};
 struct Flags{std::uint32_t bits=0;bool any(Flag f)const{return bits&static_cast<std::uint32_t>(f);}void set(Flag f){bits|=static_cast<std::uint32_t>(f);}std::uint32_t underlying()const{return bits;}} flags;
 Handle aggressor,target,sourceRef;
 TESObjectWEAP* weapon=nullptr;float totalDamage=10,sneakAttackBonus=100,bonusHealthDamageMult=1;
};
}
