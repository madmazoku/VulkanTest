#include "render/shape_buffer.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <vector>

namespace vt
{
namespace
{
void sphere(std::vector<BoardVertex>& v)
{
    constexpr int rows = 32, columns = 48;
    auto point = [](int row, int col)
    {
        const float phi = glm::pi<float>() * float(row) / rows;
        const float theta = glm::two_pi<float>() * float(col) / columns;
        return glm::vec3(std::sin(phi) * std::cos(theta), std::sin(phi) * std::sin(theta), std::cos(phi));
    };
    for (int y = 0; y < rows; ++y)
    {
        for (int x = 0; x < columns; ++x)
        {
            const auto a = point(y, x), b = point(y + 1, x);
            const auto c = point(y + 1, x + 1), d = point(y, x + 1);
            for (auto p : {a, b, c, a, c, d})
                v.push_back({p, p});
        }
    }
}

void beaconColumn(std::vector<BoardVertex>& v)
{
    constexpr int sides = 32;
    for (int i = 0; i < sides; ++i)
    {
        const float a = glm::two_pi<float>() * float(i) / sides;
        const float b = glm::two_pi<float>() * float(i + 1) / sides;
        const glm::vec2 p{std::cos(a), std::sin(a)}, q{std::cos(b), std::sin(b)};
        const glm::vec3 nP = glm::normalize(glm::vec3(p, .5f));
        const glm::vec3 nQ = glm::normalize(glm::vec3(q, .5f));
        const BoardVertex bottomP{{p, 0}, nP, 1, {0, 0}}, bottomQ{{q, 0}, nQ, 1, {0, 0}};
        const BoardVertex topP{{p * .50f, 1}, nP, 0, {0, 0}}, topQ{{q * .50f, 1}, nQ, 0, {0, 0}};
        for (const auto& vertex : {bottomP, bottomQ, topQ, bottomP, topQ, topP})
            v.push_back(vertex);
        // Add a radial base disk tagged with uv.y = 1 so the pillar never looks hollow from above.
        const glm::vec3 upNormal{0, 0, 1};
        v.push_back({{0, 0, .01f}, upNormal, 1, {0, 1}});
        v.push_back({{p, .01f}, upNormal, 1, {1, 1}});
        v.push_back({{q, .01f}, upNormal, 1, {1, 1}});
    }
}
} // namespace

ShapeBuffer::ShapeBuffer(const boardvk::GraphicsDevice& gpu)
{
    std::vector<BoardVertex> geometry;
    const auto append = [&](auto generate)
    {
        const auto first = static_cast<std::uint32_t>(geometry.size());
        generate(geometry);
        return BoardDrawRange{first, static_cast<std::uint32_t>(geometry.size()) - first};
    };
    ball_ = append(sphere);
    beacon_ = append(beaconColumn);
    const auto bytes = geometry.size() * sizeof(BoardVertex);
    vertices_ = boardvk::Buffer(gpu, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    std::memcpy(vertices_.map().data(), geometry.data(), bytes);
}

void ShapeBuffer::bindVertices(VkCommandBuffer commands) const
{
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(commands, 0, 1, &vertices_.get(), &offset);
}
} // namespace vt
