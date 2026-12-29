#include "view/sky_motion.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

namespace vt
{
SkyMotion makeSkyMotion(float seconds, float aspect)
{
    if (!std::isfinite(seconds) || seconds < 0.f || !std::isfinite(aspect) || aspect <= 0.f)
        return {{1, 0}, 0.f, 0.f, {}, {}};
    constexpr float turn = 15.f * 60.f; // Seconds for a full circle of the galaxy.
    const float angle = glm::two_pi<float>() * (std::fmod(seconds, turn) / turn);
    // Both noise samplers are periodic after 100 drift units.
    constexpr float driftUnit = 320.f; // Seconds.
    SkyMotion sky{
        {std::cos(angle), std::sin(angle)}, std::fmod(seconds, 100 * driftUnit) / driftUnit, 0.f, {}, {}};

    // One meteor per interval, after a random delay. Derive the sequence from
    // elapsed time, without affecting the level RNG or simulation. All in seconds.
    constexpr float interval = 32.f, shortestDelay = 2.f, delayRange = 12.f;
    constexpr double flight = 1.6;
    constexpr double cycle = double(interval) * 4294967296.0;
    const double time = std::fmod(double(seconds), cycle);
    const auto slot = static_cast<std::uint32_t>(time / interval);
    // The fixed seed puts the first trail in the upper right at ~6 s in renderer checks.
    std::uint32_t seed = 85u + slot * 2654435769u;
    auto sample = [&seed]()
    {
        seed = seed * 1664525u + 1013904223u;
        return float(seed >> 8) / 16777216.f;
    };
    const float age =
        float((time - double(interval) * slot - (shortestDelay + delayRange * sample())) / flight);
    if (age <= 0.f || age >= 1.f)
        return sky;

    const glm::vec2 midpoint{(sample() - .5f) * .52f * aspect, (sample() - .5f) * .66f};
    const float sign = sample() > .5f ? -1.f : 1.f;
    sky.meteorDirection = glm::normalize(glm::vec2(sign, .28f + .55f * sample()));
    sky.meteorHead = midpoint + (age - .5f) * .46f * std::min(aspect, 1.f) * sky.meteorDirection;
    sky.meteorLight = glm::smoothstep(0.f, .18f, age) * (1.f - glm::smoothstep(.55f, 1.f, age));
    return sky;
}
} // namespace vt
