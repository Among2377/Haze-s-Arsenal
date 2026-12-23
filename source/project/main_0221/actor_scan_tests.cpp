#include "../../marksmanship/src/ActorScan.h"
#include <vector>
#include <memory>
#include <random>
#include <cmath>
#include <cstdlib>
#include <iostream>
using namespace haze::marksmanship;
struct Position {
    float x=0,y=0,z=0;
    float GetSquaredDistance(Position p) const {return (x-p.x)*(x-p.x)+(y-p.y)*(y-p.y)+(z-p.z)*(z-p.z);}
};
struct Actor {
    bool dead=false,teammate=false,summon=false,combat=false,hostile=false;
    Position pos;
    bool IsDead()const{return dead;}
    bool IsPlayerTeammate()const{return teammate;}
    bool IsCommandedActor()const{return summon;}
    bool IsInCombat()const{return combat;}
    bool IsHostileToActor(Actor*)const{return hostile;}
    Position GetPosition()const{return pos;}
};
struct Handle {std::shared_ptr<Actor> actor;auto get()const{return actor;}bool operator==(const Handle&)const=default;};
unsigned checks=0;
void check(bool b){++checks;if(!b){std::cerr<<"Actor scan check failed: "<<checks<<'\n';std::exit(1);}}
int main(){
    Actor player;std::mt19937 rng(982);
    for(int scene=0;scene<100;++scene){
        std::vector<Handle> handles{{}};
        for(int i=0;i<100;++i){auto a=std::make_shared<Actor>();
            a->dead=rng()%9==0;a->teammate=rng()%8==0;a->summon=rng()%5==0;
            a->combat=rng()%2;a->hostile=rng()%3;
            a->pos={float(rng()%2000)-1000,float(rng()%2000)-1000,float(rng()%400)-200};handles.push_back({a});}
        bool expectedFollower=false;unsigned expectedCount=0;std::vector<Handle> expectedNear,expectedThreat;
        for(auto h:handles)if(auto a=h.get();a&&!a->IsDead()){
            auto dist=std::sqrt(player.pos.GetSquaredDistance(a->pos));
            if(a->teammate&&!a->summon){expectedFollower=true;if(dist<=40*21.333333f)expectedNear.push_back(h);} // Overwatch 40 ft
            if(a->combat&&a->hostile){++expectedCount;if(dist<=25*21.333333f)expectedThreat.push_back(h);}
        }
        for(int mask=0;mask<16;++mask){
            ActorQuery q{bool(mask&1),bool(mask&2),bool(mask&4),bool(mask&8)};
            bool follower=false;unsigned count=0;std::vector<Handle> near,threat;
            auto work=scanHighActors(&player,handles,q,follower,count,near,threat);
            check(follower==((q.remoteFollowers||q.nearFollowers)&&expectedFollower));
            check(count==(q.countHostiles?expectedCount:0));
            check(near==(q.nearFollowers?expectedNear:std::vector<Handle>{}));
            check(threat==(q.nearHostiles?expectedThreat:std::vector<Handle>{}));
            if(!q.countHostiles&&!q.nearHostiles)check(work.hostility==0);
            if(!q.nearFollowers&&!q.nearHostiles)check(work.distance==0);
        }
    }
    // Many enemies + one actual teammate: existence-only AR/sniper scan must
    // perform no range/hostility queries, and stop as soon as it finds one.
    std::vector<Handle> crowd(101);for(auto& h:crowd){h.actor=std::make_shared<Actor>();h.actor->combat=h.actor->hostile=true;}
    crowd[0].actor->teammate=true;bool follower=false;unsigned count=0;std::vector<Handle> a,b;
    auto work=scanHighActors(&player,crowd,{true,false,false,false},follower,count,a,b);
    check(follower&&work.visited==1&&work.hostility==0&&work.distance==0);
    crowd[0].actor->summon=true;
    work=scanHighActors(&player,crowd,{true,false,false,false},follower,count,a,b);
    check(!follower&&work.visited==101&&work.hostility==0&&work.distance==0);
    std::cout<<"PASS: "<<checks<<" actor query equivalence/work checks across 100 scenes; not a game FPS benchmark\n";
}
