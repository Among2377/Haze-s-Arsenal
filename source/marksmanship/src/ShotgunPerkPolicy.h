#pragma once
#include "PerkPolicy.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace haze::marksmanship::shotgun {
inline constexpr unsigned mastery=180,pointBlank=181,restInPeace=182,shellShuffle=183,
    quickDraw=184,counterBlast=185,witchHunter=186,slamFire=187,heavyPayload=188,
    boomstick=189,dragonBreath=190,capacity=192;
inline constexpr float unitsPerFoot=128.f/6.f;
inline bool within(float squaredDistance,float feet){
    return std::isfinite(squaredDistance)&&squaredDistance>=0&&squaredDistance<=(feet*unitsPerFoot)*(feet*unitsPerFoot);
}
inline unsigned threshold(unsigned pellets){return pellets>=1&&pellets<=64?(4*pellets+4)/5:0;}
inline float spread(unsigned rank){return 1-rankValue(rank,std::array{.05f,.1f,.15f,.2f,.25f});}
inline float burnMagnitude(float maximum,float level,unsigned rank){
    if(!std::isfinite(maximum)||!std::isfinite(level)||maximum<=0||level<=0)return 0;
    return std::min(maximum*rankValue(rank,std::array{.015f,.02f,.025f}),std::clamp(level,0.f,100.f));
}
// Native attack-state values 1..3 are wind-up, swing and contact. Combo wait,
// follow-through, bash, bow and spell states deliberately do not qualify.
inline bool counterAttack(unsigned state){return state>=1&&state<=3;}
struct TargetHits {std::uint32_t target=0;unsigned hits=0;bool point=false,counter=false,witch=false,burn=false,boom=false;};
struct ShellHits {
    unsigned pellets=0,total=0;
    std::array<TargetHits,64> targets{};
    explicit ShellHits(unsigned n):pellets(n>=1&&n<=64?n:0){}
    TargetHits* hit(std::uint32_t target){
        if(!target||!pellets||total>=pellets)return nullptr;
        for(auto& row:targets)if(row.target==target||!row.target){row.target=target;++row.hits;++total;return &row;}
        return nullptr;
    }
    bool reached(const TargetHits& row)const{return threshold(pellets)&&row.hits>=threshold(pellets);}
};
struct Cooldown {
    double counter=0,witch=0,boom=0;
    bool expired(double now)const{return now>=counter&&now>=witch&&now>=boom;}
};
// Counter Blast cooldown markers waiting for their shell. A target is cooling while its marker is pending; the
// caller casts a marker when that shell has no live pellet (finishedOnly) or
// unconditionally before the next player shell / on an epoch change.
template<class Target>
class CounterMarkQueue {
public:
    struct Entry {Target target{};std::uint32_t id=0;std::weak_ptr<ShellHits> shell;bool restored=false;};
    static constexpr std::size_t capacity=64;
    bool pending(std::uint32_t id)const{return std::any_of(entries.begin(),entries.end(),[id](const Entry& e){return e.id==id;});}
    bool add(Target target,std::uint32_t id,const std::shared_ptr<ShellHits>& shell){
        if(!id||pending(id)||entries.size()>=capacity)return false;
        entries.push_back({target,id,shell});return true;
    }
    // Co-save loading keeps only a resolved form ID, never a handle from the
    // previous session. The existing update flush resolves it on the game thread.
    bool restore(std::uint32_t id){
        if(!id||pending(id)||entries.size()>=capacity)return false;
        entries.push_back({{},id,{},true});return true;
    }
    std::vector<std::uint32_t> pendingIds()const{
        std::vector<std::uint32_t> ids;ids.reserve(entries.size());
        for(const auto& e:entries)ids.push_back(e.id);return ids;
    }
    // False means the game/caster/loaded actor is not ready. Keep the claim for
    // the next normal update rather than losing it or casting during save/load.
    template<class Cast> unsigned flushEntries(bool finishedOnly,Cast cast){
        unsigned count=0;
        std::erase_if(entries,[&](const Entry& e){
            if(finishedOnly&&!e.shell.expired())return false;
            if(!cast(e))return false;++count;return true;
        });return count;
    }
    template<class Cast> unsigned flush(bool finishedOnly,Cast cast){
        return flushEntries(finishedOnly,[&](const Entry& e){cast(e.target);return true;});
    }
    void clear(){entries.clear();}
    bool empty()const{return entries.empty();}
    std::size_t size()const{return entries.size();}
private:
    std::vector<Entry> entries;
};
// HSGP v1: quick(8), count(4), cooldown rows(28 each).
// v2 appends pending-count(4), resolved target IDs(4 each), at most one shell.
inline constexpr bool cooldownRecordLength(unsigned version,unsigned length,unsigned rows,unsigned pending=0){
    if(rows>256||pending>64)return false;
    if(version==1)return pending==0&&length==12+rows*28;
    return version==2&&length==16+rows*28+pending*4;
}
inline bool claim(double& due,double now,double duration){
    if(!std::isfinite(now)||now<0||now<due)return false;
    due=now+duration;return true;
}
}
