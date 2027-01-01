#pragma once

#include "level/pit.h"
#include "shared/shader_interface.h"
#include "view/board_vertex.h"
#include <array>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <span>
#include <vector>

namespace vt
{
struct HeatSource
{
    glm::vec3 mouth;
    float radius; // Equivalent disk for the lighting integral.
    float reachRadius;
    float innerRadius;
    float throatZ;
    float lavaZ;
    glm::vec2 low, high; // Actual outline bounds.
    float minimumZ;
    int pitIndex;
};

// Static board-space bins. Each range addresses only the disks that can light that tile.
struct LavaLightGrid
{
    static constexpr int side = gpu::lavaLightSide;
    static constexpr float reach = 4.f; // In outer pit radii.
    std::array<glm::uvec2, side * side> ranges{};
    std::vector<gpu::LavaLightDisk> disks;

    LavaLightGrid(glm::vec2 halfSize, std::span<const HeatSource> sources);
};

// Appends surface light and upright translucent strips along the cracks of every pit to the renderer's
// level buffer.
void appendLavaGlow(std::vector<BoardVertex>& vertices, std::span<const Pit> pits);
} // namespace vt
