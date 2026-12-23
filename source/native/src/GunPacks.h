#pragma once
#include "GunPackPolicy.h"
#include "RegistryPolicy.h"
#include "ShotgunCatalog.h"
#include <algorithm>
#include <cwctype>
#include <deque>
#include <filesystem>
#include <fstream>
#include <optional>
#include <SKSE/SKSE.h>

// P1: gun pack definitions (GunPackPolicy.h) at data load, and the per-slot rows of the registered pack
// guns. A pack gun takes an extra registry slot (hazeRegistry::build, WeaponRegistry.h) whose profile is its base row;
// profileRow() returns the pack row below instead, so capacity, fire mode (lever = bolt), rate, reload/cycle timing,
// ammo class and name are the pack's own while the systems keyed by the base's local id keep the base's behaviour.
// Read once at kDataLoaded on the main thread, frozen afterwards (no lock needed for reads).
namespace hazePacks {
inline constexpr const char* folder = "Data/SKSE/Plugins/HazeArsenal/Guns";
inline std::vector<hazePack::Gun> defined;
inline std::array<int, hazeRegistry::extraCapacity> gunOf{};
inline std::array<Variant, hazeRegistry::extraCapacity> rows{};
inline std::array<hazeGun::Traits, hazeRegistry::extraCapacity> traitRows{};
inline std::array<hazeChamber::Traits, hazeRegistry::extraCapacity> chamberRows{};   // P3
inline std::deque<std::string> text;   // stable storage for the rows' name / owner pointers
inline unsigned files = 0, filesRejected = 0, recordsRejected = 0, recordsIgnored = 0, registered = 0, refused = 0;
inline bool hasExt = false;   // P5b: some registered pack gun uses MODSTYLE (the weapon visual pass must run)
// REPLACE - per core slot, the pack entry describing its new model (-1 = the core model).
inline std::array<int, hazeRegistry::originals> replaceOf{};
// The replaced gun's reload / action rules (they follow the pack): core traits + the pack's TIME postures,
// and with CHAMBER the pack's chamber / clip rules (else the core gun's).
inline std::array<hazeGun::Traits, hazeRegistry::originals> replaceTraits{};
inline std::array<Variant, hazeRegistry::originals> replaceRows{};   // a REPLACE slot's row with its BASE fields
inline std::array<bool, hazeRegistry::originals> replaceHasRow{};
inline std::array<hazeChamber::Traits, hazeRegistry::originals> replaceChamber{};
inline std::array<bool, hazeRegistry::originals> replaceHasChamber{};
inline unsigned replaced = 0, replaceRefused = 0, replaceConflicts = 0;
// some pack gun is registered or a REPLACE adopted - the pack-only MCM options act only then.
inline bool present() { return registered + replaced > 0; }
inline unsigned replaceWarnings = 0; inline bool replaceWarned = false;   // a loaded pack not adopted / ambiguous

inline void load(const char* dir = folder) {
    defined.clear(); text.clear(); gunOf.fill(-1); files = filesRejected = recordsRejected = recordsIgnored = registered = refused = 0; hasExt = false;
    replaceOf.fill(-1); replaced = replaceRefused = replaceConflicts = replaceWarnings = 0; replaceHasRow.fill(false);
    std::error_code ec; std::vector<std::filesystem::path> paths;
    if (!std::filesystem::is_directory(dir, ec)) { SKSE::log::info("Gun packs: no {} (no packs installed)", dir); return; }
    for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
        if (!e.is_regular_file(ec)) continue;
        // wide compare - path::string() throws on a name the code page cannot write
        auto ext = e.path().extension().wstring(); std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
        if (ext == L".txt") paths.push_back(e.path());
    }
    std::sort(paths.begin(), paths.end());   // a fixed order: the same file defines a form first on every load
    for (const auto& p : paths) {
        std::ifstream in(p, std::ios::binary); if (!in) continue;
        ++files; const auto u8 = p.filename().u8string(); const std::string name(u8.begin(), u8.end());
        auto r = hazePack::parse(in, name, defined);
        recordsRejected += r.rejected; recordsIgnored += r.ignored;
        static unsigned logged = 0;   // the log stops after 200 rejected lines
        for (const auto& e : r.errors) { if (logged < 200) SKSE::log::warn("Gun pack rejected: {}", e); else if (logged == 200) SKSE::log::warn("Gun pack rejected: further lines not logged"); ++logged; }
        if (r.guns.size() > 64) { SKSE::log::warn("Gun pack '{}' ({}): {} guns - only the first 64 are used", r.pack, name, r.guns.size()); r.guns.resize(64); }
        if (r.fileRejected) { ++filesRejected; continue; }
        SKSE::log::info("Gun pack '{}' ({}): guns={} rejected={} unknownRecordsIgnored={}", r.pack, name, r.guns.size(), r.rejected, r.ignored);
        const auto written = std::filesystem::last_write_time(p, ec).time_since_epoch().count();   // newest REPLACE file
        for (auto& g : r.guns) { g.fileTime = static_cast<long long>(written); defined.push_back(std::move(g)); }
    }
    {   // MODSLOT kits of another plugin of the same pack (all files read)
        std::vector<std::string> errors; recordsRejected += hazePack::settleKits(defined, errors);
        for (const auto& e : errors) SKSE::log::warn("Gun pack rejected: {}", e);
    }
    // REPLACE entries of one gun are resolved by the registry (loaded resource + winning record).
}
// Called by hazeRegistry::build for a pack gun that got extra slot k; base values are the current (table-applied) rows.
inline void bind(std::size_t k, std::size_t gun) {
    const auto& g = defined[gun]; gunOf[k] = static_cast<int>(gun);
    const char* name = text.emplace_back(g.name).c_str(); const char* owner = text.emplace_back(g.plugin).c_str();
    rows[k] = hazePack::row(variants[g.baseRow], g, name, owner);
    traitRows[k] = hazePack::traits(hazeGun::traits[g.baseRow], g);
    chamberRows[k] = hazePack::chamberTraits(g);
    hasExt |= g.ext.has_value();
}
// core slot `slot` takes the model data of pack entry `gun` (REPLACE). Its row / traits stay the core's.
inline void bindReplace(std::size_t slot, std::size_t gun) {
    const auto& g = defined[gun]; replaceOf[slot] = static_cast<int>(gun); hasExt |= g.ext.has_value();
    replaceTraits[slot] = hazePack::traits(hazeGun::traits[slot], g);
    replaceHasRow[slot] = g.baseSet != 0; if (g.baseSet) replaceRows[slot] = hazePack::replaceRow(variants[slot], g);
    if (g.baseSet & (1u << hazePack::baseNameField)) replaceRows[slot].name = text.emplace_back(g.name).c_str();   // stable text
    replaceHasChamber[slot] = g.chamber.has_value(); if (g.chamber) replaceChamber[slot] = hazePack::chamberTraits(g);
}
inline const hazePack::Gun* gunOfSlot(std::size_t slot) {
    if (slot < hazeRegistry::originals || slot >= hazeRegistry::slots) return nullptr;
    const auto i = gunOf[slot - hazeRegistry::originals]; return i < 0 ? nullptr : &defined[static_cast<std::size_t>(i)];
}
inline bool isPack(std::size_t slot) { return gunOfSlot(slot) != nullptr; }
// a core slot whose model a pack replaced (REPLACE); the entry for its model data, else nullptr.
inline const hazePack::Gun* replaceOfSlot(std::size_t slot) {
    if (slot >= hazeRegistry::originals) return nullptr;
    const auto i = replaceOf[slot]; return i < 0 ? nullptr : &defined[static_cast<std::size_t>(i)];
}
inline bool replacedSlot(std::size_t slot) { return replaceOfSlot(slot) != nullptr; }
// The pack entry describing the model of this slot (pose, muzzle, magazine, FO4 looks): a pack gun's own, a replaced core
// gun's REPLACE entry, else nullptr (core model). Gameplay rows stay gunOfSlot (pack guns only).
inline const hazePack::Gun* modelOf(std::size_t slot) { if (const auto* g = gunOfSlot(slot)) return g; return replaceOfSlot(slot); }
inline const Variant* row(std::size_t slot) {
    if (isPack(slot)) return &rows[slot - hazeRegistry::originals];
    return slot < hazeRegistry::originals && replaceHasRow[slot] && replacedSlot(slot) ? &replaceRows[slot] : nullptr;   // REPLACE + BASE
}
// R10: the slot's shotgun table - the pack's SHOTGUN line (pack gun or REPLACE), else the core table of the
// profile id. Frozen pack storage (static lifetime after data load): safe for in-flight shells.
inline const hazeShotgun::ShotgunSpec* shotgunOf(std::size_t slot, unsigned profileId) {
    if (const auto* g = modelOf(slot); g && g->shotgun) return &*g->shotgun;
    return hazeShotgun::specification(profileId);
}
inline bool replacedSlot(std::size_t slot);
inline const hazeGun::Traits* traitsOf(std::size_t slot) {
    if (isPack(slot)) return &traitRows[slot - hazeRegistry::originals];
    return replacedSlot(slot) ? &replaceTraits[slot] : nullptr;   // REPLACE (TIME postures; none = core timing)
}
// Marksmanship / ballistic class of a slot: the pack's perkClass, else the row's ammo class (core guns: the same thing).
inline unsigned classOf(std::size_t slot, unsigned profileClass) { const auto* g = gunOfSlot(slot); return g ? g->perkClass : profileClass; }
inline bool lever(std::size_t slot) { const auto* g = gunOfSlot(slot); return g && g->lever; }
// P2
// a pack gun's STAT value of field i (hazePack::statNames order), else none.
inline std::optional<double> stat(std::size_t slot, std::size_t i) { const auto* g = gunOfSlot(slot); return g && i < g->stats.size() ? g->stats[i] : std::nullopt; }
// the base ADS zoom of the slot's model - a pack gun's STAT ads_zoom, or a replaced core gun's REPLACE entry's.
inline std::optional<double> adsZoom(std::size_t slot) { const auto* g = modelOf(slot); return g ? g->stats[7] : std::nullopt; }
// a pack gun's own tier targets (TIER lines), else nullptr.
inline const std::array<hazeMods::TierStep, hazeMods::maxTier + 1>* tiers(std::size_t slot) { const auto* g = gunOfSlot(slot); return g && g->tiers ? &*g->tiers : nullptr; }
inline const hazePack::Shop* shop(std::size_t slot) { const auto* g = gunOfSlot(slot); return g && g->shop ? &*g->shop : nullptr; }
inline bool baseMods(std::size_t slot) { const auto* g = gunOfSlot(slot); return g && g->baseMods; }
inline bool baseVisual(std::size_t slot) { const auto* g = gunOfSlot(slot); return g && g->baseVisual; }
inline bool tubeFeed(std::size_t slot) { const auto* g = modelOf(slot); return g && g->tubeFeed; }   // P4a
// the draw clip of this view (camera 0 first person, 9 third person) works the action (DRAWCYCLE).
inline bool drawCycle(std::size_t slot, int camera) { const auto* g = modelOf(slot); return g && (g->drawCycle & (camera == 0 ? 1u : camera == 9 ? 2u : 0u)) != 0; }
// SHOTMOTION - the owned AR / SMG shot motion for this gun although bShotMotion is 0.
inline bool shotMotion(std::size_t slot) { const auto* g = modelOf(slot); return g && g->shotMotion; }
// the SPINUP line of the slot's model (pack gun or REPLACE), else nullptr.
inline const hazePack::Spinup* spinupOf(std::size_t slot) { const auto* g = modelOf(slot); return g && g->spinup ? &*g->spinup : nullptr; }
inline bool leverShotgun(std::size_t slot) { const auto* g = modelOf(slot); return g && g->leverShotgun; }   //
// POSE|...|ready[|fp|tp|both] - the camera's view (0 first person, 9 third person) is one the line names.
inline bool readyIdle(std::size_t slot, int camera) {
    const auto* g = modelOf(slot); if (!g || !g->readyIdle) return false;   // REPLACE too
    return (g->readyViews & (camera == 0 ? 1u : camera == 9 ? 2u : 0u)) != 0;
}
// POSE|...|sneakmove|own - the pack idle is kept on a sneaking, moving third-person hip shot too.
inline bool sneakMoveOwn(std::size_t slot) { const auto* g = modelOf(slot); return g && g->sneakMoveOwn; }
inline std::pair<int, int> clipLoad(std::size_t slot) { const auto* g = modelOf(slot); return g ? std::pair{g->clipLoadPhase, g->clipLoadCount} : std::pair{0, 0}; }   //
// the BASE selector list of the slot (pack gun or REPLACE), 0 = none (hazeAttach::selectorCode).
inline unsigned baseSelector(std::size_t slot) { const auto* g = modelOf(slot); return g && (g->baseSet & (1u << hazePack::baseSelectorField)) ? g->selectorCode : 0u; }
inline int afterLoadPhase(std::size_t slot) { const auto* g = modelOf(slot); return g ? g->afterLoadPhase : 0; }   // PHASE|...|afterload
inline bool afterLoadAlways(std::size_t slot) { const auto* g = modelOf(slot); return g && g->afterLoadAlways; }   // |always
// the pack line's own time of a posture (postureNames index), null when the pack gives none.
inline const hazeGun::Timing* packTime(std::size_t slot, std::size_t posture) { const auto* g = modelOf(slot); return g && posture < g->timing.size() && g->timing[posture] && g->timing[posture]->length > 0 ? &*g->timing[posture] : nullptr; }
// Shells one reload clip of this slot may prove: a pack FEED line's slots, else the capacity; at most feedSlots (16).
// no fixed core limit any more - a clip with fewer cycles is detected at run time.
inline unsigned clipSlots(std::size_t slot, int capacity) {
    const auto* g = modelOf(slot);
    const int n = g && g->tubeFeed && g->feedSlots > 0 ? g->feedSlots : capacity;
    return static_cast<unsigned>(std::clamp(n, 1, 16));
}
// P3: the 0.99.9 chamber rules of a pack gun (all off without CHAMBER), nullptr for a core / keyword gun.
inline const hazeChamber::Traits* chamberOf(std::size_t slot) {
    if (isPack(slot)) return &chamberRows[slot - hazeRegistry::originals];
    return replacedSlot(slot) && replaceHasChamber[slot] ? &replaceChamber[slot] : nullptr;   // REPLACE with CHAMBER
}
inline constexpr unsigned tierKeywordFirst = 0xD01;                          // Haze_Tier1..3
}
