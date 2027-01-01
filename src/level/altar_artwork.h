#pragma once

#include "shared/board_constants.h"
#include <cstdint>
#include <glm/vec2.hpp>
#include <optional>

namespace vt
{
enum class BoardMaterial : std::uint8_t;

// The designs that the shaders of the altars can draw.
enum class AltarKind
{
    Start = gpu::startArtwork,
    Goal = gpu::goalArtwork,
    Checkpoint = gpu::checkpointArtwork
};

// The carved stone of an altar. The drawing and the physical material share one silhouette.
struct AltarArtwork
{
    AltarKind kind = AltarKind::Checkpoint;
    float radius = 0; // Of the slab without its arrows.
    bool cup = false; // A braking mosaic covers the middle.

    // From the centre to the tips of the arrows.
    float reach() const;
    float cupRadius() const
    {
        return gpu::goalChannelRadius * radius;
    }
    // Empty between the stones, where the ground shows. The offset is from the centre, in metres.
    std::optional<BoardMaterial> materialAt(glm::vec2 offset) const;
};
} // namespace vt
