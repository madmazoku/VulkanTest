#include "view/visibility.h"
#include "board/mesh.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <limits>
#include <map>
#include <utility>

namespace vt
{
namespace
{
glm::dvec2 normalTo(glm::dvec2 v)
{
    return {v.y, -v.x};
}
} // namespace

void FogClock::restart()
{
    ++attempt_;
    steps_ = 0;
}

void FogClock::advance(double seconds, float halfLivesPerSecond)
{
    if (!std::isfinite(seconds) || seconds < 0 || std::isnan(halfLivesPerSecond) || halfLivesPerSecond < 0)
        return;
    instant_ = halfLivesPerSecond == std::numeric_limits<float>::infinity();
    if (!instant_)
    {
        // Once the entire mask has expired, larger jumps only eat into clock precision.
        const double delta = seconds * halfLivesPerSecond * stepsPerHalfLife;
        steps_ += std::min(delta, double(expired));
    }
}

unsigned FogClock::stepsSince(const FogClock& previous) const
{
    if (!sameAttempt(previous) || instant_)
        return expired;
    // Quantize the accumulated time, not each frame. Slow rates must still fade at high FPS.
    const double elapsed = std::floor(steps_) - std::floor(previous.steps_);
    return static_cast<unsigned>(std::clamp(elapsed, 0., double(expired)));
}

VisibilitySystem::VisibilitySystem(const BoardMesh& mesh)
    : VisibilitySystem(mesh.halfSize(), mesh.wallOutline())
{
}

VisibilitySystem::VisibilitySystem(glm::vec2 halfSize, std::span<const MazeSegment> wallOutline)
    : halfSize_(halfSize)
{
    // Adjacent contour edges share an endpoint and therefore an angular event.
    std::map<std::pair<float, float>, std::size_t> index;
    const auto vertex = [&](glm::vec2 p)
    {
        const auto [it, added] = index.try_emplace(std::pair{p.x, p.y}, vertices_.size());
        if (added)
            vertices_.push_back({p, 0});
        return it->second;
    };
    const auto h = halfSize_;
    const glm::vec2 corner[] = {{-h.x, -h.y}, {h.x, -h.y}, h, {-h.x, h.y}};
    for (int i = 0; i < 4; ++i)
        edges_.push_back({vertex(corner[i]), vertex(corner[(i + 1) % 4])});
    for (const auto& wall : wallOutline)
        edges_.push_back({vertex(wall.a), vertex(wall.b)});

    directions_.reserve(vertices_.size());
    sectors_.reserve(vertices_.size());
}

void VisibilitySystem::buildSectors(glm::dvec2 origin)
{
    sectors_.clear();
    directions_.clear();
    for (std::size_t i = 0; i < vertices_.size(); ++i)
    {
        const auto d = vertices_[i].point - origin;
        if (d == glm::dvec2(0))
            return;
        // Both signs of zero must map to the same westward ray at the atan2 cut.
        directions_.push_back({std::atan2(d.y == 0. ? 0. : d.y, d.x), i});
    }
    std::sort(directions_.begin(), directions_.end(),
              [](Direction a, Direction b) { return a.angle < b.angle; });

    double previous = -std::numeric_limits<double>::infinity();
    for (const auto& direction : directions_)
    {
        auto& vertex = vertices_[direction.vertex];
        if (direction.angle > previous)
        {
            sectors_.push_back(
                {vertex.point - origin, {}, std::numeric_limits<double>::infinity(), edges_.size()});
            previous = direction.angle;
        }
        vertex.sector = sectors_.size() - 1;
    }

    // The four corners keep each angular gap below pi. A positive combination
    // of its two bounding rays lies strictly inside, even in a very narrow opening.
    for (std::size_t i = 0; i < sectors_.size(); ++i)
        sectors_[i].sample = sectors_[i].boundary + sectors_[(i + 1) % sectors_.size()].boundary;
}

void VisibilitySystem::findBlockers(glm::dvec2 origin)
{
    // The mesh outline is clipped to the frame and has no crossing edges.
    // The closest edge can only change at an endpoint. Test each edge only
    // in the sectors it spans, without a fixed ray count or a distance cutoff.
    for (std::size_t i = 0; i < edges_.size(); ++i)
    {
        const auto& a = vertices_[edges_[i].a];
        const auto& b = vertices_[edges_[i].b];
        const auto normal = normalTo(b.point - a.point);
        const double numerator = glm::dot(normal, a.point - origin);
        if (numerator == 0)
        {
            if (glm::dot(a.point - origin, b.point - origin) < 0)
            {
                sectors_.clear(); // No unambiguous visible side from the wall itself.
                return;
            }
            continue;
        }
        auto start = a.sector, end = b.sector;
        if (numerator < 0)
            std::swap(start, end);
        for (auto j = start; j != end; j = (j + 1) % sectors_.size())
        {
            auto& sector = sectors_[j];
            const double denominator = glm::dot(normal, sector.sample);
            if (denominator == 0)
                continue;
            const double distance = numerator / denominator;
            if (distance > 0 && distance < sector.distance)
            {
                sector.distance = distance;
                sector.edge = i;
            }
        }
    }
}

void VisibilitySystem::buildPolygon(glm::dvec2 origin)
{
    // At a silhouette, one side of the same ray can see much farther than the
    // other. Keep both intersections instead of smearing the corner by +/- epsilon.
    const auto append = [&](std::size_t edge, std::size_t boundary)
    {
        const auto& a = vertices_[edges_[edge].a];
        const auto& b = vertices_[edges_[edge].b];
        glm::vec2 point;
        if (a.sector == boundary)
            point = a.point;
        else if (b.sector == boundary)
            point = b.point;
        else
        {
            const auto n = normalTo(sectors_[boundary].boundary);
            const double t = glm::dot(n, origin - a.point) / glm::dot(n, b.point - a.point);
            point = a.point + std::clamp(t, 0., 1.) * (b.point - a.point);
        }
        if (polygon_.empty() || polygon_.back() != point)
            polygon_.push_back(point);
    };
    auto previous = sectors_.back().edge;
    for (std::size_t i = 0; i < sectors_.size(); ++i)
    {
        const auto current = sectors_[i].edge;
        if (previous == edges_.size() || current == edges_.size())
        {
            polygon_.clear();
            return;
        }
        if (previous != current)
        {
            append(previous, i);
            append(current, i);
            previous = current;
        }
    }
}

VisibilityFrame VisibilitySystem::update(glm::vec2 origin, FogClock clock)
{
    if (!polygon_.empty() && origin == lastOrigin_)
        return {origin, polygon_, clock};

    polygon_.clear();
    lastOrigin_ = origin;
    if (glm::all(glm::lessThan(glm::abs(origin), halfSize_)))
    {
        buildSectors(origin);
        if (!sectors_.empty())
            findBlockers(origin);
        if (!sectors_.empty())
            buildPolygon(origin);
    }
    return {origin, polygon_, clock};
}
} // namespace vt
