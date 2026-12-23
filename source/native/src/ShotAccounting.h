#pragma once
#include <cstdint>
#include <cmath>
#include <atomic>
namespace ufg {
struct ShotReceipt {
 std::uint32_t token=0,weapon=0,ammo=0;unsigned launches=0;bool mismatch=false;unsigned expected=1;
 void begin(std::uint32_t t,std::uint32_t w,std::uint32_t a,unsigned count=1){*this={t,w,a,0,count==0||count>64,count};}
 void observe(std::uint32_t w,std::uint32_t a){if(!token||w!=weapon)return;++launches;mismatch|=a!=ammo;}
 bool confirmed(std::uint32_t t) const{return t&&t==token&&expected>0&&launches==expected&&!mismatch;}
 // A partially created shell has already fired. It may commit one observed
 // inventory consumption, but cannot authorize repair, refund, or retry.
 bool partial(std::uint32_t t) const{return t&&t==token&&launches>0&&launches<expected&&!mismatch;}
};
// Shared by every pellet of one shell. Not serialized; surviving projectiles
// cannot carry a claim across a load. Ordinary single-projectile guns omit it.
struct ShotXP {
 std::atomic_bool claimed=false;
 bool claim(bool eligible=true){bool prior=false;return eligible&&claimed.compare_exchange_strong(prior,true);}
};
inline bool repairMissingConsumption(bool authorized,bool supportedAmmo,bool receipt,int consumed,int otherConsumed,int available){
 return authorized&&supportedAmmo&&receipt&&consumed==0&&otherConsumed==0&&available>0;
}
inline float settledDamage(float before,float current,bool eligible,bool alive){
 if(!eligible||!alive||!std::isfinite(before)||!std::isfinite(current)||current<0||current>=before)return 0;
 return before-current;
}
}
