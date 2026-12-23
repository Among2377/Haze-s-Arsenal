#pragma once
#include <cmath>
#include <cstdint>

namespace HazeSSLNativePolicy
{
inline bool ValidActorValue(std::int32_t av) noexcept
{
    return av >= 6 && av <= 23;
}

inline bool ValidThreshold(float baseLevel, float threshold) noexcept
{
    return std::isfinite(baseLevel) && baseLevel >= 1.0F && baseLevel <= 100.0F &&
           std::isfinite(threshold) && threshold > 0.0F;
}

template <class SkillCache>
inline float ReadCachedThreshold(float baseLevel, const SkillCache& cache) noexcept
{
    // cache.level is an initial/raw field, not the current actor base level.
    // Deliberately do not read or compare it. The engine keeps XP and the
    // next-rank threshold updated while increasing the authoritative base AV.
    const float threshold = cache.levelThreshold;
    return ValidThreshold(baseLevel, threshold) ? threshold : -1.0F;
}

// Papyrus "Float as Int" truncates toward zero. A non-finite or out-of-range
// value returns -1, which never matches a recorded base skill.
inline std::int32_t BaseSkillInt(float value) noexcept
{
    if (!std::isfinite(value) || value <= -2147483648.0F || value >= 2147483648.0F) return -1;
    return static_cast<std::int32_t>(std::trunc(value));
}

inline bool SafeMultiplier(float multiplier) noexcept
{
    return std::isfinite(multiplier) && multiplier >= 0.0F;
}
}
