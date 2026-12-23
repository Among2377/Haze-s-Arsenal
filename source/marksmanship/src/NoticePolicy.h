#pragma once
#include "../../shared/HazeText.h"
#include <format>
#include <string>
#include <string_view>

namespace haze::marksmanship {
// MCM values: both=0, center=1, engine notification=2, disabled=3.
struct NoticeChannels {bool center,engine;};
constexpr int validNoticeMode(int mode){return mode>=0&&mode<=3?mode:0;}
constexpr NoticeChannels noticeChannels(int mode){
    switch(validNoticeMode(mode)){
    case 1:return {true,false};
    case 2:return {false,true};
    case 3:return {false,false};
    default:return {true,true};
    }
}
// Desperado is an active-only center row. An engine toast has its own lifetime
// and cannot be withdrawn when the last bullet is consumed, so never queue it.
constexpr bool engineProcNotice(unsigned id,NoticeChannels channels){return id!=112&&channels.engine;}
inline std::string procNoticeText(std::string_view label,unsigned events,unsigned stacks=0,unsigned cap=0,bool /* legacy multiline */=false){
    if(!events||(cap&&!stacks))return {}; // Never announce an expired stack.
    if(cap)return HZF("{} ({}/{}중첩)",label,stacks,cap);
    return events>1?HZF("{} ({}회)",label,events):std::string(label);
}
}
