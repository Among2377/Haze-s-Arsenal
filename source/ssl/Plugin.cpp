#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <atomic>
#include "Policy.h"
#include "Preparation.h"

namespace
{
// one DLL per runtime (not a universal DLL). The engine data this file reads has the same shape on all
// three: EvaluateSkillData is instruction-identical, and the player's standing-stone perk array holds 16-byte
// {perk, rank} values next to the 8-byte perk-pointer array (1.5.97 +0x4E0/+0x4C8, 1.6.1170 +0x4E8/+0x4D0,
// 1.7.104 +0x4F0/+0x4D8; 1.5.97 and
// 1.7.104 are experimental: verified statically, not run in game.
#if defined(HAZE_BUILD_SE1597)
constexpr auto runtime = SKSE::RUNTIME_SSE_1_5_97;
#elif defined(HAZE_BUILD_AE17104)
constexpr auto runtime = SKSE::RUNTIME_SSE_1_7_104;
constexpr REL::Version minimumSKSE{2, 3, 1, 0};
#else
constexpr auto runtime = SKSE::RUNTIME_SSE_1_6_1170;
#endif
constexpr std::uint32_t maxPerks = 4096;
constexpr std::uint32_t maxEntries = 4096;
std::atomic_bool interfaceReady{false};

// The original three natives remain read-only. Interface2 adds an explicit
// asynchronous main-thread cache preparation request, separate from queries.
// Interface3 adds one batched read of the 18 base skills.
std::int32_t GetInterfaceVersion(RE::StaticFunctionTag*)
{
    return interfaceReady.load(std::memory_order_acquire) ? 3 : 0;
}

// One Papyrus native call instead of 18 GetBaseActorValue calls; each non-tasklet
// native waits for a frame, which made the level-up menu slow to accept input.
// Same value as Actor.GetBaseActorValue(skill) as Int, AV 6..23 in order.
std::vector<std::int32_t> GetPlayerBaseSkills(RE::StaticFunctionTag*)
{
    std::vector<std::int32_t> result;
    const auto player = RE::PlayerCharacter::GetSingleton();
    if (!player) return result;
    result.reserve(18);
    for (std::int32_t av = 6; av < 24; ++av) {
        result.push_back(HazeSSLNativePolicy::BaseSkillInt(player->GetBaseActorValue(static_cast<RE::ActorValue>(av))));
    }
    return result;
}

float GetCachedSkillThreshold(RE::StaticFunctionTag*, std::int32_t av)
{
    if (!HazeSSLNativePolicy::ValidActorValue(av)) return -1.0F;
    const auto player = RE::PlayerCharacter::GetSingleton();
    if (!player) return -1.0F;
    const auto skills = player->GetInfoRuntimeData().skills;
    if (!skills || !skills->data) return -1.0F;
    const auto& skill = skills->data->skills[static_cast<std::size_t>(av - 6)];
    const auto baseLevel = player->GetBaseActorValue(static_cast<RE::ActorValue>(av));
    // The cache's first field does not track the authoritative base AV after
    // IncrementSkillBy. Live 1.6.1170: raw field 15, base AV 16, and the cache
    // threshold correctly updated to 231.43048095703125. Use the same base AV
    // that the engine's rank loop uses; only read the threshold from the cache.
    return HazeSSLNativePolicy::ReadCachedThreshold(baseLevel, skill);
}

bool SafePerk(const RE::BGSPerk* perk)
{
    if (!perk || perk->perkEntries.size() > maxEntries ||
        (perk->perkEntries.size() && !perk->perkEntries.data())) return false;
    for (const auto entry : perk->perkEntries) {
        if (!entry) return false;
        if (entry->GetType() != RE::PERK_ENTRY_TYPE::kEntryPoint) continue;
        const auto point = static_cast<const RE::BGSEntryPointPerkEntry*>(entry);
        if (point->entryData.entryPoint.get() != RE::BGSEntryPoint::ENTRY_POINT::kModSkillUse) continue;
        // Do not try to evaluate conditions or skip other ranks here. Checking
        // every EP22 entry of every owned perk is intentionally conservative.
        if (point->entryData.function.get() !=
            RE::BGSEntryPointFunction::ENTRY_POINT_FUNCTION::kMultiplyValue) return false;
        const auto data = point->functionData;
        if (!data || data->GetType() !=
            RE::BGSEntryPointFunctionData::ENTRY_POINT_FUNCTION_DATA::kOneValue) return false;
        const auto value = static_cast<const RE::BGSEntryPointFunctionDataOneValue*>(data)->data;
        if (!HazeSSLNativePolicy::SafeMultiplier(value)) return false;
    }
    return true;
}

bool IsRankStagingSafe(RE::StaticFunctionTag*)
{
    const auto player = RE::PlayerCharacter::GetSingleton();
    if (!player) return false;
    const auto base = player->GetActorBase();
    if (!base || base->perkCount > maxPerks || (base->perkCount && !base->perks)) return false;
    for (std::uint32_t i = 0; i < base->perkCount; ++i) {
        if (!SafePerk(base->perks[i].perk)) return false;
    }
    const auto& added = player->GetPlayerRuntimeData().addedPerks;
    if (added.size() > maxPerks || (added.size() && !added.data())) return false;
    for (const auto rank : added) {
        if (!rank || !SafePerk(rank->perk)) return false;
    }
    // Include the other runtime perk caches as well as base and added ranks.
    // The .perks cache is verified as BGSPerk* in the 1.6.1170 process.
    const auto& runtimePerks = player->GetPlayerRuntimeData().perks;
    const auto& standingStonePerks = player->GetPlayerRuntimeData().standingStonePerks;
    if (runtimePerks.size() > maxPerks || standingStonePerks.size() > maxPerks ||
        (runtimePerks.size() && !runtimePerks.data()) ||
        (standingStonePerks.size() && !standingStonePerks.data())) return false;
    for (const auto perk : runtimePerks) {
        if (!SafePerk(perk)) return false;
    }
    // IMPORTANT: the local CommonLib header's standingStonePerks element
    // declaration is wrong for this runtime. The actual 1.6.1170 process
    // contains 16-byte PerkRankData VALUES, verified from all 18 records;
    // 8-byte iteration would dereference the rank as a perk pointer.
    // Read the verified runtime layout without changing the shared header.
    static_assert(sizeof(RE::PerkRankData) == 0x10);
    static_assert(offsetof(RE::PerkRankData, perk) == 0);
    static_assert(offsetof(RE::PerkRankData, currentRank) == 8);
    const auto standingRanks = reinterpret_cast<const RE::PerkRankData*>(standingStonePerks.data());
    for (std::size_t i = 0; i < standingStonePerks.size(); ++i) {
        if (!SafePerk(standingRanks[i].perk)) return false;
    }
    return true;
}

bool Register(RE::BSScript::IVirtualMachine* vm)
{
    if (!vm) return false;
    // Keep the normal Papyrus dispatch; none are callable from tasklets.
    // RegisterFunction's wrapper discards BindNativeMethod's result. Call the
    // same binding API directly so InterfaceVersion reports ready only if all
    // three methods registered successfully.
    const bool versionBound = vm->BindNativeMethod(new RE::NativeFunction(
        "GetInterfaceVersion", "HazeSSLNative", GetInterfaceVersion));
    const bool thresholdBound = vm->BindNativeMethod(new RE::NativeFunction(
        "GetCachedSkillThreshold", "HazeSSLNative", GetCachedSkillThreshold));
    const bool safetyBound = vm->BindNativeMethod(new RE::NativeFunction(
        "IsRankStagingSafe", "HazeSSLNative", IsRankStagingSafe));
    const bool preparationBound = vm->BindNativeMethod(new RE::NativeFunction(
        "RequestSkillDataPreparation", "HazeSSLNative", HazeSSLPreparation::Request));
    const bool readyBound = vm->BindNativeMethod(new RE::NativeFunction(
        "IsSkillDataReady", "HazeSSLNative", HazeSSLPreparation::IsReady));
    const bool statusBound = vm->BindNativeMethod(new RE::NativeFunction(
        "GetSkillDataPreparationStatus", "HazeSSLNative", HazeSSLPreparation::Status));
    const bool skillsBound = vm->BindNativeMethod(new RE::NativeFunction(
        "GetPlayerBaseSkills", "HazeSSLNative", GetPlayerBaseSkills));
    const bool ready = versionBound && thresholdBound && safetyBound && preparationBound && readyBound && statusBound && skillsBound;
    interfaceReady.store(ready, std::memory_order_release);
    return ready;
}
}

extern "C" __declspec(dllexport) constinit SKSE::PluginVersionData SKSEPlugin_Version = [] {
    SKSE::PluginVersionData version;
    version.PluginVersion({0, 1, 1, 0});
    version.PluginName("HazeSSLNative");
    version.AuthorName("어리몽매");
    version.UsesAddressLibrary();
    version.UsesUpdatedStructs();
    version.CompatibleVersions({runtime});
#ifdef HAZE_BUILD_AE17104
    version.MinimumRequiredXSEVersion(minimumSKSE);
#endif
    return version;
}();

#ifdef HAZE_BUILD_SE1597
// SKSE 2.0.20 (1.5.97) loads plugins through SKSEPlugin_Query.
extern "C" __declspec(dllexport) bool SKSEPlugin_Query(const SKSE::QueryInterface* skse, SKSE::PluginInfo* info)
{
    if (!skse || !info) return false;
    info->infoVersion = SKSE::PluginInfo::kVersion;
    info->name = "HazeSSLNative";
    info->version = SKSEPlugin_Version.pluginVersion;
    return !skse->IsEditor() && skse->RuntimeVersion() == runtime;
}
#endif

extern "C" __declspec(dllexport) bool SKSEPlugin_Load(const SKSE::LoadInterface* skse)
{
    // Check the supplied version before SKSE::Init or any game object lookup.
    // Each build supports exactly one runtime; it is not a universal runtime DLL.
    if (!skse || skse->IsEditor() || skse->RuntimeVersion() != runtime) return false;
#ifdef HAZE_BUILD_AE17104
    if (skse->SKSEVersion() < minimumSKSE.pack()) return false;
#endif
    SKSE::Init(skse);
    const auto papyrus = SKSE::GetPapyrusInterface();
    return papyrus && HazeSSLPreparation::InstallLifecycle() && papyrus->Register(Register);
}
