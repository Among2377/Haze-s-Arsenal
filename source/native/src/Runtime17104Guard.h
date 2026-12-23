#pragma once

#ifdef HAZE_BUILD_AE17104
#include "RuntimeProfile.h"
#include "../../shared/MemoryAccess.h"

namespace hazeRuntime::ae17104 {
// Preserve verified call-site chains used by input/UI and hit mods. The
// instructions preparing the call and consuming its result must still match.
inline std::uintptr_t address(std::uint64_t id) {
    return REL::Relocation<std::uintptr_t>{REL::ID(id)}.address();
}

template <std::size_t Before, std::size_t After>
inline bool matchesCall(std::uint64_t ownerID, std::ptrdiff_t offset, std::uint64_t targetID,
                        const std::uint8_t (&before)[Before], const std::uint8_t (&after)[After]) {
    const auto site = address(ownerID) + offset;
    const auto bytes = reinterpret_cast<const std::uint8_t*>(site);
    if (!hazeMemory::executable(bytes) || !hazeMemory::readable(bytes - Before, Before + 5 + After))
        return false;
    if (*bytes != 0xe8 || std::memcmp(bytes - Before, before, Before) ||
        std::memcmp(bytes + 5, after, After))
        return false;
    std::int32_t relative = 0;
    std::memcpy(&relative, bytes + 1, sizeof(relative));
    const auto target = site + 5 + relative;
    if (!hazeMemory::executable(reinterpret_cast<const void*>(target)))
        return false;
    SKSE::log::info("Haze 1.7.104 engine call ID={} offset={:x} stock={}",
                    ownerID, offset, target == address(targetID));
    return true;
}

inline bool verifyRequiredCalls() {
    constexpr std::uint8_t hitBefore[]{0x48,0x8D,0x54,0x24,0x50,0x48,0x8B,0xCF};
    constexpr std::uint8_t hitAfter[]{0xF3,0x0F,0x10,0x8C,0x24,0xCC,0x00,0x00,0x00};
    constexpr std::uint8_t reloadBefore[]{0x48,0x89,0x4C,0x24,0x40,0x48,0x8B,0xCE};
    constexpr std::uint8_t reloadAfter[]{0x48,0x8B,0x0D,0x61,0x11,0x56,0x02};
    const bool hit = matchesCall(hitID, hitOffset, hitTargetID, hitBefore, hitAfter);
    const bool reload = matchesCall(reloadPollAE, reloadPollCall, reloadDispatchID, reloadBefore, reloadAfter);
    if (!hit || !reload) {
        SKSE::log::error("Haze 1.7.104 startup declined: expected engine call targets hit={} reload={}",
                         hit, reload);
    }
    return hit && reload;
}
}
#endif
