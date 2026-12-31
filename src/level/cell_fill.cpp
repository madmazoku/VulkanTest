#include "level/area_fill.h"
#include "level/board_error.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/mat2x2.hpp>
#include <glm/matrix.hpp>
#include <map>
#include <utility>

namespace vt
{
namespace
{
// Steps to the six neighbours of a cell, counterclockwise.
constexpr std::array<glm::ivec2, 6> neighbors{{glm::ivec2(1, 0), glm::ivec2(0, 1), glm::ivec2(-1, 1),
                                               glm::ivec2(-1, 0), glm::ivec2(0, -1), glm::ivec2(1, -1)}};

// A cell in steps of the lattice, or a corner in thirds of a step. Whole numbers compare exactly.
using Key = std::pair<int, int>;

Key keyOf(glm::ivec2 place)
{
    return {place.x, place.y};
}

// The corner between neighbour k and the next one. It is the centre of the three cells that meet there.
glm::ivec2 cornerOf(glm::ivec2 cell, int k)
{
    return 3 * cell + neighbors[k % 6] + neighbors[(k + 1) % 6];
}

// From -1 to 1.
float randomShare(glm::ivec2 cell)
{
    auto h =
        static_cast<std::uint32_t>(cell.x) * 0x9E3779B1u ^ static_cast<std::uint32_t>(cell.y) * 0x85EBCA77u;
    h = (h ^ h >> 15) * 0x2C1B3C6Du;
    h = (h ^ h >> 12) * 0x297A2D39u;
    h ^= h >> 15;
    return float(h >> 8) / float(1u << 23) - 1.f;
}

class Lattice
{
  public:
    explicit Lattice(float width)
    {
        // Turned, so that no side runs along a line of the floor grid.
        constexpr float turn = .2f, next = turn + glm::two_pi<float>() / 6;
        steps_ = glm::mat2(width * glm::vec2(std::cos(turn), std::sin(turn)),
                           width * glm::vec2(std::cos(next), std::sin(next)));
    }

    glm::vec2 center(glm::ivec2 cell) const
    {
        return steps_ * glm::vec2(cell);
    }
    glm::vec2 corner(glm::ivec2 thirds) const
    {
        return steps_ * (glm::vec2(thirds) / 3.f);
    }
    glm::ivec2 nearestCorner(glm::vec2 p) const
    {
        return glm::ivec2(glm::round(3.f * (glm::inverse(steps_) * p)));
    }

    // Calls visit for every cell with its centre inside the contour.
    template <typename Visit> void visitInside(std::span<const glm::vec2> contour, Visit visit) const
    {
        glm::vec2 low = contour.front(), high = low;
        for (const auto p : contour)
        {
            low = glm::min(low, p);
            high = glm::max(high, p);
        }
        const auto toSteps = glm::inverse(steps_);
        const std::array corners{toSteps * low, toSteps * glm::vec2(high.x, low.y), toSteps * high,
                                 toSteps * glm::vec2(low.x, high.y)};
        const auto first = glm::ivec2(
            glm::floor(glm::min(glm::min(corners[0], corners[1]), glm::min(corners[2], corners[3]))));
        const auto last = glm::ivec2(
            glm::ceil(glm::max(glm::max(corners[0], corners[1]), glm::max(corners[2], corners[3]))));
        for (int y = first.y; y <= last.y; ++y)
            for (int x = first.x; x <= last.x; ++x)
                if (const glm::ivec2 cell(x, y); contourContains(contour, center(cell)))
                    visit(cell);
    }

  private:
    glm::mat2 steps_{1}; // The first two neighbours of the cell in the origin.
};

// Builds the columns of one footprint.
class CellBuilder
{
  public:
    CellBuilder(const Lattice& lattice, const CellSpec& spec, const FilledPlace& place)
        : lattice_(lattice), place_(place)
    {
        std::vector<glm::vec2> outline;
        for (std::size_t i = 0; i + 1 < place.corners.size(); ++i)
        {
            outline.emplace_back(place.rim[place.corners[i]]);
            rimCorners_[keyOf(lattice.nearestCorner(outline.back()))] = i;
        }
        result_.edge.resize(place.rim.size());
        lattice.visitInside(outline,
                            [&](glm::ivec2 cell)
                            {
                                tops_[keyOf(cell)] =
                                    place.height + terrainUnder(cell) + spec.unevenness * randomShare(cell);
                            });
    }

    AreaSurface build()
    {
        result_.highest = tops_.begin()->second;
        for (const auto& [cell, top] : tops_)
        {
            addColumn({cell.first, cell.second}, top);
            result_.highest = std::max(result_.highest, top);
        }
        return std::move(result_);
    }

  private:
    float terrainUnder(glm::ivec2 cell) const
    {
        float sum = place_.ground(lattice_.center(cell));
        for (int k = 0; k < 6; ++k)
            sum += place_.ground(lattice_.corner(cornerOf(cell, k)));
        return sum / 7.f;
    }

    // The floor grid may have moved a corner of the rim by a hair. Columns must meet it exactly.
    glm::vec2 cornerPoint(glm::ivec2 corner) const
    {
        const auto found = rimCorners_.find(keyOf(corner));
        return found == rimCorners_.end() ? lattice_.corner(corner)
                                          : glm::vec2(place_.rim[place_.corners[found->second]]);
    }

    void addColumn(glm::ivec2 cell, float top)
    {
        std::vector<glm::vec3> edge;
        for (int k = 0; k < 6; ++k)
        {
            const auto from = cornerOf(cell, k + 5), to = cornerOf(cell, k);
            const auto neighbor = tops_.find(keyOf(cell + neighbors[k]));
            // The higher one of two columns owns the side between them.
            const bool ownsSide = neighbor == tops_.end() || neighbor->second < top ||
                                  (neighbor->second == top && neighbor->first < keyOf(cell));
            if (place_.top == BoardSurface::Lava && ownsSide)
                result_.cracks.push_back({{cornerPoint(from), top}, {cornerPoint(to), top}});
            if (neighbor == tops_.end())
            {
                const auto corner = rimCorners_.at(keyOf(from));
                for (auto i = place_.corners[corner]; i < place_.corners[corner + 1]; ++i)
                {
                    edge.emplace_back(glm::vec2(place_.rim[i]), top);
                    result_.edge[i] = {top, top};
                }
                continue;
            }
            edge.emplace_back(cornerPoint(from), top);
            if (neighbor->second < top)
            {
                const auto p = cornerPoint(from), q = cornerPoint(to);
                SurfacePatch side{.surface = sideSurface(place_.level), .triangles = {}};
                side.quad({p, neighbor->second}, {q, neighbor->second}, {q, top}, {p, top});
                result_.patches.push_back(std::move(side));
            }
        }
        SurfacePatch cap{.surface = place_.top, .triangles = {}};
        const glm::vec3 center(lattice_.center(cell), top);
        for (std::size_t i = 0; i < edge.size(); ++i)
            // The shader finds the edge of the top by the distance from the first corner.
            cap.triangles.push_back({center, edge[i], edge[(i + 1) % edge.size()]});
        result_.patches.push_back(std::move(cap));
    }

    const Lattice& lattice_;
    const FilledPlace& place_;
    std::map<Key, std::size_t> rimCorners_; // Their numbers in the contour.
    std::map<Key, float> tops_;
    AreaSurface result_;
};

class CellFill final : public AreaFill
{
  public:
    explicit CellFill(const CellSpec& spec) : spec_(spec), lattice_(spec.width) {}

    std::vector<std::vector<glm::vec2>> footprint(std::span<const glm::vec2> contour) const override
    {
        std::map<Key, glm::ivec2> cells;
        lattice_.visitInside(contour,
                             [&](glm::ivec2 cell)
                             {
                                 if (fits(cell, contour))
                                     cells[keyOf(cell)] = cell;
                             });
        // Sides without a column behind them, from corner to corner. Three cells meet in every corner,
        // so exactly one such side leaves it. Columns inside one contour never enclose a gap.
        std::map<Key, glm::ivec2> next;
        for (const auto& [key, cell] : cells)
            for (int k = 0; k < 6; ++k)
                if (!cells.contains(keyOf(cell + neighbors[k])))
                    next[keyOf(cornerOf(cell, k + 5))] = cornerOf(cell, k);
        std::vector<std::vector<glm::vec2>> loops;
        while (!next.empty())
        {
            auto& loop = loops.emplace_back();
            for (auto side = next.begin(); side != next.end();)
            {
                const auto to = side->second;
                loop.push_back(lattice_.corner(to));
                next.erase(side);
                side = next.find(keyOf(to));
            }
        }
        return loops;
    }

    AreaSurface surface(const FilledPlace& place) const override
    {
        auto result = CellBuilder(lattice_, spec_, place).build();
        // Between columns of rock lava shows. The upright faces close the pit all around.
        if (place.level == SurfaceLevel::Pit && place.top != BoardSurface::Lava)
            addLava(result, place);
        return result;
    }

    HeightRange heights() const override
    {
        return {-spec_.unevenness, spec_.unevenness};
    }

  private:
    bool fits(glm::ivec2 cell, std::span<const glm::vec2> contour) const
    {
        constexpr float clearance = 1.e-4f;
        std::array<glm::vec2, 6> corners;
        for (int k = 0; k < 6; ++k)
            corners[k] = lattice_.corner(cornerOf(cell, k));
        if (!contourContains(contour, corners[0]))
            return false;
        const auto center = lattice_.center(cell);
        const float reach = glm::distance(center, corners[0]) + clearance;
        for (std::size_t i = 0; i < contour.size(); ++i)
        {
            const Segment2 side{contour[i], contour[(i + 1) % contour.size()]};
            if (distanceTo(center, side) > reach)
                continue;
            for (int k = 0; k < 6; ++k)
                if (distanceTo(side, Segment2{corners[k], corners[(k + 1) % 6]}) < clearance)
                    return false;
        }
        return true;
    }

    CellSpec spec_;
    Lattice lattice_;
};
} // namespace

std::shared_ptr<const AreaFill> cellFill(const CellSpec& spec)
{
    constexpr float narrowest = .2f; // Thinner columns would only cost triangles.
    if (!(std::isfinite(spec.width) && spec.width >= narrowest && std::isfinite(spec.unevenness) &&
          spec.unevenness >= 0))
        throw BoardError("Columns need a width of at least 0.2 and a valid unevenness");
    return std::make_shared<const CellFill>(spec);
}

SurfaceMaterial columnBasalt(SurfaceLevel level, const CellSpec& cells)
{
    SurfaceMaterial material{
        .contact = {.55f, .40f, .012f, .45f}, .grain = .08f, .color = {.25f, .25f, .28f}};
    material.solidFinish = SolidFinish::Basalt;
    material.level = level;
    material.fill = cellFill(cells);
    return material;
}
} // namespace vt
