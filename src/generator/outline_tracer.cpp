#include "generator/outline_tracer.h"
#include <array>
#include <utility>

namespace vt
{
namespace
{
class OutlineTracer
{
  public:
    OutlineTracer(glm::ivec2 size, std::vector<float> values)
        : size_(size), values_(std::move(values)), next_(2 * values_.size(), -1)
    {
    }

    std::vector<std::vector<glm::vec2>> trace()
    {
        for (int y = 0; y + 1 < size_.y; ++y)
            for (int x = 0; x + 1 < size_.x; ++x)
                crossCell(x, y);
        std::vector<std::vector<glm::vec2>> outlines;
        for (std::size_t first = 0; first < next_.size(); ++first)
        {
            if (next_[first] < 0)
                continue;
            auto& outline = outlines.emplace_back();
            for (int edge = int(first); next_[edge] >= 0; edge = std::exchange(next_[edge], -1))
                outline.push_back(crossing(edge));
        }
        return outlines;
    }

  private:
    // Edges are numbered by their first node: even towards +X, odd towards +Y.
    void crossCell(int x, int y)
    {
        const int node = y * size_.x + x;
        // Counterclockwise. Edge i joins corners i and i + 1.
        const std::array<int, 4> corners{node, node + 1, node + size_.x + 1, node + size_.x};
        const std::array<int, 4> edges{2 * node, 2 * (node + 1) + 1, 2 * (node + size_.x), 2 * node + 1};
        const auto inside = [&](int i) { return values_[corners[i % 4]] > 0; };
        float sum = 0;
        for (const int corner : corners)
            sum += values_[corner];
        // When both diagonals cross, the middle tells which two corners are connected.
        const int turn = sum > 0 ? 1 : 3;
        for (int i = 0; i < 4; ++i)
        {
            if (!inside(i) || inside(i + 1))
                continue;
            int entry = (i + turn) % 4;
            while (inside(entry) || !inside(entry + 1))
                entry = (entry + turn) % 4;
            next_[edges[i]] = edges[entry];
        }
    }

    glm::vec2 crossing(int edge) const
    {
        const int node = edge / 2;
        const float a = values_[node], b = values_[edge % 2 ? node + size_.x : node + 1];
        glm::vec2 point(node % size_.x, node / size_.x);
        point[edge % 2] += a / (a - b);
        return point;
    }

    glm::ivec2 size_;
    std::vector<float> values_;
    std::vector<int> next_; // The edge that the outline crosses after this one.
};
} // namespace

std::vector<std::vector<glm::vec2>> traceOutlines(glm::ivec2 size, std::vector<float> values)
{
    return OutlineTracer(size, std::move(values)).trace();
}
} // namespace vt
