#pragma once
#include <array>
#include <string>
#include <algorithm>
#include <cstdint>
#include <cmath>
#include "PowerPolicy.h"
namespace haze::marksmanship {
// Notices shown while the effect is active. adds Stand Steady (15),
// Desperado (112) and Double Tap (142), per the user's draw.io.
// 191 = the core bipod brace (no perk uses 191).
constexpr unsigned bipodNotice=191;
constexpr bool persistentProc(unsigned id){
    switch(id){case 15:case 74:case 77:case 86:case 91:case 101:case 103:case 106:case 110:case 112:case 142:case 164:case 184:case bipodNotice:return true;default:return false;}
}
struct NoticeState {bool active=false;unsigned stacks=0,cap=0;};
class CenterNotices {
public:
    struct Entry {unsigned id=0;std::uint64_t order=0;bool persistent=false,brief=false;double until=0;std::string text;};
    // (1.0; MCM bNoticePersistent off): a lasting-effect row shows 2.5 s when it starts and stays
    // registered (hidden) while the effect lasts; it shows again only after the effect ended. Off = as before.
    bool brief=false;
private:
    std::array<Entry,192> entries{};std::uint64_t serial=0;
public:
    void clear(){for(auto& e:entries)e={};serial=0;}
    void clearTemporary(){for(auto& e:entries)if(!e.persistent)e={};}
    void add(unsigned id,bool persistent,double now,std::string text={}){
        if(!id||id>=entries.size()||!std::isfinite(now))return;
        auto& e=entries[id];
        if(persistent&&brief){
            if(e.order&&e.persistent){if(!e.brief){e.brief=true;e.until=now+2.5;}if(!text.empty())e.text=std::move(text);return;}   // no refresh
            e={};e.order=++serial;e.id=id;e.persistent=true;e.brief=true;e.until=now+2.5;e.text=std::move(text);return;
        }
        if(!e.order||(!e.persistent&&now>=e.until))e.order=++serial;
        e.id=id;e.persistent=persistent;e.brief=false;e.until=now+2.5;e.text=std::move(text);
    }
    template<class Resolve,class Format> std::string render(double now,Resolve resolve,Format format){
        std::array<Entry*,192> ordered{};unsigned size=0;
        for(auto& e:entries)if(e.order){
            if(e.persistent){auto state=resolve(e.id);if(!state.active){e={};continue;}e.text=format(e.id,state,e.text);if(brief&&e.brief&&now>=e.until)continue;}   // S8: only in the 2.5 s mode
            else if(now>=e.until){e={};continue;}
            ordered[size++]=&e;
        }
        std::sort(ordered.begin(),ordered.begin()+size,[](auto a,auto b){return a->order<b->order;});
        std::string out;for(unsigned i=0;i<size;++i){if(!out.empty())out+='\n';out+=ordered[i]->text;}return out;
    }
};
// A presentation-only tail. The actual power, ammo and slow time end immediately.
struct PowerVisualTail {
    Power power=Power::none;double until=0;
    void clear(){power=Power::none;until=0;}
    void ended(PowerEnd e,double now){
        if(e.reason==PowerEndReason::shot&&(e.power==Power::deadEye||e.power==Power::curtainCall)){power=e.power;until=now+.3;}
        else clear();
    }
    Power visible(double now)const{return std::isfinite(now)&&now<until?power:Power::none;}
};
}
