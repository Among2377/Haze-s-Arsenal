#pragma once
#include <array>
#include <cstdint>
#include <limits>
namespace haze::marksmanship {
// One slot per perk, no task/string allocation on projectile callbacks.
// Repeated procs are counted, not queued as hundreds of engine messages.
struct ProcNotices {
    struct Entry {unsigned id=0,count=0;std::uint64_t order=0;};
    std::array<Entry,192> pending{};
    std::uint64_t serial=0;
    double due=0;
    unsigned size=0;
    void add(unsigned id){
        if(!id||id>=pending.size())return;
        auto& e=pending[id];
        if(!e.count){e.id=id;e.order=++serial;++size;}
        if(e.count<std::numeric_limits<unsigned>::max())++e.count;
    }
    std::array<Entry,3> take(double now){
        std::array<Entry,3> out{};
        if(!size||now<due)return out;
        for(auto& row:out){
            Entry* oldest=nullptr;
            for(auto& e:pending)if(e.count&&(!oldest||e.order<oldest->order))oldest=&e;
            if(!oldest)break;
            row=*oldest;*oldest={};--size;
        }
        due=now+1.5;return out;
    }
};
}
