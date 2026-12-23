#include "Preparation.h"
#include "PreparationPolicy.h"
#include <Windows.h>
#include <bcrypt.h>
#include <array>
#include <atomic>
#include <bit>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <string>
#include <vector>

namespace HazeSSLPreparation
{
namespace
{
// The Experience 3.7.4 package ships one DLL per runtime; each build recognises only the DLL of its own runtime.
// PDB symbols of each official DLL (audit/EXPERIENCE_COMPARE.json): PlayerSkillsEx::caps (18 floats)
// and ?PostLoad@PlayerSkillsEx@@SAXXZ: static void(), no this parameter, 23 bytes, same instructions in all three.
#if defined(HAZE_BUILD_SE1597)
constexpr std::string_view supportedSHA = "8a653866a14d1dda712ebb10b689ba15386d112d3c01abe7c28441b0277d7726";
constexpr std::uintptr_t capsRVA = 0x378340;
constexpr std::uintptr_t postLoadRVA = 0x1229A0;
constexpr std::array<std::uint8_t,23> postLoadCode{
    0xF3,0x0F,0x10,0x05,0x98,0x59,0x25,0x00,0x0F,0x57,0xC9,
    0x0F,0x2E,0xC1,0x7A,0x06,0x0F,0x84,0xDA,0xF5,0xEE,0xFF,0xC3};
#elif defined(HAZE_BUILD_AE17104)
constexpr std::string_view supportedSHA = "fc6d23df880b8415f2ebc1386cfd6b6a4f2f10ec11bef2026af06d2e86cf6e78";
constexpr std::uintptr_t capsRVA = 0x3AD6C0;
constexpr std::uintptr_t postLoadRVA = 0x10B830;
constexpr std::array<std::uint8_t,23> postLoadCode{
    0xF3,0x0F,0x10,0x05,0x88,0x1E,0x2A,0x00,0x0F,0x57,0xC9,
    0x0F,0x2E,0xC1,0x7A,0x06,0x0F,0x84,0xA9,0x7B,0xF0,0xFF,0xC3};
#else
constexpr std::string_view supportedSHA = "828bc01e2a4c6d031e4322bed9d9ad2b5bbb31452bb39297f6b205a75a10a8d7";
constexpr std::uintptr_t capsRVA = 0x3797F0;
constexpr std::uintptr_t postLoadRVA = 0x122800;
// PDB ?PostLoad@PlayerSkillsEx@@SAXXZ: static void(), no this parameter.
constexpr std::array<std::uint8_t,23> postLoadCode{
    0xF3,0x0F,0x10,0x05,0xE8,0x6F,0x25,0x00,0x0F,0x57,0xC9,
    0x0F,0x2E,0xC1,0x7A,0x06,0x0F,0x84,0x8D,0xF8,0xEE,0xFF,0xC3};
#endif
// EvaluateSkillData: Address Library 40566 (1.5.97) / 41573 (1.6.1170 and 1.7.104). Same first 16 bytes and the same
// instruction stream on all three runtimes (audit/SSL_ENGINE_COMPARE.json, audit/SSL_EVALUATE_IDS.json).
inline constexpr REL::RelocationID evaluateID{40566, 41573};
constexpr std::array<std::uint8_t,16> evaluateCode{
    0x4C,0x8B,0xDC,0x53,0x56,0x57,0x48,0x83,0xEC,0x50,0x8B,0xFA,0x49,0x8D,0x43,0x08};
std::atomic<std::uint64_t> generation{1};
std::atomic<std::uint64_t> queuedGeneration{0};
std::atomic<std::int32_t> lastStatus{0};
std::atomic<std::uintptr_t> experienceBase{0};
std::atomic_bool bindingChecked{false};
std::atomic_bool engineValidated{false};

std::string FileSHA256(const std::filesystem::path& path)
{
    BCRYPT_ALG_HANDLE algorithm{};
    BCRYPT_HASH_HANDLE hash{};
    std::string result;
    if (BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) return result;
    DWORD objectBytes{},copied{};
    std::vector<UCHAR> object;
    if (BCryptGetProperty(algorithm,BCRYPT_OBJECT_LENGTH,reinterpret_cast<PUCHAR>(&objectBytes),sizeof(objectBytes),&copied,0)>=0) {
        object.resize(objectBytes);
        if (BCryptCreateHash(algorithm,&hash,object.data(),objectBytes,nullptr,0,0)>=0) {
            std::ifstream stream(path,std::ios::binary);
            std::array<char,65536> chunk{};
            bool good=stream.is_open();
            while (good && stream) {
                stream.read(chunk.data(),chunk.size());
                const auto count=stream.gcount();
                if (count>0 && BCryptHashData(hash,reinterpret_cast<PUCHAR>(chunk.data()),static_cast<ULONG>(count),0)<0) good=false;
            }
            if (stream.bad()) good=false;
            std::array<UCHAR,32> digest{};
            if (good && BCryptFinishHash(hash,digest.data(),static_cast<ULONG>(digest.size()),0)>=0) {
                constexpr char hex[]="0123456789abcdef";
                for (const auto byte:digest) { result.push_back(hex[byte>>4]);result.push_back(hex[byte&15]); }
            }
        }
    }
    if (hash) BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(algorithm,0);
    return result;
}

void CheckBinding()
{
    static REL::Relocation<std::uintptr_t> evaluate{evaluateID};
    const bool engineOK=std::memcmp(reinterpret_cast<void*>(evaluate.address()),evaluateCode.data(),evaluateCode.size())==0;
    engineValidated.store(engineOK,std::memory_order_release);
    const auto module=GetModuleHandleW(L"Experience.dll");
    std::array<wchar_t,32768> path{};
    const auto length=module ? GetModuleFileNameW(module,path.data(),static_cast<DWORD>(path.size())) : 0;
    std::uintptr_t accepted{};
    if (length>0 && length<path.size() && FileSHA256(path.data())==supportedSHA) {
        const auto base=reinterpret_cast<std::uintptr_t>(module);
        const auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(base+dos->e_lfanew);
        if (dos->e_magic==IMAGE_DOS_SIGNATURE && nt->Signature==IMAGE_NT_SIGNATURE &&
            nt->OptionalHeader.SizeOfImage>=capsRVA+18*sizeof(float) &&
            std::memcmp(reinterpret_cast<void*>(base+postLoadRVA),postLoadCode.data(),postLoadCode.size())==0) {
            accepted=base;
        }
    }
    experienceBase.store(accepted,std::memory_order_release);
    lastStatus.store(engineOK ? 0 : -1,std::memory_order_release);
    bindingChecked.store(true,std::memory_order_release);
    SKSE::log::info("SSL preparation Interface2 engineValidated={} privateCapRepairAvailable={} (unrecognized Experience uses official PSC cap query; no private call)",engineOK,accepted!=0);
}

std::array<float,18> ReadCaps(std::uintptr_t base)
{
    std::array<float,18> result{};
    std::memcpy(result.data(),reinterpret_cast<const void*>(base+capsRVA),sizeof(result));
    return result;
}
bool ReadyCaps(std::uintptr_t base)
{
    for (const auto cap:ReadCaps(base)) if (!HazeSSLPreparationPolicy::CapReady(cap)) return false;
    return true;
}
bool SameFloat(float a,float b) { return std::bit_cast<std::uint32_t>(a)==std::bit_cast<std::uint32_t>(b); }
bool ReadSkillsReady(RE::PlayerCharacter* player)
{
    if (!player) return false;
    const auto skills=player->GetInfoRuntimeData().skills;
    if (!skills || !skills->data) return false;
    for (std::size_t i=0;i<18;++i) {
        const auto av=static_cast<RE::ActorValue>(i+6);
        const auto& data=skills->data->skills[i];
        if (!HazeSSLPreparationPolicy::SkillReady(player->GetBaseActorValue(av),player->GetActorValue(av),data.xp,data.levelThreshold)) return false;
    }
    return true;
}

void Prepare(std::uint64_t requestedGeneration)
{
    const auto finish=[&](std::int32_t status) {
        if (generation.load(std::memory_order_acquire)==requestedGeneration) lastStatus.store(status,std::memory_order_release);
        auto expected=requestedGeneration;
        queuedGeneration.compare_exchange_strong(expected,0,std::memory_order_acq_rel);
    };
    if (generation.load(std::memory_order_acquire)!=requestedGeneration) { finish(0);return; }
    const auto base=experienceBase.load(std::memory_order_acquire);
    const auto player=RE::PlayerCharacter::GetSingleton();
    const auto skills=player ? player->GetInfoRuntimeData().skills : nullptr;
    const auto data=skills ? skills->data : nullptr;
    if (!data) { finish(0);return; }
    if (!engineValidated.load(std::memory_order_acquire)) { finish(-1);return; }
    // If normal engine initialization won the race, leave its state alone.
    if ((!base || ReadyCaps(base)) && ReadSkillsReady(player)) { finish(2);return; }
    const auto before=*data;
    std::array<float,18> beforeBase{},beforeCurrent{};
    for (std::size_t i=0;i<18;++i) {
        const auto av=static_cast<RE::ActorValue>(i+6);
        beforeBase[i]=player->GetBaseActorValue(av);
        beforeCurrent[i]=player->GetActorValue(av);
        if (!std::isfinite(beforeBase[i]) || beforeBase[i]<1 || beforeBase[i]>100 ||
            !std::isfinite(beforeCurrent[i]) || beforeCurrent[i]<0 || !std::isfinite(before.skills[i].xp) || before.skills[i].xp<0) {
            finish(-2);return;
        }
    }
    bool allZero=false;
    if (base) {
        allZero=true;
        for (const auto cap:ReadCaps(base)) allZero=allZero && cap==0.0F;
    }
    if (allZero) {
        // Use this exact Experience build's own settings/racial-cap calculation.
        // Never synthesize caps or write directly into its private array.
        reinterpret_cast<void(*)()>(base+postLoadRVA)();
    }
    if (base && !ReadyCaps(base)) { finish(-2);return; }
    using Evaluate=void(*)(RE::PlayerCharacter::PlayerSkills*,std::uint32_t);
    static REL::Relocation<Evaluate> evaluate{evaluateID};
    for (std::uint32_t i=0;i<18;++i) {
        if (generation.load(std::memory_order_acquire)!=requestedGeneration ||
            RE::PlayerCharacter::GetSingleton()!=player || player->GetInfoRuntimeData().skills!=skills || skills->data!=data) {
            finish(0);return;
        }
        // i is zero-based skill index. The engine adds AV offset 6 itself.
        evaluate(skills,i);
    }
    bool unchanged=SameFloat(before.xp,data->xp) && SameFloat(before.levelThreshold,data->levelThreshold);
    for (std::size_t i=0;i<18;++i) {
        const auto av=static_cast<RE::ActorValue>(i+6);
        unchanged=unchanged && SameFloat(before.skills[i].xp,data->skills[i].xp) &&
            before.legendaryLevels[i]==data->legendaryLevels[i] &&
            SameFloat(beforeBase[i],player->GetBaseActorValue(av)) && SameFloat(beforeCurrent[i],player->GetActorValue(av));
    }
    const bool ready=unchanged && ReadSkillsReady(player) && (!base || ReadyCaps(base));
    SKSE::log::info("SSL preparation generation={} capsReinitialized={} xpAndAVUnchanged={} ready={}",requestedGeneration,allZero,unchanged,ready);
    finish(ready ? 2 : -2);
}
void Reset()
{
    generation.fetch_add(1,std::memory_order_acq_rel);
    queuedGeneration.store(0,std::memory_order_release);
    lastStatus.store(0,std::memory_order_release);
}
}

bool IsReady(RE::StaticFunctionTag*)
{
    // A queued preparation may otherwise run after a Papyrus caller starts
    // staging XP. Never report ready until that old task has retired.
    const auto current=generation.load(std::memory_order_acquire);
    if (queuedGeneration.load(std::memory_order_acquire)==current) return false;
    const auto base=experienceBase.load(std::memory_order_acquire);
    // Unknown Experience versions can use their official GetSkillCap API in
    // the PSC readiness gate. Only private cap REPAIR requires this SHA pin.
    const bool ready=(!base || ReadyCaps(base)) && ReadSkillsReady(RE::PlayerCharacter::GetSingleton());
    return ready && generation.load(std::memory_order_acquire)==current &&
        queuedGeneration.load(std::memory_order_acquire)!=current;
}
bool Request(RE::StaticFunctionTag*)
{
    if (IsReady(nullptr)) return true;
    if (!bindingChecked.load(std::memory_order_acquire) || !engineValidated.load(std::memory_order_acquire)) return false;
    const auto tasks=SKSE::GetTaskInterface();
    if (!tasks) return false;
    const auto current=generation.load(std::memory_order_acquire);
    std::uint64_t expected=0;
    if (!queuedGeneration.compare_exchange_strong(expected,current,std::memory_order_acq_rel)) return expected==current;
    // A request can have waited while another path finished initialization.
    // Recheck after claiming its slot, before adding any mutating task.
    const auto base=experienceBase.load(std::memory_order_acquire);
    if ((!base || ReadyCaps(base)) && ReadSkillsReady(RE::PlayerCharacter::GetSingleton())) {
        auto claimed=current;
        queuedGeneration.compare_exchange_strong(claimed,0,std::memory_order_acq_rel);
        return true;
    }
    lastStatus.store(1,std::memory_order_release);
    tasks->AddTask([current] { Prepare(current); });
    return true;
}
std::int32_t Status(RE::StaticFunctionTag*)
{
    if (IsReady(nullptr)) return 2;
    if (bindingChecked.load(std::memory_order_acquire) && !engineValidated.load(std::memory_order_acquire)) return -1;
    return lastStatus.load(std::memory_order_acquire);
}
bool InstallLifecycle()
{
    const auto messaging=SKSE::GetMessagingInterface();
    return messaging && messaging->RegisterListener([](SKSE::MessagingInterface::Message* message) {
        if (!message) return;
        switch (message->type) {
        case SKSE::MessagingInterface::kDataLoaded: CheckBinding();break;
        case SKSE::MessagingInterface::kPreLoadGame:
        case SKSE::MessagingInterface::kPostLoadGame:
        case SKSE::MessagingInterface::kNewGame: Reset();break;
        default:break;
        }
    });
}
}
