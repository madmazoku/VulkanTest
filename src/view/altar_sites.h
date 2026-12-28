#pragma once

#include "level/altar_runes.h"
#include "level/board_object.h"
#include "play/world_frame.h"
#include <array>
#include <cstddef>
#include <span>

namespace vt
{
// Where an altar of the board is drawn from.
struct AltarSite
{
    std::size_t site;   // Its place in SceneData::altars.
    std::size_t object; // Its place in LevelLayout::objects.
};

// Shared interpretation of one altar for the ground painting and its beacon.
struct AltarVisual
{
    glm::vec2 center;
    float radius;
    glm::vec3 tint{0}; // sRGB
    float progress = 0, highlight = 0;
    float capture = gpu::altarCaptureIdle;
    std::optional<float> beaconProgress{};
};
using AltarVisuals = std::array<std::optional<AltarVisual>, gpu::altarSiteCount>;

// Immutable placement data, prepared with the board drawing.
class AltarLayout
{
  public:
    explicit AltarLayout(const BoardObjects& objects, std::optional<std::uint32_t> seed = {});
    AltarVisuals visuals(const BoardObjects& objects, const WorldFrame& world) const;
    std::span<const AltarSite> sites() const
    {
        return {sites_.data(), count_};
    }
    std::optional<std::size_t> goal() const
    {
        return goal_;
    }
    // The braking bottom of the goal, if it has one.
    const std::optional<ObjectPart>& cup() const
    {
        return cup_;
    }
    std::size_t checkpointCount() const
    {
        return checkpointCount_;
    }
    const AltarRunePhrases& runes() const
    {
        return runes_;
    }

  private:
    std::array<AltarSite, gpu::altarSiteCount> sites_{};
    std::size_t count_ = 0;
    std::optional<std::size_t> goal_;
    std::optional<ObjectPart> cup_;
    std::size_t checkpointCount_ = 0;
    AltarRunePhrases runes_;
};

// The height of a beacon under the glass. The clearance shrinks when its base is close to the glass.
float beaconHeight(float available, float progress);
} // namespace vt
