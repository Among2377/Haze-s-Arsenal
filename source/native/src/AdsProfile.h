#pragma once
#include <charconv>
#include <istream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <cmath>
#include <cstdint>

namespace hazeADS {
inline std::string_view trim(std::string_view value){
    auto start=value.find_first_not_of(" \t\r\n");
    if(start==value.npos)return {};
    return value.substr(start,value.find_last_not_of(" \t\r\n")-start+1);
}
// Local IDs survive load-order changes. The read-only INI is loaded once at
// DataLoaded; zoom and spread queries never scan files or the weapon catalog per frame.
struct ZoomProfiles {
    float fallback=1.25f;
    float spreadFallback=.7f;
    float baseSpreadFallback=.7f,maxSpreadFallback=.7f;
    bool hasBaseDefault=false,hasMaxDefault=false;
    float firstPersonFallback=.5f;   // [FirstPersonSpreadMultiplier] Default (no section: .5 = the old MCM fAdsSpread default)
    std::unordered_map<std::uint32_t,float> weapons;
    std::unordered_map<std::uint32_t,float> sniperHip;
    // Legacy map remains a per-weapon fallback for both new factors.
    std::unordered_map<std::uint32_t,float> aimedSpread,aimedBaseSpread,aimedMaxSpread;
    std::unordered_map<std::uint32_t,float> aimedFirstPerson;   // first-person ADS spread share (predicted aim point)
    float hipSpread(std::uint32_t local)const{
        auto found=sniperHip.find(local);return found==sniperHip.end()?1.5f:found->second;
    }
    float get(std::uint32_t local)const{
        auto found=weapons.find(local);return found==weapons.end()?fallback:found->second;
    }
    float spreadMultiplier(std::uint32_t local)const{
        auto found=aimedSpread.find(local);return found==aimedSpread.end()?spreadFallback:found->second;
    }
    float baseSpreadMultiplier(std::uint32_t local)const{
        auto found=aimedBaseSpread.find(local);
        if(found!=aimedBaseSpread.end())return found->second;
        found=aimedSpread.find(local);
        return found!=aimedSpread.end()?found->second:hasBaseDefault?baseSpreadFallback:spreadFallback;
    }
    float maxSpreadMultiplier(std::uint32_t local)const{
        auto found=aimedMaxSpread.find(local);
        if(found!=aimedMaxSpread.end())return found->second;
        found=aimedSpread.find(local);
        return found!=aimedSpread.end()?found->second:hasMaxDefault?maxSpreadFallback:spreadFallback;
    }
    float firstPersonSpread(std::uint32_t local)const{
        auto found=aimedFirstPerson.find(local);return found==aimedFirstPerson.end()?firstPersonFallback:found->second;
    }
    bool hasWeaponBaseSpread(std::uint32_t local)const{return aimedBaseSpread.contains(local)||aimedSpread.contains(local);}
    bool hasWeaponMaxSpread(std::uint32_t local)const{return aimedMaxSpread.contains(local)||aimedSpread.contains(local);}
    bool hasWeaponSpread(std::uint32_t local)const{
        return aimedSpread.contains(local);
    }
    template<class Allowed> unsigned load(std::istream& in,Allowed allowed){
        fallback=1.25f;spreadFallback=baseSpreadFallback=maxSpreadFallback=.7f;
        hasBaseDefault=hasMaxDefault=false;firstPersonFallback=.5f;aimedFirstPerson.clear();
        weapons.clear();sniperHip.clear();aimedSpread.clear();aimedBaseSpread.clear();aimedMaxSpread.clear();unsigned rejected=0;unsigned section=0;
        std::string line;
        while(std::getline(in,line)){
            auto text=trim(line);
            text=trim(text.substr(0,text.find_first_of(";#")));
            if(text.empty())continue;
            if(text.front()=='['){section=text=="[Zoom]"?1:text=="[SniperHipSpread]"?2:text=="[SpreadMultiplier]"?3:text=="[BaseSpreadMultiplier]"?4:text=="[MaxSpreadMultiplier]"?5:text=="[FirstPersonSpreadMultiplier]"?6:0;continue;}
            if(!section)continue;
            auto equal=text.find('=');if(equal==text.npos){++rejected;continue;}
            auto key=trim(text.substr(0,equal)),value=trim(text.substr(equal+1));
            if(key.empty()||value.empty()){++rejected;continue;}
            float factor=0;auto parsed=std::from_chars(value.data(),value.data()+value.size(),factor);
            if(parsed.ec!=std::errc{}||parsed.ptr!=value.data()+value.size()||!std::isfinite(factor)||factor<(section==1?1.f:0.f)||factor>(section==1?20.f:section==2?10.f:1.f)){++rejected;continue;}
            if(key=="Default"&&section==1){fallback=factor;continue;}
            if(key=="Default"&&section==3){spreadFallback=factor;continue;}
            if(key=="Default"&&section==4){baseSpreadFallback=factor;hasBaseDefault=true;continue;}
            if(key=="Default"&&section==5){maxSpreadFallback=factor;hasMaxDefault=true;continue;}
            if(key=="Default"&&section==6){firstPersonFallback=factor;continue;}
            int base=10;if(key.starts_with("0x")||key.starts_with("0X")){key.remove_prefix(2);base=16;}
            std::uint32_t local=0;auto id=std::from_chars(key.data(),key.data()+key.size(),local,base);
            if(id.ec!=std::errc{}||id.ptr!=key.data()+key.size()||!local||!allowed(local)){++rejected;continue;}
            (section==1?weapons:section==2?sniperHip:section==3?aimedSpread:section==4?aimedBaseSpread:section==5?aimedMaxSpread:aimedFirstPerson)[local]=factor;
        }
        return rejected;
    }
};
inline ZoomProfiles profiles;
}
