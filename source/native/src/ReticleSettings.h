#pragma once
#include "AdsPolicy.h"
#include "AdsProfile.h"
#include <istream>
namespace hazeADS {
// MCM Helper commits settings before dispatching its Papyrus change callback.
// Read only at load/menu close/settings delivery, never on a gameplay frame.
// Invalid/missing fields preserve the current value; defaults then user file.
inline unsigned readReticles(std::istream& in,Reticles& out){
    constexpr std::array<std::string_view,6> names{"Assault","SMG","Pistol","DMR","Sniper","Shotgun"};
    std::string line,section;unsigned accepted=0;
    while(std::getline(in,line)){
        auto text=trim(line);if(text.starts_with("\xEF\xBB\xBF"))text.remove_prefix(3);
        text=trim(text.substr(0,text.find_first_of(";#")));
        if(text.empty())continue;
        if(text.front()=='['){section=std::string(text);continue;}
        const auto eq=text.find('=');if(eq==text.npos)continue;
        const auto key=trim(text.substr(0,eq)),raw=trim(text.substr(eq+1));
        float value=0;auto parsed=std::from_chars(raw.data(),raw.data()+raw.size(),value);
        if(parsed.ec!=std::errc{}||parsed.ptr!=raw.data()+raw.size()||!std::isfinite(value))continue;
        if(section=="[Crosshair]"||section=="[ADSCrosshair]"){
            auto& r=section=="[Crosshair]"?out.hip:out.aim;
            if(key=="iStyle"&&value>=0&&value<=float(hazeReticleStyle::maximum)&&std::floor(value)==value){r.style=unsigned(value);++accepted;}
            if(key=="fScale"&&value>=.5f&&value<=10){r.scale=value;++accepted;}
            if(key=="iColor"&&value>=0&&value<=4&&std::floor(value)==value){r.color=unsigned(value);++accepted;}
            if(section=="[Crosshair]"){
                if(key=="bDynamicSpread"&&(value==0.f||value==1.f)){out.dynamicSpread=value!=0.f;++accepted;}
                if(key=="fBaseGap"&&value>=0.f&&value<=30.f){out.baseGap=value;++accepted;}
                if(key=="fSpreadDisplayScale"&&value>=.5f&&value<=2.f){out.spreadDisplayScale=value;++accepted;}
            }
        }else if(section=="[ClassCrosshair]")for(unsigned i=0;i<names.size();++i){
            for(bool aim:{false,true}){
                const std::string prefix=aim?"ADS":"Hip";
                if(key=="i"+prefix+std::string(names[i])&&value>=0&&value<=float(hazeReticleStyle::maximum)+1&&std::floor(value)==value){
                    (aim?out.aimStyles:out.hipStyles)[i]=int(value)-1;++accepted;
                }
                if(key=="f"+prefix+"Scale"+std::string(names[i])&&(value==0||(value>=.5f&&value<=10))){
                    (aim?out.aimScales:out.hipScales)[i]=value;++accepted;
                }
            }
        }
    }
    return accepted;
}
// Only Haze's idle ready pose may be interrupted before forwarding Sprint.
// Actual firing/reload/cycle/bash and unrelated actor states retain ownership.
constexpr bool sprintMayReleasePose(bool owned,bool safe,bool busy,unsigned attack){
    return owned&&safe&&!busy&&(attack==8||attack==9||attack==10);
}
constexpr bool suppressNativeZoom(bool player,unsigned camera,std::uint32_t context,std::uint32_t equipped){
    return player&&(camera==0||camera==9)&&context!=0&&context==equipped;
}
}
