#pragma once
#include <cstdint>
#include <algorithm>
#include <cmath>

namespace hazeSession {
// SKSE passes PostLoadGame's bool as the pointer VALUE, not a bool pointer.
// A failed load must never enable gameplay or start quest/UI tasks.
constexpr bool loadCompleted(bool postLoadGame, std::uintptr_t result) {
    return !postLoadGame || result == 1;
}
constexpr bool acceptsQueuedEvent(bool running, std::uint64_t captured, std::uint64_t current) {
    return running && captured == current;
}

// A startup intent belongs to one successful load/new-game boundary. It is
// consumed once; a merchant-only failure must not recreate this intent.
struct StartupRetry {
    enum class Poll { idle, waiting, attempt, expired };
    static constexpr unsigned maxAttempts=128;
    static constexpr double maxSeconds=120.0;
    std::uint64_t epoch=0;
    bool pending=false,newGame=false;
    unsigned attempts=0;
    double started=0,next=0;

    void request(std::uint64_t value,bool fresh,double now){
        epoch=value;newGame=fresh;attempts=0;started=next=now;
        pending=value!=0&&std::isfinite(now)&&now>=0;
    }
    void cancel(){pending=false;}
    Poll poll(std::uint64_t current,double now){
        if(!pending)return Poll::idle;
        if(epoch!=current){cancel();return Poll::idle;}
        if(!std::isfinite(now)||now<started)return Poll::waiting;
        if(now-started>=maxSeconds||attempts>=maxAttempts){cancel();return Poll::expired;}
        if(now<next)return Poll::waiting;
        ++attempts;
        next=now+(attempts==1?.25:attempts==2?.5:1.0);
        return Poll::attempt;
    }
    bool complete(std::uint64_t current){
        if(!pending||epoch!=current)return false;
        cancel();return true;
    }
    bool logAttempt()const{return attempts==1||attempts==4||attempts%16==0;}
};
}
