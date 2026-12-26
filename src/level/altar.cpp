#include "level/level_definition.h"
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace vt
{
namespace
{
constexpr float summitRadius = .42f; // In pad radii.

// Both altar shapes end inside the level stone rim, so their edges are flat.
class Hill : public SeatShape
{
  public:
    Hill(float radius, float rise) : radius_(radius), rise_(rise) {}
    float height(glm::vec2 offset) const override
    {
        return rise_ * (1 - glm::smoothstep(summitRadius, 1.f, glm::length(offset) / radius_));
    }
    SeatEdge edge(glm::vec2) const override
    {
        return {};
    }
    // Keep an extra station near the outer lip where the slope flattens out.
    std::span<const float> rings() const override
    {
        static constexpr float radii[] = {summitRadius, .50f, .64f, .80f, .94f, 1.f};
        return radii;
    }

  private:
    float radius_, rise_;
};

class Cup : public SeatShape
{
  public:
    Cup(float radius, float depth) : radius_(radius), depth_(depth) {}
    float height(glm::vec2 offset) const override
    {
        const float distance = glm::length(offset) / radius_;
        const float bowl = glm::max(0.f, 1.f - distance * distance);
        return -(depth_ * bowl * bowl);
    }
    SeatEdge edge(glm::vec2) const override
    {
        return {};
    }
    std::span<const float> rings() const override
    {
        static constexpr float radii[] = {.16f, .35f, .55f, .74f, .90f, .97f, 1.f};
        return radii;
    }

  private:
    float radius_, depth_;
};
} // namespace

AltarSites LevelLayout::altars() const
{
    AltarSites sites;
    auto& startSite = sites[0];
    startSite.center = start;
    startSite.radius = startRadius;
    startSite.rim = 1.115f;
    startSite.levelledRadius = summitRadius;
    if (startHeight > 0)
        startSite.shape = std::make_shared<Hill>(startRadius, startHeight);

    // The goal's arrows face inward and have shorter tails on the wider rim.
    auto& goalSite = sites[1];
    goalSite.center = goal;
    goalSite.radius = goalRadius;
    goalSite.rim = 1.205f;
    goalSite.extent = 1.73f;
    if (goalDepth > 0)
    {
        goalSite.shape = std::make_shared<Cup>(goalRadius, goalDepth);
        goalSite.centerMaterial = BoardMaterial::Cup;
        goalSite.centerMaterialRadius = cupMaterialRadiusFactor;
    }

    for (std::size_t i = 0; i < checkpoints.size(); ++i)
    {
        sites[2 + i].center = checkpoints[i].center;
        sites[2 + i].radius = checkpoints[i].radius;
    }
    return sites;
}
} // namespace vt
