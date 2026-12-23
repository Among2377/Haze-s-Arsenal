#pragma once
#include <cstdint>
namespace hazeMinigunAudio {
enum class Cue { none, start, stop, cancel };
struct Context {
    std::uint64_t session=0,instance=0;
    std::uint32_t weapon=0;
    bool operator==(const Context&) const = default;
};
// Presentation only: no shot authorization, cadence, inventory or save state.
struct Burst {
    Context owner{};
    std::uint64_t seen=0;
    bool running=false;
    Cue update(Context current,std::uint64_t confirmed,bool allowed,bool continuing,Context receipt){
        const bool fresh=confirmed!=seen;
        if(!allowed||!current.weapon){
            const bool owned=owner.weapon!=0;
            owner={};seen=confirmed;running=false;
            return owned?Cue::cancel:Cue::none;
        }
        const bool changed=owner!=current;
        if(changed){owner=current;running=false;}
        seen=confirmed;
        if(fresh&&receipt==current&&!running){running=true;return Cue::start;}
        if(changed)return Cue::cancel;
        if(running&&!continuing){running=false;return Cue::stop;}
        return Cue::none;
    }
};
}
