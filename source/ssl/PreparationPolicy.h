#pragma once
#include <cmath>
#include <cstdint>

namespace HazeSSLPreparationPolicy
{
inline bool SkillReady(float base, float current, float xp, float threshold)
{
    if (!std::isfinite(base) || base < 1.0F || base > 100.0F ||
        !std::isfinite(current) || current < 0.0F ||
        !std::isfinite(xp) || xp < 0.0F || !std::isfinite(threshold)) return false;
    // EvaluateSkillData intentionally produces zero for CurrentAV >= 100.
    return current >= 100.0F ? threshold == 0.0F : threshold > 0.0F;
}
inline bool CapReady(float cap) { return std::isfinite(cap) && cap > 0.0F; }
}
