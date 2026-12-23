#pragma once
namespace ufg {
class ReloadKeyLatch {
    unsigned owned=0;
public:
    bool active()const{return owned!=0;}
    bool route(unsigned key,bool down,bool up,bool claim){
        if(down){if(key==owned)owned=0;if(claim)owned=key;}
        const bool consume=owned&&key==owned;
        if(consume&&up)owned=0;
        return consume;
    }
};
}
