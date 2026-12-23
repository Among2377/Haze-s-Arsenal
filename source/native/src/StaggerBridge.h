#pragma once
#include "BodyEffectPolicy.h"
#include <RE/Skyrim.h>

// reserved helper for a future native stagger modifier. Current
// Counter Blast already uses the engine's EP34 x1.5; do not scale it twice.
// - With a loaded Poise module, conservatively leave HitData.stagger alone.
//   Woo package version is 3.32; its DLL resource is 1.1.0.0, not a source
//   commit identifier. Public source uses EP34 (Mod Target Stagger), but the
//   installed SHA9255d90a was disassembled in: it recalculates
//   projectile stagger, applies Poise and zeros HitData.stagger. No supported
//   external shock-input API was verified. Cross-plugin hook order and EP34's
//   final pool effect still require gameplay checks, not a forced graph fallback.
// - Without one, the perk scales this hit's vanilla HitData.stagger once,
//   before the engine applies the hit (call from Haze's hit hook / perk code).
// Never forces an animation event or a stagger where the engine computed none
// unless the perk explicitly adds a flat amount.
namespace hazeEffects {
inline bool poiseOwnsStagger(){
 static const bool owned=GetModuleHandleW(L"ChocolatePoise.dll")!=nullptr||GetModuleHandleW(L"loki_POISE.dll")!=nullptr;
 return owned;
}
// Returns false (unchanged) when a poise mod owns stagger.
inline bool scaleVanillaStagger(RE::HitData& hit,float multiplier,float add=0.f){
 if(poiseOwnsStagger())return false;
 hit.stagger=scaledStagger(hit.stagger,multiplier,add);
 return true;
}
}
