#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace hazeVisualRecoil {
struct Context {
    std::uint32_t weapon = 0, instance = 0;
    std::uint64_t session = 0, inputEpoch = 0, equipRevision = 0;
    bool operator==(const Context&) const = default;
};

struct Motion {
    float degrees = 0, rearward = 0, rise = 0;
};

struct Pulse {
    static constexpr double cacheTail = 0.50;
    Context context;
    double started = 0, duration = 0;
    float strength = 0;
    bool automatic = false;

    void shot(Context owner, double now, bool automaticFire, double interval, unsigned caliber,
              bool revolver, float scale, float stanceScale) {
        *this = {};
        if (!owner.weapon || !owner.session || !std::isfinite(now) || !std::isfinite(scale) || scale <= 0 || !(stanceScale > 0 && stanceScale <= 1.0f))
            return;
        context = owner;
        started = now;
        automatic = automaticFire;
        if (automatic) {
            duration = std::isfinite(interval) ? std::clamp(interval, 0.036, 0.108) : 0.10;
            strength = std::min((caliber == 5 ? 1.10f : 1.0f) * scale, 1.30f) * stanceScale;
        } else {
            const float base = caliber == 2 ? (revolver ? 7.5f : 6.0f) : (caliber >= 4 ? 5.0f : 4.4f);
            duration = 0.15;
            strength = std::min(base * scale, caliber == 2 ? 8.0f : 5.6f) * stanceScale;
        }
    }

    bool matches(Context current, double now) const {
        return context.weapon && context == current && std::isfinite(now) &&
            now >= started && now - started < cacheTail;
    }

    Motion motion(double now) const {
        const double age = now - started;
        if (!context.weapon || !std::isfinite(age) || age < 0 || age >= duration)
            return {};
        if (automatic) {
            // Skrub Minigun crossbow_idledrawn: 4 poses at 0/33/67/100 ms.
            // Start at its first release marker (10 ms). Retain the rearward
            // kick/recovery shape, compressed to the confirmed Haze cadence.
            constexpr std::array samples{
                Motion{}, Motion{0.84f, 2.523f, 0.393f},
                Motion{0.63f, 1.430f, 0.240f}, Motion{0.25f, 0.131f, 0.120f},
            };
            const float at = static_cast<float>(0.30 + 2.70 * age / duration);
            const auto segment = std::min(static_cast<unsigned>(at), 2u);
            const auto& from = samples[segment];
            const auto& to = samples[segment + 1];
            const float t = at - static_cast<float>(segment);
            const float gain = strength * std::min(1.0f, (3.0f - at) / 0.45f);
            // The reference translates the hands/body too. Keep the draw-only
            // shift smaller so the unmodified character grip stays plausible.
            constexpr float meshTravel = 0.44f;
            return {std::lerp(from.degrees, to.degrees, t) * gain,
                    std::lerp(from.rearward, to.rearward, t) * gain * meshTravel,
                    std::lerp(from.rise, to.rise, t) * gain * meshTravel};
        }
        // One bounded recoil pulse per shot. Begin visibly on the shot frame,
        // reach peak quickly, then return to the sampled base pose.
        const double rise = std::min(duration * 0.24, 0.019);
        if (age < rise)
            return {strength * static_cast<float>(0.62 + 0.38 * age / rise)};
        const double t = (age - rise) / (duration - rise);
        return {strength * static_cast<float>(1.0 - t * t * (3.0 - 2.0 * t))};
    }
};
}
