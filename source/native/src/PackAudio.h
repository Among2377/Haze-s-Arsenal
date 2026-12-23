#pragma once
#include "GunPackPolicy.h"
#include <SKSE/SKSE.h>
#include <string>
#include <unordered_map>
#include <vector>
// the game side of pack sounds (SOUND fire / silent / common, CUE).
//  - resolve: a pack SoundRef -> its SNDR, looked up once (main thread); a missing plugin / form or a form that is not a
//    sound descriptor resolves to nullptr, logged once - the caller then keeps the Haze behaviour of that sound
//  - play: a one-shot cue on its own handle following the player (like the Haze action sounds), so it never cuts the
//    reload / cycle sound. Volume: the SNDR's own category - a pack SNDR on a Haze effects category (Haze_Arsenal.esp
//    0x3710-0x3712, like the Haze sound of the same kind) follows the Haze effects slider.
namespace hazePackAudio {
inline std::unordered_map<std::string, RE::BGSSoundDescriptorForm*> cache;
inline unsigned missingLogs = 0;
inline RE::BGSSoundDescriptorForm* resolve(const hazePack::SoundRef& s) {
    if (s.plugin.empty() || !s.local) return nullptr;
    const std::string key = hazePack::textureKey(s.plugin) + "|" + std::to_string(s.local);
    if (const auto it = cache.find(key); it != cache.end()) return it->second;
    RE::BGSSoundDescriptorForm* d = nullptr;
    if (auto data = RE::TESDataHandler::GetSingleton()) d = data->LookupForm<RE::BGSSoundDescriptorForm>(s.local, s.plugin);
    if (!d && missingLogs++ < 16) SKSE::log::warn("Pack sound {} {:06X} not found (not a SNDR or plugin missing) - the Haze sound stays", s.plugin, s.local);
    cache.emplace(key, d); return d;
}
// Both descriptors of a pair, or neither (half a pair would mix the pack and the old sound).
inline bool resolve(const hazePack::SoundPair& p, RE::BGSSoundDescriptorForm*& twoD, RE::BGSSoundDescriptorForm*& threeD) {
    twoD = resolve(p.twoD); threeD = resolve(p.threeD);
    if (twoD && threeD) return true;
    twoD = threeD = nullptr; return false;
}
// the handles CUE lines started (newest 32), for CUESTOP.
struct Playing { RE::BGSSoundDescriptorForm* descriptor = nullptr; RE::BSSoundHandle handle; };
inline std::vector<Playing> playing;
inline bool start(RE::PlayerCharacter* p, RE::BGSSoundDescriptorForm* descriptor, RE::BSSoundHandle& cue) {
    auto audio = RE::BSAudioManager::GetSingleton();
    if (!p || !descriptor || !audio) return false;
    if (!audio->GetSoundHandle(cue, descriptor->soundDescriptor)) return false;
    cue.SetPosition(p->GetPosition()); cue.SetObjectToFollow(p->Get3D()); return cue.Play();
}
inline bool play(RE::PlayerCharacter* p, RE::BGSSoundDescriptorForm* descriptor, bool track = false) {
    RE::BSSoundHandle cue; const bool ok = start(p, descriptor, cue);
    if (ok && track) { std::erase_if(playing, [](const Playing& x) { return !x.handle.IsValid(); });
        if (playing.size() >= 32) playing.erase(playing.begin()); playing.push_back({descriptor, cue}); }
    return ok;
}
// CUESTOP - stops every tracked handle of that sound; returns how many.
inline unsigned stop(RE::BGSSoundDescriptorForm* descriptor) {
    unsigned n = 0; if (!descriptor) return 0;
    std::erase_if(playing, [&](Playing& x) { if (x.descriptor != descriptor) return false; x.handle.Stop(); ++n; return true; });
    return n;
}
inline void stopAll() { for (auto& x : playing) x.handle.Stop(); playing.clear(); }
}
