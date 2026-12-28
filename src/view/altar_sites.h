#pragma once

#include "level/altar_runes.h"
#include "level/board_object.h"
#include "play/world_frame.h"
#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace vt
{
// What one altar looks like now, for the ground painting and its beacon.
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
    // Throws BoardError if the checkpoints do not fit the sites.
    explicit AltarLayout(const BoardObjects& objects, std::optional<std::uint32_t> seed = {});
    AltarVisuals visuals(const BoardObjects& objects, const WorldFrame& world) const;
    // The places of the altars in LevelLayout::objects.
    std::optional<std::size_t> start() const
    {
        return start_;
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
    // In board order. Checkpoint i takes the site gpu::firstCheckpointSite + i.
    std::span<const std::size_t> checkpoints() const
    {
        return checkpoints_;
    }
    const AltarRunePhrases& runes() const
    {
        return runes_;
    }

  private:
    std::optional<std::size_t> start_, goal_;
    std::vector<std::size_t> checkpoints_;
    std::optional<ObjectPart> cup_;
    AltarRunePhrases runes_;
};

// The height of a beacon under the glass. The clearance shrinks when its base is close to the glass.
float beaconHeight(float available, float progress);
} // namespace vt
