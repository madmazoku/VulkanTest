#pragma once

#include "view/board_vertex.h"
#include <cstddef>
#include <span>
#include <vulkan/vulkan.h>

namespace vt
{
// How the pipelines read BoardVertex.
inline constexpr VkVertexInputBindingDescription boardVertexBuffers[] = {
    {0, sizeof(BoardVertex), VK_VERTEX_INPUT_RATE_VERTEX}};
inline constexpr VkVertexInputAttributeDescription boardVertexAttributes[] = {
    {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(BoardVertex, position)},
    {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(BoardVertex, normal)},
    {2, 0, VK_FORMAT_R32_SFLOAT, offsetof(BoardVertex, surfaceWeight)},
    {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(BoardVertex, materialPoint)}};
// Enough for the shadow and contact maps.
inline constexpr auto boardVertexPosition = std::span(boardVertexAttributes).first<1>();
} // namespace vt
