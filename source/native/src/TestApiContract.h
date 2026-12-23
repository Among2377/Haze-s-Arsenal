#pragma once

#include <cstdint>

// Shared with UFGNative. The exported query is a side-effect-free C ABI
// uint32_t __cdecl Haze_GetTestBridgeContract() noexcept; no engine pointers,
// allocations, commands, or product-version-dependent structures cross it.
namespace hazeTestApi {
inline constexpr const char* exportName = "Haze_GetTestBridgeContract";
inline constexpr std::uint16_t majorVersion = 1;
inline constexpr std::uint16_t cooldownControl = 1u << 0;
inline constexpr std::uint16_t powerReport = 1u << 1;
inline constexpr std::uint16_t requiredCapabilities = cooldownControl | powerReport;

constexpr std::uint32_t encode(std::uint16_t major, std::uint16_t capabilities) noexcept
{
    return (static_cast<std::uint32_t>(major) << 16u) | capabilities;
}
constexpr std::uint16_t major(std::uint32_t contract) noexcept
{
    return static_cast<std::uint16_t>(contract >> 16u);
}
constexpr std::uint16_t capabilities(std::uint32_t contract) noexcept
{
    return static_cast<std::uint16_t>(contract & 0xFFFFu);
}
inline constexpr std::uint32_t currentContract = encode(majorVersion, requiredCapabilities);
static_assert(currentContract == 0x00010003u);
}
