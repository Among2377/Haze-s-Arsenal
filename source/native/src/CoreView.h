#pragma once
#include "CoreViewPolicy.h"
#include "WeaponRegistry.h"
#include <SKSE/SKSE.h>
#include <filesystem>
#include <fstream>
#include <iterator>
// HazeCoreView.txt at data load (main thread, frozen afterwards), by core gun form.
namespace hazeCoreView {
inline constexpr const char* path = "Data/SKSE/Plugins/HazeArsenal/HazeCoreView.txt";
inline Table table;
inline void load() {
    table = {}; std::ifstream in(path, std::ios::binary); if (!in) { SKSE::log::info("HazeCoreView.txt: absent (core guns keep the barrel aim line)"); return; }
    table = parse(std::string(std::istreambuf_iterator<char>(in), {}));
    SKSE::log::info("HazeCoreView.txt: guns={} slides={} rejected={}", table.guns.size(), table.slides.size(), table.rejected);
    if (table.rejected) SKSE::log::warn("HazeCoreView.txt: first rejected {}", table.firstError);
}
inline bool present() { return !table.guns.empty(); }
// The data of a core gun that shows its own model; nullptr for a pack gun, a replaced core gun or a gun without data.
inline const Gun* of(const RE::TESForm* weapon) {
    if (!weapon || table.guns.empty()) return nullptr; const auto s = hazeRegistry::slotOf(weapon);
    if (!s || *s >= hazeRegistry::originals || hazePacks::replacedSlot(*s) || hazeRegistry::originalForms[*s] != weapon) return nullptr;
    return table.find(weapon->GetLocalFormID());
}
}
