#include "play/grass_trail.h"
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace vt
{

void GrassTrail::update(std::uint64_t tick, float radius, const std::optional<FloorContact>& support,
                        const std::optional<FloorContact>& landing)
{
    auto& path = samples_;
    // Keep the older end of a segment while any part of it is still recovering.
    std::size_t first = 0;
    while (first < count_ && tick - path[first].tick >= lifetimeTicks)
        ++first;
    if (first > 0 && first < count_ && !path[first].start && path[first].point != path[first - 1].point)
        --first;
    if (first)
    {
        std::move(path.begin() + first, path.begin() + count_, path.begin());
        count_ -= first;
        path[0].start = true;
    }

    const bool start = !rolling_ || landing || count_ == 0;
    rolling_ = support && support->material == BoardMaterial::Smooth;
    const auto& contact = support ? support : landing;
    if (!contact || contact->material != BoardMaterial::Smooth)
        return;
    const auto point = contact->point;
    // Retain the arrival time at a stop. Refresh only the stationary footprint.
    if (!start && point == path[count_ - 1].point &&
        (count_ == 1 || path[count_ - 1].start || point == path[count_ - 2].point))
    {
        path[count_ - 1].tick = tick;
        return;
    }

    if (count_ == capacity)
    {
        // Time interpolation penalizes changes in speed as well as bends. Prefer
        // older, closely spaced samples. Never bridge a gap or cut a sharp corner.
        std::size_t remove = 0;
        float best = 1.f;
        for (std::size_t i = 1; i + 1 < count_; ++i)
        {
            const auto& a = path[i - 1];
            const auto& b = path[i];
            const auto& c = path[i + 1];
            if (b.start || c.start)
                continue;
            const float span = float(c.tick - a.tick);
            const auto interpolated = glm::mix(a.point, c.point, float(b.tick - a.tick) / span);
            const float age = float(tick - b.tick) / lifetimeTicks;
            const float tolerance = radius * glm::mix(.025f, .12f, age);
            const float score = glm::distance(b.point, interpolated) / tolerance + span / lifetimeTicks;
            if (score < best)
            {
                best = score;
                remove = i;
            }
        }
        std::move(path.begin() + remove + 1, path.end(), path.begin() + remove);
        --count_;
        path[0].start = true;
    }
    path[count_++] = {point, tick, start};
}

} // namespace vt
