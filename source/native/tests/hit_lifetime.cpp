#include "../src/HitLifetime.h"
#include <cstdlib>
#include <iostream>
#include <memory>

namespace {
unsigned checks=0;
void require(bool value){++checks;if(!value){std::cerr<<"hit lifetime regression failed\n";std::exit(1);}}
struct Actor {unsigned id;unsigned* destroyed;Actor(unsigned i,unsigned* d):id(i),destroyed(d){}~Actor(){++*destroyed;}};
struct Handle {std::weak_ptr<Actor> actor;auto get()const{return actor.lock();}};
}

int main(){
    unsigned destroyed=0;
    // The engine handler relinquishes the external owner. Subsequent Haze
    // reads remain valid until the synchronous hook and its lease return.
    auto owner=std::make_shared<Actor>(7,&destroyed);destroyed=0;
    Actor* raw=owner.get();Handle handle{owner};
    {
        const auto lease=hazeHitLifetime::pinTarget(handle,raw,31);
        require(bool(lease)&&lease.current(31));
        auto engineCallback=[&]{owner.reset();};engineCallback();
        require(!handle.actor.expired()&&destroyed==0);
        require(lease.actor.get()==raw&&lease.actor->id==7);
        require(!lease.current(32));
        require(lease.actor->id==7); // session invalidation does not free retained memory
    }
    require(handle.actor.expired()&&destroyed==1);

    // An unresolved/recycled handle does not authorize actor-side Haze work.
    require(!hazeHitLifetime::pinTarget(handle,raw,31));
    auto first=std::make_shared<Actor>(9,&destroyed);
    auto recycled=std::make_shared<Actor>(9,&destroyed);
    Handle replacement{recycled};
    require(!hazeHitLifetime::pinTarget(replacement,first.get(),1));
    require(!hazeHitLifetime::pinTarget(replacement,static_cast<Actor*>(nullptr),1));
    require(hazeHitLifetime::pinTarget(replacement,recycled.get(),1).current(1));

    // Nested callbacks retain separate targets; ending one hit cannot release
    // the actor still needed by an enclosing or another same-target hit.
    auto outer=std::make_shared<Actor>(10,&destroyed);
    auto inner=std::make_shared<Actor>(11,&destroyed);
    Handle hOuter{outer},hInner{inner};
    const auto outerRaw=outer.get();
    {
        const auto a=hazeHitLifetime::pinTarget(hOuter,outer.get(),5);
        {
            const auto b=hazeHitLifetime::pinTarget(hInner,inner.get(),5);
            const auto same=hazeHitLifetime::pinTarget(hOuter,outer.get(),5);
            outer.reset();inner.reset();
            require(a.current(5)&&b.current(5)&&same.current(5));
            require(a.actor.get()==same.actor.get()&&a.actor.get()!=b.actor.get());
        }
        require(hInner.actor.expired());
        require(!hOuter.actor.expired()&&a.actor.get()==outerRaw);
        require(!a.current(6));
    }
    require(hOuter.actor.expired());
    // Callback erases the registry and starts a new session. The strong actor
    // survives until return, while no old-session follow-up is admitted.
    auto registry=std::make_shared<Actor>(12,&destroyed);Handle registered{registry};
    auto session=90u;unsigned followups=0;
    {
        const auto lease=hazeHitLifetime::pinTarget(registered,registry.get(),session);
        auto engineCallback=[&]{registry.reset();++session;};engineCallback();
        if(lease.current(session))++followups;
        require(followups==0&&!registered.actor.expired());
    }
    require(registered.actor.expired());
    // Session values are opaque: equality, not positivity, determines validity.
    const auto zero=hazeHitLifetime::pinTarget(replacement,recycled.get(),0);
    require(zero.current(0)&&!zero.current(1));
    std::cout<<checks<<" hit target ownership/session checks passed\n";
}
