#pragma once
#include <cstdint>

namespace haze::marksmanship {
struct ActorQuery {
    bool remoteFollowers=false,nearFollowers=false,countHostiles=false,nearHostiles=false;
    bool any() const {return remoteFollowers||nearFollowers||countHostiles||nearHostiles;}
    bool operator==(const ActorQuery&) const = default;
};
struct ActorScanWork {std::uint64_t visited=0,hostility=0,distance=0;};

// Shared by the engine adapter and deterministic actor-list tests. No actor
// pointers survive a scan: output handles are resolved again before use.
template<class Player,class Range,class Handles>
ActorScanWork scanHighActors(Player* player,const Range& handles,ActorQuery query,
    bool& hasFollower,unsigned& hostileCount,Handles& followers,Handles& nearHostiles){
    followers.clear();nearHostiles.clear();hasFollower=false;hostileCount=0;
    ActorScanWork work;
    if(!query.any())return work;
    const auto origin=player->GetPosition();
    constexpr float followerRadius=40*21.333333f,threatRadius=25*21.333333f; // Overwatch 40 ft
    for(auto handle:handles){
        ++work.visited;
        auto actor=handle.get();if(!actor||actor.get()==player||actor->IsDead())continue;
        float distanceSquared=-1;
        auto distance=[&]{
            if(distanceSquared<0){++work.distance;distanceSquared=origin.GetSquaredDistance(actor->GetPosition());}
            return distanceSquared;
        };
        if((query.remoteFollowers||query.nearFollowers)&&actor->IsPlayerTeammate()&&!actor->IsCommandedActor()){
            hasFollower=true;
            if(query.nearFollowers&&distance()<=followerRadius*followerRadius)followers.push_back(handle);
            if(!query.nearFollowers&&!query.countHostiles&&!query.nearHostiles)break;
        }
        if((query.countHostiles||query.nearHostiles)&&actor->IsInCombat()){
            // Threat only affects nearby actors; a count query still covers
            // all high-process hostile actors, preserving Showdown's scope.
            if(!query.countHostiles&&distance()>threatRadius*threatRadius)continue;
            ++work.hostility;
            if(actor->IsHostileToActor(player)){
                if(query.countHostiles)++hostileCount;
                if(query.nearHostiles&&distance()<=threatRadius*threatRadius)nearHostiles.push_back(handle);
            }
        }
    }
    return work;
}
}
