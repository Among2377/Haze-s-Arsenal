#pragma once
#include <algorithm>
namespace ufg {
// Called by the existing HUD/update path, never a new polling script.
struct HudActivity {
    float remaining=0;
    void clear(){remaining=0;}
    bool advance(float dt,bool active){
        if(active)remaining=2.f;
        else remaining=std::max(0.f,remaining-std::clamp(dt,0.f,.1f));
        return remaining>0;
    }
};
inline bool showGunHud(int mode,bool drawn,bool combat,bool recent){
    if(mode==1)return true; // caller guarantees a living player with a Haze gun
    if(mode==2)return drawn&&(combat||recent);
    return drawn;
}
inline const char* ammoMaterialLabel(bool silver){
    // UTF-8: 은탄 / 일반탄. Independent of the ammo's localized FULL name.
    return silver?"\xEC\x9D\x80\xED\x83\x84":"\xEC\x9D\xBC\xEB\xB0\x98\xED\x83\x84";
}
}
