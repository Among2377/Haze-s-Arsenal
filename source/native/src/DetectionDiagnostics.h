#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
// Read-only, requested via B or MCM diagnostics. No added update loop or AI override.
namespace detectionDiagnostics {
inline const char* label(RE::SOUND_LEVEL level) {
    switch(level) {
    case RE::SOUND_LEVEL::kSilent:return "Silent";
    case RE::SOUND_LEVEL::kNormal:return "Normal";
    case RE::SOUND_LEVEL::kLoud:return "Loud";
    case RE::SOUND_LEVEL::kVeryLoud:return "Very Loud";
    default:return "Other";
    }
}
inline void report(RE::TESObjectWEAP* weapon,RE::TESAmmo* ammo) {
    if(!weapon)return;
    auto level=weapon->soundLevel.get();
    HAZE_DIAG_INFO("Detection profile gun={:08X} name={} weaponSoundLevel={} ({})",weapon->GetFormID(),weapon->GetName(),static_cast<int>(level),label(level));
    auto projectile=ammo?ammo->data.projectile:nullptr;
    if(projectile)HAZE_DIAG_INFO("Projectile profile ammo={:08X} projectile={:08X} speed={:.3f} gravity={:.6f} range={:.3f} hitscan={} projectileSoundLevel={}",ammo->GetFormID(),projectile->GetFormID(),projectile->data.speed,projectile->data.gravity,projectile->data.range,projectile->data.flags.any(RE::BGSProjectileData::BGSProjectileFlags::kHitScan),label(projectile->soundLevel));
    // This event can represent another action or an impact; it is not proof of a gunshot's detection result.
    auto p=RE::PlayerCharacter::GetSingleton();
    auto process=p?p->GetActorRuntimeData().currentProcess:nullptr;
    auto event=process&&process->high?process->high->actorsGeneratedDetectionEvent:nullptr;
    if(event)HAZE_DIAG_INFO("Detection snapshot actionValue={} (may include other actions or impacts)",event->actionValue);
    else HAZE_DIAG_INFO("Detection snapshot no active actor event (not proof of inaudibility)");
}
}
