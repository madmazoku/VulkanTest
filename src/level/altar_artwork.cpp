#include "level/altar_artwork.h"
#include "altar_outline.h"
#include "level/level_definition.h"
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace vt
{
namespace
{
// In radii of the slab.
float arrowReach(AltarKind kind)
{
    switch (kind)
    {
    case AltarKind::Start:
        return gpu::startArrowReach;
    case AltarKind::Goal:
        return gpu::goalArrowReach;
    case AltarKind::Checkpoint:
        break;
    }
    return gpu::checkpointArrowReach;
}

// Same base-level, linear-filtered normalized coordinates and zero level as altarEdge() in GLSL.
bool carvedStone(AltarKind kind, glm::vec2 offset)
{
    constexpr int side = altar_texture::side;
    const auto position = (offset / gpu::altarSpan + .5f) * float(side) - .5f;
    const auto lo = glm::ivec2(glm::floor(position));
    const auto weight = position - glm::vec2(lo);
    if (lo.x < 0 || lo.y < 0 || lo.x + 1 >= side || lo.y + 1 >= side)
        return false;
    const auto at = [&](int x, int y)
    {
        const auto pixel = altar_texture::pixels[y * side + x];
        return float((pixel >> (8 * static_cast<unsigned>(kind))) & 255u);
    };
    const float bottom = glm::mix(at(lo.x, lo.y), at(lo.x + 1, lo.y), weight.x);
    const float top = glm::mix(at(lo.x, lo.y + 1), at(lo.x + 1, lo.y + 1), weight.x);
    return glm::mix(bottom, top, weight.y) >= 128.f;
}
} // namespace

float AltarArtwork::reach() const
{
    return arrowReach(kind) * radius;
}

std::optional<BoardMaterial> AltarArtwork::materialAt(glm::vec2 offset) const
{
    const float distance = glm::length(offset);
    if (distance >= reach() || !carvedStone(kind, offset / radius))
        return {};
    return cup && distance < cupRadius() ? BoardMaterial::Cup : BoardMaterial::Stone;
}
} // namespace vt
