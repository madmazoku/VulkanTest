#include "board/fillet.h"
#include "level/contour.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <limits>
#include <utility>

namespace vt
{
namespace
{
// A circular fillet as tall as the ball acts as a launch ramp.
// Keep the full width but bring the upright face below the ball's centre.
constexpr float footRise = .10f;
constexpr float footSink = .003f; // Hides the seam between the fillet and the floor.

// How every point of the rim moves when the edge of the pit is set back by one metre. Points between two
// corners share the move of both, so the walls stay parallel to their side and never fold.
std::vector<glm::vec2> inwardOffsets(const FilledPlace& place)
{
    const auto& rim = place.rim;
    const auto& corners = place.corners;
    const auto count = corners.size() - 1, points = rim.size();
    const auto corner = [&](std::size_t i) { return glm::vec2(rim[corners[i] % points]); };
    std::vector<glm::vec2> normals;
    for (std::size_t i = 0; i < count; ++i)
        normals.push_back(inwardNormal(corner(i), corner(i + 1)));
    std::vector<glm::vec2> offsets;
    offsets.reserve(points);
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto first = corner(i), last = corner(i + 1);
        const auto firstOffset = cornerOffset(normals[(i + count - 1) % count], normals[i]),
                   lastOffset = cornerOffset(normals[i], normals[(i + 1) % count]);
        for (auto k = corners[i]; k < corners[i + 1]; ++k)
        {
            const float share = glm::distance(first, glm::vec2(rim[k])) / glm::distance(first, last);
            offsets.push_back(glm::mix(firstOffset, lastOffset, share));
        }
    }
    return offsets;
}

// Positive inside.
float depthIn(const AreaOutline& outline, glm::vec2 p)
{
    const float distance = glm::distance(p, nearestOnContour(outline.outline, p));
    return outline.contains(p) ? distance : -distance;
}
} // namespace

glm::vec2 quarterTurn(int step, int steps)
{
    const float angle = glm::half_pi<float>() * step / steps;
    return step == steps ? glm::vec2(1, 0) : glm::vec2(std::sin(angle), std::cos(angle));
}

std::vector<glm::vec3> buildLip(MeshBuilder& mesh, SurfaceStyle style, const FilledPlace& place)
{
    const auto offsets = inwardOffsets(place);
    const auto points = place.rim.size();
    auto upper = place.rim, lower = place.rim;
    constexpr int bands = 8; // Of a quarter of an ellipse.
    for (int band = 1; band <= bands; ++band)
    {
        const float angle = glm::half_pi<float>() * float(band) / bands;
        const float inset = band == bands ? throatInset : throatInset * std::sin(angle);
        const float z = band == bands ? -holeBevelDepth : -holeBevelDepth * (1.f - std::cos(angle));
        for (std::size_t i = 0; i < points; ++i)
        {
            const auto p = glm::vec2(place.rim[i]) + inset * offsets[i];
            lower[i] = {p, z + place.ground(p)};
        }
        for (std::size_t i = 0; i < points; ++i)
        {
            const auto next = (i + 1) % points;
            mesh.quad(style, upper[i], upper[next], lower[next], lower[i]);
        }
        upper = lower;
    }
    return lower;
}

WallBank::WallBank(const LevelLayout& level, const GroundHeight& floorHeight)
    : halfSize_(level.halfSize), floorHeight_(floorHeight)
{
    for (auto& outline : outlinesOf(level, SurfaceLevel::Pit))
    {
        const float inset = outline.fill->roundsEdge() ? throatInset : 0.f;
        pits_.push_back({std::move(outline), inset});
    }
}

BankSection WallBank::section(const WallEdge& edge) const
{
    const float length = glm::length(edge.offset), fullWidth = wallFillet * length;
    const auto outward = edge.offset / length;
    const auto face = edge.crown + wallCrownRadius * edge.offset;
    BankSection result{.cut = {},
                       .points = {},
                       .width = freeWidth(face, outward, fullWidth),
                       .drop = lipAt(face).drop,
                       .highestFloor = -std::numeric_limits<float>::infinity()};
    for (int j = 0; j <= bankSteps; ++j)
    {
        const auto turn = quarterTurn(j, bankSteps);
        float s = turn.x, c = turn.y;
        if ((1 - s) * fullWidth > result.width)
        {
            s = 1 - result.width / fullWidth;
            c = std::sqrt(std::max(0.f, 1 - s * s));
        }
        auto xy = edge.crown + (wallCrownRadius + (1 - s) * wallFillet) * edge.offset;
        // Keep straight runs exactly on the analytic visibility boundary.
        for (int axis = 0; axis < 2; ++axis)
            if (std::abs(std::abs(xy[axis]) - halfSize_[axis]) < .00001f)
                xy[axis] = std::copysign(halfSize_[axis], xy[axis]);
        const auto lip = lipAt(xy);
        const float floor = floorHeight_ ? floorHeight_(glm::clamp(xy, -halfSize_, halfSize_)) : 0.f;
        result.highestFloor = std::max(result.highestFloor, floor);
        const float ground = floor - lip.drop;
        const float rise = result.width > 0 ? (1 - c) * footRise : 0.f;
        // The slopes of the bank and of the edge of the pit add up.
        const auto foot = glm::normalize(glm::vec2(footRise * s, wallFillet * c));
        const auto across = foot.x * lip.normal.z * outward + foot.y * glm::vec2(lip.normal);
        const float level = foot.y * lip.normal.z;
        const auto normal = glm::normalize(glm::vec3(across, level));
        result.points[j] = {{xy, ground + rise - (j == 0 ? footSink : 0.f)}, {normal, level}};
        if (j == 0)
            result.cut = {{xy, ground - footSink}, {outward, 0, 0}};
    }
    return result;
}

bool WallBank::nearPit(const Segment2& face) const
{
    return std::ranges::any_of(pits_,
                               [&](const PitEdge& pit) { return pit.outline.closerThan(wallFillet, face); });
}

std::vector<BankSection> WallBank::sectionsBetween(const WallEdge& first, const WallEdge& last) const
{
    struct Place
    {
        float along;
        BankSection section;
    };
    constexpr float spacing = .05f, finest = .002f; // Of the sections, in metres.
    const float length = glm::distance(first.crown, last.crown);
    const auto at = [&](float t)
    {
        return Place{t,
                     section({glm::mix(first.crown, last.crown, t), glm::mix(first.offset, last.offset, t)})};
    };
    // At the shaft the ground ends at once, so close in on that place.
    const auto apart = [&](const Place& a, const Place& b)
    {
        return length * (b.along - a.along) > finest && (std::abs(a.section.width - b.section.width) > .01f ||
                                                         std::abs(a.section.drop - b.section.drop) > .03f);
    };
    auto previous = at(0);
    std::vector<BankSection> result{previous.section};
    const int count = std::max(1, int(std::ceil(length / spacing)));
    for (int i = 1; i <= count; ++i)
        for (std::vector<Place> ahead{at(i == count ? 1.f : float(i) / float(count))}; !ahead.empty();)
        {
            if (apart(previous, ahead.back()))
            {
                ahead.push_back(at(.5f * (previous.along + ahead.back().along)));
                continue;
            }
            previous = ahead.back();
            result.push_back(previous.section);
            ahead.pop_back();
        }
    return result;
}

// Never more than the full width of a bank.
float WallBank::distanceToShaft(glm::vec2 p) const
{
    float nearest = wallFillet;
    for (const auto& [outline, inset] : pits_)
        if (outline.closerThan(wallFillet, p))
            nearest = std::min(nearest, inset - depthIn(outline, p));
    return nearest;
}

// How far the ground reaches in front of a face.
float WallBank::freeWidth(glm::vec2 face, glm::vec2 outward, float width) const
{
    constexpr float touching = .0005f;
    float free = 0;
    while (free < width)
    {
        const float step = distanceToShaft(face + free * outward);
        if (step < touching)
            return free;
        free += step;
    }
    return width;
}

// The same quarter of an ellipse as in buildLip().
WallBank::Lip WallBank::lipAt(glm::vec2 p) const
{
    for (const auto& [outline, inset] : pits_)
    {
        if (inset == 0 || !outline.contains(p))
            continue;
        const auto inward = p - nearestOnContour(outline.outline, p);
        const float depth = glm::length(inward);
        if (depth >= inset)
            return {holeBevelDepth, {0, 0, 1}};
        if (depth == 0)
            return {};
        const float s = depth / inset, c = std::sqrt(1 - s * s);
        return {holeBevelDepth * (1 - c),
                glm::normalize(glm::vec3(holeBevelDepth * s / depth * inward, inset * c))};
    }
    return {};
}
} // namespace vt
