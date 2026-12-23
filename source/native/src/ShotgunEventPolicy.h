#pragma once
#include "ShotgunPolicy.h"
#include <charconv>
#include <string_view>

namespace hazeShotgun {
enum class EventKind { StartDone, Insert, ShellDone, PumpDone };
struct ClipEvent {EventKind kind;View view;unsigned cycle=0;};
inline std::optional<ClipEvent> parseEvent(std::string_view tag) noexcept {
    EventKind kind;std::string_view rest;
    if(tag.starts_with("hazeshellstartend_")){kind=EventKind::StartDone;rest=tag.substr(18);}
    else if(tag.starts_with("hazepumpdone_")){kind=EventKind::PumpDone;rest=tag.substr(13);}
    else if(tag.starts_with("hazeshellinsert_")){kind=EventKind::Insert;rest=tag.substr(16);}
    else if(tag.starts_with("hazeshellend_")){kind=EventKind::ShellDone;rest=tag.substr(13);}
    else return {};
    if(rest.size()<2)return {};
    View view;
    if(rest.substr(0,2)=="fp")view=View::FirstPerson;
    else if(rest.substr(0,2)=="tp")view=View::ThirdPerson;
    else return {};
    rest.remove_prefix(2);
    if(kind==EventKind::StartDone||kind==EventKind::PumpDone){
        if(!rest.empty())return {};return ClipEvent{kind,view,0};
    }
    if(rest.empty()||rest.front()!='_')return {};rest.remove_prefix(1);
    unsigned cycle=0;auto parsed=std::from_chars(rest.data(),rest.data()+rest.size(),cycle);
    if(parsed.ec!=std::errc{}||parsed.ptr!=rest.data()+rest.size()||cycle<1||cycle>7)return {};
    return ClipEvent{kind,view,cycle};
}
inline double eventTime(ClipEvent e) noexcept {
    switch(e.kind){
    case EventKind::StartDone:return e.view==View::FirstPerson?.332333:.899;
    case EventKind::Insert:return e.view==View::FirstPerson?.333333:.2;
    case EventKind::ShellDone:return .499;
    case EventKind::PumpDone:return .699;
    }
    return 0;
}
inline bool matchesPhase(ClipEvent e,View current,bool preparing,bool pumping,
                         std::uint64_t cycle) noexcept {
    if(e.view!=current)return false;
    if(e.kind==EventKind::StartDone)return preparing&&!pumping;
    if(e.kind==EventKind::PumpDone)return pumping&&!preparing;
    return !preparing&&!pumping&&cycle!=0&&e.cycle==cycle;
}
inline bool currentEvent(ClipEvent e,View current,bool preparing,bool pumping,
                         std::uint64_t cycle,double elapsed) noexcept {
    return matchesPhase(e,current,preparing,pumping,cycle)&&std::isfinite(elapsed)&&
        elapsed>=0&&elapsed>=eventTime(e)-.04;
}
}
