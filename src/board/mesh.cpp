#include "board/mesh.h"
#include "board/wall_footprint.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/noise.hpp>
#include <glm/matrix.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vector_relational.hpp>
#include <stdexcept>
#include <unordered_map>

#include <utility>

namespace vt
{
namespace
{

constexpr float throatDepth = 3.0f;
constexpr float terrainSpacing = .5f * standardBallRadius;
constexpr float summitRadiusFraction = .42f;
constexpr float apronEndSpan = .08f;
constexpr float apronMainSpan = 1.f - 2.f * apronEndSpan;

// Quintic Hermite weight. Its slope and curvature vanish at both joins.
float smootherStep(float t)
{
    t = glm::clamp(t, 0.f, 1.f);
    return t * t * t * (t * (6.f * t - 15.f) + 10.f);
}

// Sample a world-aligned height grid. Extra vertices used to cut openings interpolate
// the same field; the size of the arena and the distribution of holes cannot rescale it.
class LocalRelief
{
  public:
    LocalRelief(const LevelDefinition& level, std::span<const AltarSite> sites)
    {
        if (level.terrain.relief == 0)
            return;
        origin_ = glm::ivec2(glm::floor(-level.halfSize / terrainSpacing));
        size_ = glm::ivec2(glm::ceil(level.halfSize / terrainSpacing)) - origin_ + 1;
        const auto seed = level.floorPatternSeed.value_or(0);
        const glm::vec2 offset = glm::vec2(23.7f, 51.3f) + glm::vec2(seed & 65535u, seed >> 16) / 193.f;
        const float wavelength = level.terrain.scale * standardBallRadius;
        const float amplitude = level.terrain.amplitude();
        heights_.reserve(std::size_t(size_.x) * size_.y);
        for (int y = 0; y < size_.y; ++y)
            for (int x = 0; x < size_.x; ++x)
            {
                const glm::vec2 p = glm::vec2(origin_ + glm::ivec2(x, y)) * terrainSpacing;
                const float n = glm::clamp(glm::perlin(p / wavelength + offset) / .60f, -1.f, 1.f);
                heights_.push_back(amplitude * n * (1.5f - .5f * n * n));
            }

        for (const auto& site : sites)
            pads_.push_back(fitPad(site, level.terrain.relief));
        if (!pads_.empty())
        {
            joinNearbyPads();
            // The diagonal of one grid cell protects all triangles touching a
            // cut, including narrow ones beside a nearly tangent grid line.
            for (const auto& pad : pads_)
                blend(pad, collar, fadeWidth);
            return;
        }

        // Unraised test and custom levels keep their original hill and cup.
        std::vector<Pad> flat;
        const auto addPad = [&](glm::vec2 center, float radius)
        {
            if (radius > 0)
                flat.push_back({center, radius, rawHeight(center)});
        };
        addPad(level.start, summitRadiusFraction * level.startRadius);
        addPad(level.goal, level.goalRadius);
        for (const auto& pad : level.checkpoints)
            addPad(pad.center, pad.radius);
        for (const auto& pad : flat)
            blend(pad, 0, 2.f * standardBallRadius);
    }

    float height(glm::vec2 p) const
    {
        for (const auto& pad : pads_)
        {
            const auto delta = p - pad.center;
            const float distance = glm::length(delta);
            if (distance < pad.radius)
            {
                const float t = (distance - pad.rim) / (pad.radius - pad.rim);
                return pad.elevation + glm::dot(pad.slope, delta) * smootherStep(t);
            }
        }
        return rawHeight(p);
    }

  private:
    struct Pad
    {
        glm::vec2 center;
        float radius, elevation;
        glm::vec2 slope{0};
        float rim = 0;
    };
    std::vector<Pad> pads_;
    static constexpr float collar = glm::root_two<float>() * terrainSpacing;
    static constexpr float fadeWidth = 3.f * standardBallRadius;

    Pad fitPad(const AltarSite& site, float relief) const
    {
        // Sample the untouched cut at equal arc lengths. The grid adds extra
        // vertices to some chords, so averaging mesh vertices would bias the fit.
        constexpr int samples = 128;
        const float cut = site.socketRadius();
        float sum = 0;
        glm::vec2 moment(0);
        for (int i = 0; i < samples / 2; ++i)
        {
            const float angle = glm::two_pi<float>() * i / samples;
            const glm::vec2 direction(std::cos(angle), std::sin(angle));
            const float a = rawHeight(site.center + cut * direction);
            const float b = rawHeight(site.center - cut * direction);
            sum += a + b;
            moment += (a - b) * direction;
        }

        // Least-squares plane on a circle. Opposite samples cancel the offset
        // and each direction component has mean square 1/2.
        auto slope = moment * (2.f / (samples * cut));

        // Reserve the stone rise on the downhill side. A 32% grade across
        // the main span leaves headroom under 20 degrees on the actual faces.
        // Scale the available tilt with relief so doubling relief doubles it.
        constexpr float grade = .32f;
        const float run = apronMainSpan * AltarSite::apronWidth * site.radius;
        const float limit = (grade * run - site.rise()) / cut * (.5f * relief);
        const float steepness = glm::length(slope);
        if (steepness > limit)
            slope *= limit / steepness;
        return {site.center, cut, sum / samples, slope, site.rim * site.radius};
    }

    void joinNearbyPads()
    {
        // If one approach would run into another cut, fit one common
        // plane. Otherwise the last site could create a cliff at the first.
        std::vector<bool> fitted(pads_.size());
        for (std::size_t i = 0; i < pads_.size(); ++i)
        {
            if (fitted[i])
                continue;
            std::vector<std::size_t> group{i};
            fitted[i] = true;
            for (std::size_t k = 0; k < group.size(); ++k)
            {
                const auto& a = pads_[group[k]];
                for (std::size_t j = i + 1; j < pads_.size(); ++j)
                {
                    const auto& b = pads_[j];
                    if (!fitted[j] &&
                        glm::distance(a.center, b.center) < a.radius + b.radius + 2 * collar + fadeWidth)
                    {
                        group.push_back(j);
                        fitted[j] = true;
                    }
                }
            }
            if (group.size() == 1)
                continue;
            glm::vec2 center(0), slope(0);
            float z = 0;
            for (auto k : group)
            {
                center += pads_[k].center;
                slope += pads_[k].slope;
                z += pads_[k].elevation;
            }
            center /= float(group.size());
            slope /= float(group.size());
            for (auto k : group)
            {
                pads_[k].slope = slope;
                pads_[k].elevation = z / float(group.size()) + glm::dot(slope, pads_[k].center - center);
            }
        }
    }

    void blend(const Pad& pad, float margin, float width)
    {
        const float reach = pad.radius + margin + width;
        const auto lo =
            glm::max(glm::ivec2(0), glm::ivec2(glm::ceil((pad.center - reach) / terrainSpacing)) - origin_);
        const auto hi =
            glm::min(size_ - 1, glm::ivec2(glm::floor((pad.center + reach) / terrainSpacing)) - origin_);
        for (int y = lo.y; y <= hi.y; ++y)
            for (int x = lo.x; x <= hi.x; ++x)
            {
                const auto delta = glm::vec2(origin_ + glm::ivec2(x, y)) * terrainSpacing - pad.center;
                const float t = (glm::length(delta) - pad.radius - margin) / width;
                const float weight = pad.rim > 0 ? smootherStep(t) : glm::smoothstep(0.f, 1.f, t);
                auto& z = heights_[std::size_t(y) * size_.x + x];
                z = glm::mix(pad.elevation + glm::dot(pad.slope, delta), z, weight);
            }
    }
    float rawHeight(glm::vec2 p) const
    {
        if (heights_.empty())
            return 0;
        const glm::vec2 grid =
            glm::clamp(p / terrainSpacing - glm::vec2(origin_), glm::vec2(0), glm::vec2(size_ - 1));
        const glm::ivec2 cell = glm::min(glm::ivec2(grid), size_ - 2);
        const glm::vec2 f = grid - glm::vec2(cell);
        const auto i = std::size_t(cell.y) * size_.x + cell.x;
        // The floor quad has a lower-left to upper-right diagonal. Samples
        // inserted by a cut must stay on that exact triangle, not a bilinear patch.
        const float a = heights_[i], b = heights_[i + 1], c = heights_[i + size_.x + 1],
                    d = heights_[i + size_.x];
        return f.x >= f.y ? a + f.x * (b - a) + f.y * (c - b) : a + f.y * (d - a) + f.x * (c - d);
    }

    glm::ivec2 origin_{0}, size_{0};
    std::vector<float> heights_;
};

float routeHeight(const LevelDefinition& level, glm::vec2 p)
{
    const float start = glm::distance(p, level.start) / level.startRadius;
    const float goal = glm::distance(p, level.goal) / level.goalRadius;
    const float bowl = std::max(0.f, 1.f - goal * goal);
    return level.startHeight * (1 - glm::smoothstep(summitRadiusFraction, 1.f, start)) -
           level.goalDepth * bowl * bowl;
}

// The same final vertex heights feed collision, decals, camera queries and both render passes.
float shapeFloor(const LevelDefinition& level, std::span<const AltarSite> sites,
                 std::span<glm::vec3> vertices, std::span<BoardMeshTriangle> triangles)
{
    const LocalRelief relief(level, sites);
    std::vector<float> featureHeight(vertices.size());
    for (std::size_t i = 0; i < vertices.size(); ++i)
    {
        auto& v = vertices[i];
        // Only the floor and its rounded lip follow the terrain. The shaft base and lava
        // share absolute elevations across the level. Perimeter walls are built afterwards.
        if (v.z < -holeBevelDepth)
            continue;
        const float route = routeHeight(level, v);
        featureHeight[i] = v.z > 0 ? v.z : route;
        v.z += relief.height(v) + route;
    }
    float maxGradient = 0;
    for (auto& tri : triangles)
    {
        const auto [a, b, c] = tri.vertices;
        tri.normal = glm::normalize(glm::cross(vertices[b] - vertices[a], vertices[c] - vertices[a]));
        if (tri.surface == BoardSurface::Floor && featureHeight[a] == 0 && featureHeight[b] == 0 &&
            featureHeight[c] == 0)
            maxGradient = std::max(maxGradient, glm::length(glm::vec2(tri.normal)) / tri.normal.z);
    }
    return glm::degrees(std::atan(maxGradient));
}

struct PointHash
{
    std::size_t operator()(const glm::vec3& p) const noexcept
    {
        const std::hash<float> hash;
        return (hash(p.x) * 73856093u ^ hash(p.y) * 19349663u ^ hash(p.z) * 83492791u);
    }
};

struct MeshBuilder
{
    std::vector<glm::vec3>& vertices;
    std::vector<BoardMeshTriangle>& triangles;
    std::unordered_map<glm::vec3, std::uint32_t, PointHash> indices;

    std::uint32_t index(glm::vec3 position)
    {
        auto [entry, inserted] = indices.try_emplace(position, static_cast<std::uint32_t>(vertices.size()));
        if (inserted)
            vertices.push_back(position);
        return entry->second;
    }

    void triangle(BoardSurface surface, glm::vec3 a, glm::vec3 b, glm::vec3 c)
    {
        const auto cross = glm::cross(b - a, c - a);
        const float area = glm::length(cross);
        if (area > 0)
            triangles.push_back({{index(a), index(b), index(c)}, cross / area, surface});
    }

    void quad(BoardSurface surface, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d)
    {
        triangle(surface, a, b, c);
        triangle(surface, a, c, d);
    }

    void shaftSegment(glm::vec2 a, glm::vec2 b, glm::vec2 hole)
    {
        const glm::vec2 narrowA = glm::mix(hole, a, throatScale);
        const glm::vec2 narrowB = glm::mix(hole, b, throatScale);
        triangle(BoardSurface::Lava, {hole, lavaHeight}, {narrowA, lavaHeight}, {narrowB, lavaHeight});
        glm::vec3 previousA(a, 0), previousB(b, 0);
        constexpr int lipBands = 8;
        for (int i = 1; i <= lipBands; ++i)
        {
            const float angle = glm::half_pi<float>() * float(i) / lipBands;
            const float scale = i == lipBands ? throatScale : 1.f - (1.f - throatScale) * std::sin(angle);
            const float z = i == lipBands ? -holeBevelDepth : -holeBevelDepth * (1.f - std::cos(angle));
            const glm::vec3 nextA(glm::mix(hole, a, scale), z), nextB(glm::mix(hole, b, scale), z);
            quad(BoardSurface::Hole, previousA, previousB, nextB, nextA);
            previousA = nextA;
            previousB = nextB;
        }
        quad(BoardSurface::Hole, {narrowA, -holeBevelDepth}, {narrowB, -holeBevelDepth},
             {narrowB, -throatDepth}, {narrowA, -throatDepth});
    }
};

struct ProfileVertex
{
    glm::vec3 p;
    glm::vec4 normal; // Ideal profile normal, plus the weight of the floor tangent.
};

struct WallBuilder
{
    MeshBuilder mesh;
    glm::vec2 halfSize;
    std::size_t firstVertex;
    std::vector<glm::vec4>& normals;

    void triangle(BoardSurface surface, const ProfileVertex& a, const ProfileVertex& b,
                  const ProfileVertex& c)
    {
        const auto old = mesh.triangles.size();
        mesh.triangle(surface, a.p, b.p, c.p);
        if (old == mesh.triangles.size())
            return;
        normals.resize(mesh.vertices.size() - firstVertex);
        const auto ids = mesh.triangles.back().vertices;
        normals[ids[0] - firstVertex] = a.normal;
        normals[ids[1] - firstVertex] = b.normal;
        normals[ids[2] - firstVertex] = c.normal;
    }

    BoardSurface surfaceAt(glm::vec2 crown) const
    {
        const auto offset = glm::abs(crown) - halfSize;
        if (std::max(offset.x, offset.y) < -MazeLayout::crownRadius)
            return BoardSurface::InnerWall;
        if (offset.x > offset.y)
            return crown.x < 0 ? BoardSurface::West : BoardSurface::East;
        return crown.y < 0 ? BoardSurface::South : BoardSurface::North;
    }
};

void buildWalls(WallBuilder& builder, const WallFootprint& footprint, const BoardMesh& floor, bool shaped,
                float height, std::vector<MazeSegment>& outline, std::vector<MazeSegment>& buriedOutline)
{
    constexpr glm::vec4 up{0, 0, 1, 0};
    for (const auto& t : footprint.top)
        builder.triangle(BoardSurface::WallTop, {{t[0], height}, up}, {{t[1], height}, up},
                         {{t[2], height}, up});

    constexpr int footSteps = 5, crownSteps = 4;
    constexpr int last = footSteps + 1 + crownSteps;
    using Profile = std::array<ProfileVertex, last + 1>;
    for (const auto& contour : footprint.contours)
    {
        const auto& stations = contour.stations;
        std::vector<Profile> profiles(stations.size());
        // Converging normals inside a tight junction must stop before their offset curves cross.
        const auto reachLimit = [](WallPoint a, WallPoint b)
        {
            const auto cross = [](glm::vec2 u, glm::vec2 v) { return u.x * v.y - u.y * v.x; };
            const float turn = cross(a.normal, b.normal);
            if (std::abs(turn) < 1.e-6f)
                return 1.f;
            const auto edge = b.position - a.position;
            const float alongA = cross(edge, b.normal) / turn, alongB = cross(edge, a.normal) / turn;
            return alongA > 0 && alongB > 0 ? .82f * alongA : 1.f;
        };
        for (std::size_t i = 0; i < stations.size(); ++i)
        {
            const auto& p = contour.points[stations[i]];
            const auto& before = contour.points[stations[(i + stations.size() - 1) % stations.size()]];
            const auto& after = contour.points[stations[(i + 1) % stations.size()]];
            constexpr float fullReach = MazeLayout::fillet + MazeLayout::crownRadius;
            const float scale =
                std::min({1.f, reachLimit(p, before) / fullReach, reachLimit(p, after) / fullReach});
            auto& profile = profiles[i];
            if (contour.exterior)
            {
                const auto xy = p.position + MazeLayout::crownRadius * p.normal;
                profile[footSteps] = {{xy, -2 * standardBallRadius}, {p.normal, 0, 0}};
            }
            else
            {
                // A circular fillet as tall as the smallest ball acts as a launch ramp.
                // Keep the full width but bring the upright face below the ball's centre.
                constexpr float rise = .10f;
                for (int j = 0; j <= footSteps; ++j)
                {
                    const float angle = glm::half_pi<float>() * j / footSteps;
                    const float s = j == footSteps ? 1.f : std::sin(angle),
                                c = j == footSteps ? 0.f : std::cos(angle);
                    auto xy = p.position +
                              scale * (MazeLayout::crownRadius + (1 - s) * MazeLayout::fillet) * p.normal;
                    // Keep straight runs exactly on the analytic visibility boundary.
                    for (int axis = 0; axis < 2; ++axis)
                        if (std::abs(std::abs(xy[axis]) - builder.halfSize[axis]) < .00001f)
                            xy[axis] = std::copysign(builder.halfSize[axis], xy[axis]);
                    const float z =
                        shaped ? floor.floorHeight(glm::clamp(xy, -builder.halfSize, builder.halfSize)) : 0.f;
                    const auto n = glm::normalize(glm::vec2(rise * s, MazeLayout::fillet * c));
                    profile[j] = {{xy, z + (1 - c) * rise - (j == 0 ? .003f : 0.f)},
                                  {n.x * p.normal, n.y, n.y}};
                }
            }
            for (int j = 0; j <= crownSteps; ++j)
            {
                const float angle = glm::half_pi<float>() * j / crownSteps;
                const float s = j == crownSteps ? 1.f : std::sin(angle),
                            c = j == crownSteps ? 0.f : std::cos(angle);
                auto xy = p.position + scale * MazeLayout::crownRadius * c * p.normal;
                profile[footSteps + 1 + j] = {{xy, height - MazeLayout::crownRadius * (1 - s)},
                                              {c * p.normal, s, 0}};
            }
        }
        for (std::size_t i = 0; i < stations.size(); ++i)
        {
            const std::size_t k = (i + 1) % stations.size();
            const auto& a = profiles[i];
            const auto& b = profiles[k];
            // Closed loops give the floor cull the right parity even at a frame junction.
            const int skirt = contour.exterior ? footSteps : 1;
            buriedOutline.push_back({a[skirt].p, b[skirt].p});
            if (!contour.exterior)
            {
                // In an acute join a shortened profile can run into the solid frame.
                // Keep only the part inside the four straight visibility boundaries.
                if (const auto edge = clipSegment({a[footSteps].p, b[footSteps].p}, builder.halfSize))
                {
                    const auto& [u, v] = *edge;
                    if (u != v && !(u.x == v.x && std::abs(u.x) == builder.halfSize.x) &&
                        !(u.y == v.y && std::abs(u.y) == builder.halfSize.y))
                        outline.push_back(*edge);
                }
            }
            const auto surface = builder.surfaceAt(.5f * glm::vec2(a[last].p + b[last].p));
            for (int j = contour.exterior ? footSteps : 0; j < last - 1; ++j)
            {
                builder.triangle(surface, a[j], b[j], b[j + 1]);
                builder.triangle(surface, a[j], b[j + 1], a[j + 1]);
            }
            // Stitch the last narrow band to every original crown edge. No T-junctions reach physics.
            const auto first = stations[i], endIndex = k ? stations[k] : contour.points.size(),
                       mid = (first + endIndex) / 2;
            const auto top = [&](std::size_t n) -> ProfileVertex
            { return {{contour.points[n % contour.points.size()].position, height}, up}; };
            builder.triangle(surface, a[last - 1], b[last - 1], top(mid));
            for (auto n = first; n < endIndex; ++n)
                builder.triangle(surface, n < mid ? a[last - 1] : b[last - 1], top(n + 1), top(n));
        }
    }
}

void sortUnique(std::vector<float>& points)
{
    std::sort(points.begin(), points.end());
    points.erase(std::unique(points.begin(), points.end()), points.end());
}

std::vector<glm::vec2> circleDirections(int sides)
{
    std::vector<glm::vec2> directions;
    directions.reserve(sides);
    for (int i = 0; i < sides; ++i)
    {
        const float a = glm::two_pi<float>() * float(i) / sides;
        directions.emplace_back(std::cos(a), std::sin(a));
    }
    directions[0] = {1, 0};
    directions[sides / 4] = {0, 1};
    directions[sides / 2] = {-1, 0};
    directions[3 * sides / 4] = {0, -1};
    return directions;
}

void insertAltar(MeshBuilder& mesh, const LevelDefinition& level, const AltarSite& site,
                 std::span<const glm::vec2> directions, std::span<const glm::vec2> boundary,
                 std::span<const std::size_t> chords)
{
    const auto sides = directions.size();
    std::vector<glm::vec3> inner(sides, glm::vec3(site.center, site.rise())), outer(sides);
    const auto course = [&](float r, float lift)
    {
        for (std::size_t i = 0; i < sides; ++i)
            outer[i] = {site.center + directions[i] * (site.radius * r), lift};
        for (std::size_t i = 0; i < sides; ++i)
        {
            const auto next = (i + 1) % sides;
            if (inner[i] == inner[next])
                mesh.triangle(BoardSurface::Floor, inner[i], outer[i], outer[next]);
            else
                mesh.quad(BoardSurface::Floor, inner[i], outer[i], outer[next], inner[next]);
        }
        inner.swap(outer);
    };
    // A checkpoint is planar. Sample only the curved parts of the hill and cup.
    // Keep an extra station near the outer lip where the slope flattens out.
    if (site.center == level.start && level.startHeight > 0)
        for (float r : {summitRadiusFraction, .50f, .64f, .80f, .94f, 1.f})
            course(r, site.rise());
    if (site.center == level.goal && level.goalDepth > 0)
        for (float r : {.16f, .35f, .55f, .74f, .90f, .97f, 1.f})
            course(r, site.rise());
    course(site.rim, site.rise());

    // Two short end spans preserve the shallow entry/exit of the quintic.
    // The middle spans have roughly the same pitch as the terrain.
    const int spans =
        std::max(1, int(std::round(apronMainSpan * AltarSite::apronWidth * site.radius / terrainSpacing)));
    for (int i = 0; i <= spans; ++i)
    {
        const float t = glm::mix(apronEndSpan, 1 - apronEndSpan, float(i) / spans);
        course(site.rim + AltarSite::apronWidth * t, site.rise() * (1.f - smootherStep(t)));
    }
    // Zip each final trapezoid to its actual grid intersections.
    for (std::size_t i = 0; i < sides; ++i)
    {
        const auto a = inner[i], b = inner[(i + 1) % sides];
        const auto at = [&](std::size_t j) { return glm::vec3(boundary[j % boundary.size()], 0); };
        auto mid = chords[i];
        for (auto j = mid + 1; j <= chords[i + 1]; ++j)
            if (glm::distance(at(j), .5f * (a + b)) < glm::distance(at(mid), .5f * (a + b)))
                mid = j;
        mesh.triangle(BoardSurface::Floor, a, at(mid), b);
        for (auto j = chords[i]; j < chords[i + 1]; ++j)
            mesh.triangle(BoardSurface::Floor, j < mid ? a : b, at(j), at(j + 1));
    }
}

std::vector<float> floorAxis(const LevelDefinition& level, std::span<const AltarSite> sites, int axis)
{
    const float half = level.halfSize[axis];
    std::vector<float> lines{-half, half};
    if (level.terrain.relief > 0)
    {
        for (int i = int(std::floor(-half / terrainSpacing)) + 1; i * terrainSpacing < half; ++i)
            lines.push_back(i * terrainSpacing);
        sortUnique(lines);
        return lines;
    }
    // Raised platforms carry their own profile. Only legacy hills and bowls
    // need extra samples on the flat background grid.
    const bool hill =
        level.startHeight > 0 && std::ranges::find(sites, level.start, &AltarSite::center) == sites.end();
    const bool bowl =
        level.goalDepth > 0 && std::ranges::find(sites, level.goal, &AltarSite::center) == sites.end();
    for (int i = 1; i * terrainSpacing < 2 * half; ++i)
    {
        const float p = -half + i * terrainSpacing;
        if (((!level.holes.empty() || level.raisedAltars) && i % 5 == 0) ||
            (hill && std::abs(p - level.start[axis]) <= level.startRadius + 2 * terrainSpacing) ||
            (bowl && std::abs(p - level.goal[axis]) <= level.goalRadius + 2 * terrainSpacing))
            lines.push_back(p);
    }
    sortUnique(lines);
    return lines;
}

float snapToLine(float value, const std::vector<float>& axis, float tolerance)
{
    const auto near = std::lower_bound(axis.begin(), axis.end(), value - tolerance);
    return near != axis.end() && std::abs(*near - value) < tolerance ? *near : value;
}

// A terrain triangle is kept intact, lies inside a cut, or
// contains clockwise pieces of the cut boundary. The latter can enclose
// several separate pieces of floor (e.g. between two neighbouring pits).
struct FloorCell
{
    bool covered = false;
    std::vector<MazeSegment> edges;
};

double turn(glm::vec2 a, glm::vec2 b, glm::vec2 c)
{
    return glm::determinant(glm::dmat2(glm::dvec2(b) - glm::dvec2(a), glm::dvec2(c) - glm::dvec2(a)));
}

// Clip only inside the crossed triangle. Prefer empty circumcircles to avoid
// leaving long, extremely narrow triangles between a chord and a grid corner.
void fillPolygon(MeshBuilder& mesh, std::vector<glm::vec2>& points)
{
    while (points.size() >= 3)
    {
        std::size_t ear = points.size();
        int best = -1;
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            const auto a = points[(i + points.size() - 1) % points.size()], b = points[i],
                       c = points[(i + 1) % points.size()];
            const auto area = turn(a, b, c);
            if (area <= 0)
                continue;
            int score = 1;
            for (auto p : points)
            {
                if (p == a || p == b || p == c)
                    continue;
                const double ab = turn(a, b, p), bc = turn(b, c, p), ca = turn(c, a, p);
                if (ab >= 0 && bc >= 0 && ca >= 0)
                {
                    score = -1;
                    break;
                }
                const auto d = [&](glm::vec2 v)
                {
                    const auto q = glm::dvec2(v) - glm::dvec2(p);
                    return glm::dot(q, q);
                };
                if (ab * d(c) + bc * d(a) + ca * d(b) > 0)
                    score = 0;
            }
            if (score > best)
            {
                ear = i;
                best = score;
            }
            if (best > 0)
                break;
        }
        if (ear == points.size())
            throw std::logic_error("Invalid floor contour");
        mesh.triangle(BoardSurface::Floor, {points[(ear + points.size() - 1) % points.size()], 0},
                      {points[ear], 0}, {points[(ear + 1) % points.size()], 0});
        points.erase(points.begin() + ear);
    }
}

void fillCell(MeshBuilder& mesh, FloorCell& cell, glm::vec2 lo, glm::vec2 hi)
{
    auto& edges = cell.edges;
    // Upper triangles start at the opposite corner. In both orientations
    // the three edges run horizontally, vertically, then along the diagonal.
    const std::array corners{lo, glm::vec2(hi.x, lo.y), hi};
    if (edges.empty())
    {
        if (!cell.covered)
            mesh.triangle(BoardSurface::Floor, {lo, 0}, {corners[1], 0}, {hi, 0});
        return;
    }
    const auto along = [&](glm::vec2 p) -> double
    {
        const auto t = (glm::dvec2(p) - glm::dvec2(lo)) / (glm::dvec2(hi) - glm::dvec2(lo));
        if (p.y == lo.y)
            return t.x;
        if (p.x == hi.x)
            return 1 + t.y;
        return 3 - t.x;
    };
    // Join each open cut to the next one on the triangle boundary.
    std::vector<glm::vec2> starts, ends;
    for (auto [a, b] : edges)
    {
        if (std::ranges::none_of(edges, [&](auto e) { return e.b == a; }))
            starts.push_back(a);
        if (std::ranges::none_of(edges, [&](auto e) { return e.a == b; }))
            ends.push_back(b);
    }
    std::ranges::sort(starts, {}, along);
    if (starts.size() != ends.size())
        throw std::logic_error("Unpaired floor cut");
    for (auto p : ends)
    {
        const double from = along(p);
        auto next = std::ranges::upper_bound(starts, from, {}, along);
        const bool wrap = next == starts.end();
        const auto target = wrap ? starts.front() : *next;
        const double to = along(target) + (wrap ? 3 : 0);
        for (int j = int(from) + 1; j < to; ++j)
        {
            edges.push_back({p, corners[j % 3]});
            p = corners[j % 3];
        }
        edges.push_back({p, target});
    }
    std::vector<glm::vec2> loop;
    while (!edges.empty())
    {
        loop.clear();
        auto p = edges.back().a;
        do
        {
            loop.push_back(p);
            auto it = std::ranges::find(edges, p, &MazeSegment::a);
            if (it == edges.end())
                throw std::logic_error("Open floor contour");
            p = it->b;
            *it = edges.back();
            edges.pop_back();
        } while (p != loop.front());
        fillPolygon(mesh, loop);
    }
}

// Subdivide one chord exactly where it crosses the existing terrain grid.
// Both sides of a seam use these very same floats as vertex keys.
struct FloorGrid
{
    const std::vector<float>& xs;
    const std::vector<float>& ys;
    std::vector<std::array<FloorCell, 2>> cells;
    FloorGrid(const std::vector<float>& x, const std::vector<float>& y)
        : xs(x), ys(y), cells((x.size() - 1) * (y.size() - 1))
    {
    }
    auto& at(std::size_t x, std::size_t y)
    {
        return cells[y * (xs.size() - 1) + x];
    }
    static std::size_t index(const std::vector<float>& lines, double p)
    {
        return std::clamp<std::size_t>(std::upper_bound(lines.begin(), lines.end(), p) - lines.begin(), 1,
                                       lines.size() - 1) -
               1;
    }
    void segment(glm::vec2 a, glm::vec2 b, std::vector<glm::vec2>& cut)
    {
        const auto start = cut.size();
        cut.push_back(a);
        for (int axis = 0; axis < 2; ++axis)
        {
            const auto& lines = axis ? ys : xs;
            const auto end = std::max(a[axis], b[axis]);
            for (auto it = std::upper_bound(lines.begin(), lines.end(), std::min(a[axis], b[axis]));
                 it != lines.end() && *it < end; ++it)
            {
                const double t = (double(*it) - a[axis]) / (double(b[axis]) - a[axis]);
                glm::vec2 p = glm::mix(glm::dvec2(a), glm::dvec2(b), t);
                p[axis] = *it;
                if (p != a && p != b)
                    cut.push_back(p);
            }
        }
        auto first = cut.begin() + start;
        std::sort(first, cut.end(),
                  [&](auto u, auto v) { return glm::dot(u - a, b - a) < glm::dot(v - a, b - a); });
        cut.erase(std::unique(first, cut.end()), cut.end());
        for (auto i = start + 1; i < cut.size(); ++i)
        {
            auto& p = cut[i];
            const glm::vec2 corner{snapToLine(p.x, xs, 1.e-5f), snapToLine(p.y, ys, 1.e-5f)};
            if (corner.x != xs[index(xs, corner.x)] || corner.y != ys[index(ys, corner.y)])
                continue;
            // If either crossing hits a corner, merge the two events. Keeping
            // the second one would walk back along a grid edge.
            const auto shares = [&](glm::vec2 v) { return v.x == corner.x || v.y == corner.y; };
            p = corner;
            if (i > start + 1 && shares(cut[i - 1]))
            {
                cut.erase(cut.begin() + i - 1);
                --i;
            }
            if (i + 1 < cut.size() && shares(cut[i + 1]))
                cut.erase(cut.begin() + i + 1);
        }
        // Split the pieces at the original terrain diagonals as well. The
        // two incident faces reuse exactly the same crossing as the rim.
        for (auto i = start; i < cut.size(); ++i)
        {
            const auto u = cut[i], v = i + 1 < cut.size() ? cut[i + 1] : b;
            const auto mid = (glm::dvec2(u) + glm::dvec2(v)) * .5;
            const auto x = index(xs, mid.x), y = index(ys, mid.y);
            const glm::vec2 lo{xs[x], ys[y]}, hi{xs[x + 1], ys[y + 1]};
            auto& pair = at(x, y);
            // A contour endpoint resting on a diagonal must not produce
            // a second point a few ULPs away. Never move a grid crossing.
            const double tolerance = 1.e-5 * glm::distance(lo, hi);
            const auto side = [&](glm::vec2 p)
            {
                const auto value = turn(lo, hi, p);
                const bool interior = p.x != lo.x && p.x != hi.x && p.y != lo.y && p.y != hi.y;
                return interior && std::abs(value) < tolerance ? 0. : value;
            };
            const double du = side(u), dv = side(v);
            if (du * dv < 0)
            {
                const glm::vec2 w = glm::mix(glm::dvec2(u), glm::dvec2(v), du / (du - dv));
                if (w != u && w != v && w != lo && w != hi)
                {
                    pair[du > 0].edges.push_back({w, u});
                    pair[dv > 0].edges.push_back({v, w});
                    cut.insert(cut.begin() + i + 1, w);
                    ++i;
                    continue;
                }
            }
            pair[du + dv > 0].edges.push_back({v, u});
        }
    }

    void cut(MeshBuilder& mesh, glm::vec2 center, float radius, int sides, const AltarSite* site,
             const LevelDefinition& level)
    {
        const auto directions = circleDirections(sides);
        std::vector<glm::vec2> polygon;
        for (const auto d : directions)
        {
            auto p = center + radius * d;
            for (int axis = 0; axis < 2; ++axis)
            {
                const auto& lines = axis ? ys : xs;
                const auto q = snapToLine(p[axis], lines, 1.e-5f);
                // A tangent point must not split just one side of a grid edge.
                if (std::abs(d[axis]) == 1.f && q == lines[index(lines, q)])
                    p[axis] = q - d[axis] * 1.e-5f;
                else
                    p[axis] = q;
            }
            polygon.push_back(p);
        }
        std::vector<glm::vec2> boundary;
        std::vector<std::size_t> chords;
        for (int i = 0; i < sides; ++i)
        {
            chords.push_back(boundary.size());
            segment(polygon[i], polygon[(i + 1) % sides], boundary);
        }
        chords.push_back(boundary.size());
        for (auto y = index(ys, center.y - radius); y <= index(ys, center.y + radius); ++y)
            for (auto x = index(xs, center.x - radius); x <= index(xs, center.x + radius); ++x)
            {
                const glm::vec2 lo{xs[x], ys[y]}, hi{xs[x + 1], ys[y + 1]};
                for (int q = 0; q < 2; ++q)
                {
                    auto& cell = at(x, y)[q];
                    if (!cell.edges.empty())
                        continue;
                    const auto third = q ? glm::vec2(lo.x, hi.y) : glm::vec2(hi.x, lo.y);
                    const glm::vec2 mid = (lo + hi + third) / 3.f;
                    if (glm::distance(mid, center) < radius)
                    {
                        bool inside = true;
                        for (int i = 0; i < sides && inside; ++i)
                            inside = turn(polygon[i], polygon[(i + 1) % sides], mid) > 0;
                        cell.covered |= inside;
                    }
                }
            }
        if (site)
            insertAltar(mesh, level, *site, directions, boundary, chords);
        else
            for (std::size_t i = 0; i < boundary.size(); ++i)
                mesh.shaftSegment(boundary[i], boundary[(i + 1) % boundary.size()], center);
    }
};

void buildFloor(MeshBuilder& mesh, const LevelDefinition& level, std::span<const AltarSite> sites)
{
    auto xs = floorAxis(level, sites, 0), ys = floorAxis(level, sites, 1);
    // A cut needs at least one crossing to avoid a polygon with an interior
    // hole. This is only needed for small custom openings on a coarse flat floor.
    const auto split = [&](glm::vec2 p, float r)
    {
        if (r <= 0)
            return;
        auto contains = [](const std::vector<float>& lines, float center, float radius)
        {
            auto it = std::upper_bound(lines.begin(), lines.end(), center - radius + 1.e-5f);
            return it != lines.end() && *it < center + radius - 1.e-5f;
        };
        if (!contains(xs, p.x, r) && !contains(ys, p.y, r))
            xs.insert(std::lower_bound(xs.begin(), xs.end(), p.x), p.x);
    };
    for (auto hole : level.holes)
        split(hole.center, hole.radius);
    for (auto site : sites)
        split(site.center, site.socketRadius());
    FloorGrid grid(xs, ys);
    mesh.indices.reserve(xs.size() * ys.size() + level.holes.size() * 200);
    for (auto hole : level.holes)
        if (hole.radius > 0)
            grid.cut(mesh, hole.center, hole.radius, 2 * holeCircleHalfSegments, nullptr, level);
    for (const auto& site : sites)
    {
        const int sides =
            4 * std::max(6, int(std::ceil(glm::half_pi<float>() * site.socketRadius() / terrainSpacing)));
        grid.cut(mesh, site.center, site.socketRadius(), sides, &site, level);
    }
    for (std::size_t y = 0; y + 1 < ys.size(); ++y)
        for (std::size_t x = 0; x + 1 < xs.size(); ++x)
        {
            fillCell(mesh, grid.at(x, y)[0], {xs[x], ys[y]}, {xs[x + 1], ys[y + 1]});
            fillCell(mesh, grid.at(x, y)[1], {xs[x + 1], ys[y + 1]}, {xs[x], ys[y]});
        }
}

} // namespace

glm::vec2 surfaceCoordinates(BoardSurface surface, glm::vec3 position)
{
    if (surface == BoardSurface::West || surface == BoardSurface::East)
        return {position.y, position.z};
    if (surface == BoardSurface::North || surface == BoardSurface::South)
        return {position.x, position.z};
    return glm::vec2(position);
}

BoardMaterial baseMaterial(BoardSurface surface)
{
    if (surface == BoardSurface::Floor)
        return BoardMaterial::Smooth;
    if (surface == BoardSurface::Hole || surface == BoardSurface::Lava)
        return BoardMaterial::Hole;
    return BoardMaterial::Border;
}

BoardMesh::BoardMesh(const LevelDefinition& level)
    : maze_(level.maze), halfSize_(level.halfSize), wallHeight_(level.wallHeight), terrain_(level.terrain),
      altars_(level.altars()), raisedAltars_(level.raisedAltars), startHeight_(level.startHeight),
      goalDepth_(level.goalDepth), holes_(level.holes), regions_(level.materialRegions),
      floorPatternSeed_(level.floorPatternSeed), floorPattern_(level)
{
    MeshBuilder mesh{vertices_, triangles_, {}};
    const bool shaped = raisedAltars_ || level.startHeight > 0 || level.goalDepth > 0 || terrain_.relief > 0;
    std::vector<AltarSite> sites;
    if (raisedAltars_)
        for (const auto& site : altars_)
        {
            const float radius = site.socketRadius();
            if (radius <= 0 || glm::any(glm::greaterThanEqual(glm::abs(site.center) + radius, halfSize_)))
                continue;
            if (std::ranges::any_of(holes_,
                                    [&](const auto& hole)
                                    {
                                        return hole.radius > 0 &&
                                               glm::distance(site.center, hole.center) < radius + hole.radius;
                                    }) ||
                std::ranges::any_of(
                    sites, [&](const auto& other)
                    { return glm::distance(site.center, other.center) < radius + other.socketRadius(); }))
                continue;
            sites.push_back(site);
        }
    buildFloor(mesh, level, sites);
    if (shaped)
        maxTerrainSlope_ = shapeFloor(level, sites, vertices_, triangles_);
    const glm::vec2 outer = halfSize_ + boardWallThickness;
    gridHalfSize_ = outer;
    gridSize_ = glm::ivec2(glm::clamp(glm::ceil(2.0f * outer), glm::vec2(1), glm::vec2(128)));
    grid_.resize(std::size_t(gridSize_.x) * gridSize_.y);
    {
        // The wall foot samples the same piecewise-linear floor as the ball.
        if (shaped)
            indexNewTriangles();
        const auto footprint = buildWallFootprint(level);
        WallBuilder walls{{vertices_, triangles_, {}}, halfSize_, vertices_.size(), wallNormals_};
        walls.mesh.indices.reserve(footprint.top.size() * 2);
        std::vector<MazeSegment> buriedOutline;
        buildWalls(walls, footprint, *this, shaped, wallHeight_, wallOutline_, buriedOutline);
        removeBuriedFloor(buriedOutline);
    }
    // A sphere can touch a face or wrap around an exposed edge. Interior seams and
    // concave corners already have covering faces and must not create cylindrical bumps.
    std::unordered_map<std::uint64_t, std::pair<std::size_t, int>> owners;
    owners.reserve(triangles_.size() * 2);
    for (std::size_t i = 0; i < triangles_.size(); ++i)
    {
        auto& tri = triangles_[i];
        for (int e = 0; e < 3; ++e)
        {
            const auto [low, high] = std::minmax(tri.vertices[e], tri.vertices[(e + 1) % 3]);
            const auto key = (std::uint64_t(low) << 32) | high;
            auto [it, first] = owners.try_emplace(key, i, e);
            tri.exposedEdges[e] = first;
            if (first)
                continue;
            auto& adjacent = triangles_[it->second.first];
            const auto edge = vertices_[tri.vertices[(e + 1) % 3]] - vertices_[tri.vertices[e]];
            const bool convex =
                glm::dot(glm::cross(adjacent.normal, tri.normal), edge) < -1e-5f * glm::length(edge);
            adjacent.exposedEdges[it->second.second] = tri.exposedEdges[e] = convex;
        }
    }
    indexNewTriangles();
}

// Keep triangles that cross the wall foot intact, so their exposed portion still has exactly
// the same geometry as the floor used to position the wall. Hidden faces can be dropped whole.
void BoardMesh::removeBuriedFloor(std::span<const MazeSegment> closedOutline)
{
    if (closedOutline.empty())
        return;
    std::vector<std::vector<MazeSegment>> rows(gridSize_.y);
    for (const auto& edge : closedOutline)
    {
        const auto a = cell(edge.a), b = cell(edge.b);
        for (int y = std::min(a.y, b.y); y <= std::max(a.y, b.y); ++y)
            rows[y].push_back(edge);
    }

    // The contours include the parts beyond the frame, so parity also works at perimeter joins.
    std::unordered_map<float, std::vector<float>> crossings;
    const auto inside = [&](glm::vec2 p)
    {
        auto [it, first] = crossings.try_emplace(p.y);
        auto& xs = it->second;
        if (first)
        {
            for (const auto& [a, b] : rows[cell(p).y])
                if ((a.y > p.y) != (b.y > p.y))
                    xs.push_back(glm::mix(a.x, b.x, (p.y - a.y) / (b.y - a.y)));
            std::sort(xs.begin(), xs.end());
        }
        return (std::upper_bound(xs.begin(), xs.end(), p.x) - xs.begin()) % 2 != 0;
    };

    const auto hidden = [&](const BoardMeshTriangle& tri)
    {
        if (tri.surface != BoardSurface::Floor)
            return false;
        const auto [i, j, k] = tri.vertices;
        const glm::vec2 a(vertices_[i]), b(vertices_[j]), c(vertices_[k]);
        if (!inside((a + b + c) / 3.f))
            return false;
        const auto lo = glm::min(a, glm::min(b, c)), hi = glm::max(a, glm::max(b, c));
        const auto center = .5f * (lo + hi), half = .5f * (hi - lo) + glm::vec2(.00001f);
        const int last = cell(hi).y;
        for (int y = cell(lo).y; y <= last; ++y)
            for (const auto& edge : rows[y])
            {
                if (glm::any(glm::lessThan(glm::max(edge.a, edge.b), lo)) ||
                    glm::any(glm::greaterThan(glm::min(edge.a, edge.b), hi)))
                    continue;
                if (clipSegment({edge.a - center, edge.b - center}, half))
                    return false;
            }
        return true;
    };
    if (std::erase_if(triangles_, hidden) > 0)
    {
        bounds_.clear();
        for (auto& bucket : grid_)
            bucket.clear();
    }
}

void BoardMesh::indexNewTriangles()
{
    bounds_.reserve(triangles_.size());
    for (std::size_t i = bounds_.size(); i < triangles_.size(); ++i)
    {
        const auto& triangle = triangles_[i];
        const auto a = vertices_[triangle.vertices[0]];
        const auto b = vertices_[triangle.vertices[1]];
        const auto c = vertices_[triangle.vertices[2]];
        const Bounds bounds{glm::min(a, glm::min(b, c)), glm::max(a, glm::max(b, c))};
        const auto first = cell(glm::vec2(bounds.minimum));
        const auto last = cell(glm::vec2(bounds.maximum));
        for (int y = first.y; y <= last.y; ++y)
            for (int x = first.x; x <= last.x; ++x)
                grid_[cellIndex({x, y})].push_back(static_cast<std::uint32_t>(bounds_.size()));
        bounds_.push_back(bounds);
    }
}

bool BoardMesh::matches(const LevelDefinition& level) const
{
    return maze_ == level.maze && terrain_ == level.terrain && altars_ == level.altars() &&
           raisedAltars_ == level.raisedAltars && startHeight_ == level.startHeight &&
           goalDepth_ == level.goalDepth && halfSize_ == level.halfSize && wallHeight_ == level.wallHeight &&
           holes_ == level.holes && regions_ == level.materialRegions &&
           floorPatternSeed_ == level.floorPatternSeed;
}

const BoardMeshTriangle* BoardMesh::floorTriangle(glm::vec2 p) const
{
    for (auto index : grid_[cellIndex(cell(p))])
    {
        const auto& tri = triangles_[index];
        if (tri.surface != BoardSurface::Floor)
            continue;
        const auto a = vertices_[tri.vertices[0]], b = vertices_[tri.vertices[1]],
                   c = vertices_[tri.vertices[2]];
        const auto side = [&](glm::vec2 v, glm::vec2 w)
        { return (w.x - v.x) * (p.y - v.y) - (w.y - v.y) * (p.x - v.x); };
        if (side(a, b) >= -1e-7f && side(b, c) >= -1e-7f && side(c, a) >= -1e-7f)
            return &tri;
    }
    return nullptr;
}

float BoardMesh::floorHeight(glm::vec2 p) const
{
    const auto* tri = floorTriangle(p);
    if (!tri)
        return 0;
    const auto a = vertices_[tri->vertices[0]];
    return a.z - glm::dot(glm::vec2(tri->normal), p - glm::vec2(a)) / tri->normal.z;
}

glm::vec3 BoardMesh::floorNormal(glm::vec2 p, std::span<const glm::vec3> normals) const
{
    const auto* t = floorTriangle(p);
    if (!t)
        return {0, 0, 1};
    const auto [i, j, k] = t->vertices;
    const glm::vec2 a = vertices_[i], b = glm::vec2(vertices_[j]) - a, c = glm::vec2(vertices_[k]) - a,
                    q = p - a;
    const auto det = [](glm::vec2 u, glm::vec2 v) { return u.x * v.y - u.y * v.x; };
    const float area = det(b, c), u = det(q, c) / area, v = det(b, q) / area;
    return glm::normalize((1 - u - v) * normals[i] + u * normals[j] + v * normals[k]);
}

BoardMaterial BoardMesh::materialAt(BoardSurface surface, glm::vec3 position) const
{
    const glm::vec2 point = surfaceCoordinates(surface, position);
    for (auto region = regions_.rbegin(); region != regions_.rend(); ++region)
        if (region->surface == surface && region->radius > 0 &&
            glm::distance(region->center, point) <= region->radius)
            return region->material;
    const auto& goal = altars_[1];
    if (surface == BoardSurface::Floor && goalDepth_ > 0 &&
        glm::distance(point, goal.center) < goal.radius * cupMaterialRadiusFactor)
        return BoardMaterial::Cup;
    // The altar slab covers generated gravel. board.frag draws the same priority.
    if (surface == BoardSurface::Floor)
        for (const auto& altar : altars_)
            if (altar.radius > 0 && glm::distance(point, altar.center) < altar.rim * altar.radius)
                return BoardMaterial::Smooth;
    if (surface == BoardSurface::Floor && floorPatternSeed_ && floorPattern_.roughAt(point))
        return BoardMaterial::Grip;
    return baseMaterial(surface);
}

bool BoardMesh::clearSmoothFloor(glm::vec2 center, float radius, float gravelMargin) const
{
    const float reach = radius + MazeLayout::fillet;
    if (glm::any(glm::greaterThanEqual(glm::abs(center) + reach, halfSize_)))
        return false;
    for (const auto& hole : holes_)
        if (hole.radius > 0 && glm::distance(center, hole.center) <= hole.radius + radius)
            return false;
    for (const auto& altar : altars_)
        if (altar.radius > 0 && glm::distance(center, altar.center) <= altar.outerRadius() + radius)
            return false;
    for (const auto& region : regions_)
        if (region.surface == BoardSurface::Floor && region.radius > 0 &&
            region.material != BoardMaterial::Smooth &&
            glm::distance(center, region.center) <=
                region.radius + radius + (region.material == BoardMaterial::Grip ? gravelMargin : 0.f))
            return false;
    const float gravelReach = radius + gravelMargin;
    if (floorPatternSeed_ && floorPattern_.roughInBox(center - gravelReach, center + gravelReach))
        return false;
    // The outline follows the upright face, including the curved ends. The foot
    // reaches a further fillet radius into the lawn.
    for (const auto& edge : wallOutline_)
    {
        if (center.y + reach < std::min(edge.a.y, edge.b.y) ||
            center.y - reach > std::max(edge.a.y, edge.b.y))
            continue;
        if (distanceTo(center, edge) <= reach)
            return false;
    }
    return true;
}

glm::ivec2 BoardMesh::cell(glm::vec2 point) const
{
    const glm::vec2 fraction = (point + gridHalfSize_) / (2.0f * gridHalfSize_);
    return glm::ivec2(glm::clamp(fraction * glm::vec2(gridSize_), glm::vec2(0), glm::vec2(gridSize_ - 1)));
}

std::size_t BoardMesh::cellIndex(glm::ivec2 coordinates) const
{
    return std::size_t(coordinates.y) * gridSize_.x + coordinates.x;
}

std::vector<std::uint32_t> BoardMesh::candidates(glm::vec3 start, glm::vec3 end, float radius) const
{
    const auto minimum = glm::min(start, end) - radius;
    const auto maximum = glm::max(start, end) + radius;
    const auto first = cell(glm::vec2(minimum));
    const auto last = cell(glm::vec2(maximum));
    std::vector<std::uint32_t> result;
    for (int y = first.y; y <= last.y; ++y)
        for (int x = first.x; x <= last.x; ++x)
        {
            const auto& triangles = grid_[cellIndex({x, y})];
            for (auto index : triangles)
            {
                const auto& bounds = bounds_[index];
                if (glm::all(glm::greaterThanEqual(bounds.maximum, minimum)) &&
                    glm::all(glm::lessThanEqual(bounds.minimum, maximum)))
                    result.push_back(index);
            }
        }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

} // namespace vt
