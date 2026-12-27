#include "view/altar_pulses.h"
#include "view/altar_sites.h"
#include <algorithm>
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
    const auto smooth = [](float a, float b, float x)
    {
        const float u = std::clamp((x - a) / (b - a), 0.f, 1.f);
        return u * u * (3.f - 2.f * u);
    };
    const float up1 = smooth(0.f, 0.22f, t);
    const float dip = smooth(0.22f, 0.58f, t);
    const float up2 = smooth(0.58f, 1.00f, t);
    return glm::mix(glm::mix(0.95f * up1, -0.28f, dip), 0.f, up2);
}
} // namespace

AltarPulses::Strengths AltarPulses::update(const BoardObjects& objects, const WorldFrame& world,
                                           float seconds)
{
    const bool finishing = world.finished && !finished_;
    const bool moved = world.respawnObject != respawnObject_;
    for (const auto& [site, object] : altarSites(objects))
        if (site == gpu::goalSite ? finishing
                                  : site != gpu::startSite && moved && world.respawnObject == object)
            startSeconds_[site] = seconds;
    finished_ = world.finished;
    respawnObject_ = world.respawnObject;

    Strengths strengths{};
    for (std::size_t i = 0; i < strengths.size(); ++i)
    {
        if (seconds < startSeconds_[i])
            startSeconds_[i] = longAgo;
        strengths[i] = completionPulse(seconds - startSeconds_[i]);
    }
    return strengths;
}
} // namespace vt
