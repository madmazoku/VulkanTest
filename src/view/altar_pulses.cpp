#include "view/altar_pulses.h"
#include "view/altar_sites.h"
#include <glm/common.hpp>

namespace vt
{
namespace
{
// A surge, a dip and a return to rest.
float completionPulse(float age)
{
    constexpr float duration = 0.55f;
    if (age < 0.f || age >= duration)
        return 0.f;
    const float t = age / duration;
    const float up1 = glm::smoothstep(0.f, 0.22f, t);
    const float dip = glm::smoothstep(0.22f, 0.58f, t);
    const float up2 = glm::smoothstep(0.58f, 1.00f, t);
    return glm::mix(glm::mix(0.95f * up1, -0.28f, dip), 0.f, up2);
}
} // namespace

AltarPulses::Strengths AltarPulses::update(const AltarLayout& altars, const WorldFrame& world, float seconds,
                                           std::uint64_t attempt)
{
    if (attempt != attempt_)
    {
        reset();
        attempt_ = attempt;
    }
    const bool finishing = world.finished && !finished_;
    const bool moved = world.respawnObject != respawnObject_;
    for (const auto& [site, object] : altars.sites())
        if (site == gpu::goalSite ? finishing
                                  : site != gpu::startSite && moved && world.respawnObject == object)
            startSeconds_[site] = seconds;
    finished_ = world.finished;
    respawnObject_ = world.respawnObject;

    Strengths strengths{};
    for (std::size_t i = 0; i < strengths.size(); ++i)
    {
        auto& start = startSeconds_[i];
        if (start && seconds < *start)
            start.reset();
        if (start)
            strengths[i] = completionPulse(seconds - *start);
    }
    return strengths;
}
} // namespace vt
