#include "board/wall_mesh.h"
#include "board/fillet.h"
#include "board/wall_footprint.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vector_relational.hpp>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>

namespace vt
{
namespace
{
constexpr glm::vec4 up{0, 0, 1, 0};
constexpr float frameBottom = -.8f;

// A vertical section of a wall: the fillet from the floor to the upright face, then the rounded crown.
constexpr int footSteps = bankSteps, crownSteps = 4;
constexpr int crownStart = footSteps + 1;
constexpr int profileEnd = crownStart + crownSteps;
using Profile = std::array<BankPoint, profileEnd + 1>;

float cross(glm::vec2 u, glm::vec2 v)
{
    return u.x * v.y - u.y * v.x;
}

// Converging normals inside a tight junction must stop before their offset curves cross.
float reachLimit(WallPoint a, WallPoint b)
{
    const float turn = cross(a.normal, b.normal);
    if (std::abs(turn) < 1.e-6f)
        return 1.f;
    const auto edge = b.position - a.position;
    const float alongA = cross(edge, b.normal) / turn, alongB = cross(edge, a.normal) / turn;
    return alongA > 0 && alongB > 0 ? .82f * alongA : 1.f;
}

// Whether the point lies inside an odd number of closed loops.
bool enclosed(glm::vec2 p, std::span<const Segment2> loops)
{
    bool inside = false;
    for (const auto& [a, b] : loops)
        if ((a.y > p.y) != (b.y > p.y) && glm::mix(a.x, b.x, (p.y - a.y) / (b.y - a.y)) > p.x)
            inside = !inside;
    return inside;
}

struct Crossing
{
    glm::vec2 place;
    float alongFirst, alongSecond; // As shares of the segments.
};

std::optional<Crossing> crossingOf(const Segment2& first, const Segment2& second)
{
    constexpr float tolerance = 1.e-5f; // A corner may lie exactly on the other segment.
    const auto u = first.b - first.a, v = second.b - second.a, between = second.a - first.a;
    const float turn = cross(u, v);
    if (turn == 0)
        return {};
    const float s = cross(between, v) / turn, t = cross(between, u) / turn;
    if (std::min(s, t) < -tolerance || std::max(s, t) > 1 + tolerance)
        return {};
    return Crossing{first.a + s * u, s, t};
}

class WallBuilder
{
  public:
    WallBuilder(const LevelLayout& level, MeshBuilder mesh, const GroundHeight& floorHeight)
        : mesh_(std::move(mesh)), firstVertex_(mesh_.vertices.size()), halfSize_(level.halfSize),
          frameMaterial_(level.frameMaterial), height_(level.wallHeight), bank_(level, floorHeight)
    {
    }

    void add(const WallFootprint& body)
    {
        mesh_.indices.clear(); // Bodies that touch keep their own normals.
        faces_.emplace_back();
        result_.buried.emplace_back();
        for (const auto& [a, b, c] : body.top)
            triangle({BoardSurface::WallTop, body.material}, {{a, height_}, up}, {{b, height_}, up},
                     {{c, height_}, up});
        for (const auto& contour : body.contours)
            addSides(contour, body.material);
    }

    WallMesh finish()
    {
        for (std::size_t body = 0; body < faces_.size(); ++body)
            for (const auto& face : faces_[body])
                if (face.a != face.b && clipSegment(face, halfSize_))
                    traceExposed(body, face);
        return std::move(result_);
    }

  private:
    void addSides(const WallContour& contour, BoardMaterial material)
    {
        const auto edges = makeEdges(contour);
        const auto profiles = makeProfiles(contour, edges);
        for (std::size_t i = 0; i < profiles.size(); ++i)
        {
            const auto& a = profiles[i];
            const auto next = (i + 1) % profiles.size();
            const auto& b = profiles[next];
            faces_.back().push_back({a[footSteps].p, b[footSteps].p});
            const int skirt = contour.exterior ? footSteps : 1;
            result_.buried.back().push_back({a[skirt].p, b[skirt].p});
            const SurfaceStyle style{surfaceAt(.5f * glm::vec2(a[profileEnd].p + b[profileEnd].p), material),
                                     material};
            const bool overPit = !contour.exterior && bank_.nearPit(faces_.back().back());
            if (overPit)
            {
                addBank(style, bank_.sectionsBetween(edges[i], edges[next]));
                addDeepFace(style, a[crownStart], b[crownStart]);
            }
            for (int j = overPit ? crownStart : contour.exterior ? footSteps : 0; j < profileEnd - 1; ++j)
            {
                triangle(style, a[j], b[j], b[j + 1]);
                triangle(style, a[j], b[j + 1], a[j + 1]);
            }
            stitchCrown(contour, i, style, a[profileEnd - 1], b[profileEnd - 1]);
        }
    }

    // The ground beside a face, and the upright cut where it ends above a pit.
    void addBank(SurfaceStyle style, const std::vector<BankSection>& sections)
    {
        for (const auto& section : sections)
            result_.highestFloor = std::max(result_.highestFloor, section.highestFloor);
        for (std::size_t i = 1; i < sections.size(); ++i)
        {
            const auto &a = sections[i - 1], &b = sections[i];
            triangle(style, a.cut, b.cut, b.points[0]);
            triangle(style, a.cut, b.points[0], a.points[0]);
            for (int j = 0; j < bankSteps; ++j)
            {
                triangle(style, a.points[j], b.points[j], b.points[j + 1]);
                triangle(style, a.points[j], b.points[j + 1], a.points[j + 1]);
            }
        }
    }

    // Behind the bank and through the pit, down to the end of the shaft.
    void addDeepFace(SurfaceStyle style, const BankPoint& a, const BankPoint& b)
    {
        const auto below = [](BankPoint point)
        {
            point.p.z = -shaftDepth;
            return point;
        };
        triangle(style, below(a), below(b), b);
        triangle(style, below(a), b, a);
    }

    void triangle(SurfaceStyle style, const BankPoint& a, const BankPoint& b, const BankPoint& c)
    {
        const auto old = mesh_.triangles.size();
        mesh_.triangle(style, a.p, b.p, c.p);
        if (old == mesh_.triangles.size())
            return;
        auto& normals = result_.normals;
        normals.resize(mesh_.vertices.size() - firstVertex_);
        const auto ids = mesh_.triangles.back().vertices;
        normals[ids[0] - firstVertex_] = a.normal;
        normals[ids[1] - firstVertex_] = b.normal;
        normals[ids[2] - firstVertex_] = c.normal;
    }

    BoardSurface surfaceAt(glm::vec2 crown, BoardMaterial material) const
    {
        if (material != frameMaterial_)
            return BoardSurface::InnerWall;
        const auto offset = glm::abs(crown) - halfSize_;
        return std::max(offset.x, offset.y) < -wallCrownRadius ? BoardSurface::InnerWall
                                                               : BoardSurface::Frame;
    }

    // One for every station of the contour.
    std::vector<WallEdge> makeEdges(const WallContour& contour) const
    {
        const auto& stations = contour.stations;
        std::vector<WallEdge> edges;
        for (std::size_t i = 0; i < stations.size(); ++i)
        {
            const auto& p = contour.points[stations[i]];
            const auto& before = contour.points[stations[(i + stations.size() - 1) % stations.size()]];
            const auto& after = contour.points[stations[(i + 1) % stations.size()]];
            constexpr float fullReach = wallFillet + wallCrownRadius;
            const float scale =
                std::min({1.f, reachLimit(p, before) / fullReach, reachLimit(p, after) / fullReach});
            edges.push_back({p.position, scale * p.normal});
        }
        return edges;
    }

    std::vector<Profile> makeProfiles(const WallContour& contour, std::span<const WallEdge> edges)
    {
        std::vector<Profile> profiles(edges.size());
        for (std::size_t i = 0; i < edges.size(); ++i)
        {
            const auto normal = contour.points[contour.stations[i]].normal;
            if (contour.exterior)
                profiles[i][footSteps] = {{edges[i].crown + wallCrownRadius * normal, frameBottom},
                                          {normal, 0, 0}};
            else
            {
                const auto section = bank_.section(edges[i]);
                result_.highestFloor = std::max(result_.highestFloor, section.highestFloor);
                std::ranges::copy(section.points, profiles[i].begin());
            }
            shapeCrown(profiles[i], edges[i], normal);
        }
        return profiles;
    }

    void shapeCrown(Profile& profile, const WallEdge& edge, glm::vec2 normal) const
    {
        for (int j = 0; j <= crownSteps; ++j)
        {
            const auto turn = quarterTurn(j, crownSteps);
            const float s = turn.x, c = turn.y;
            const auto xy = edge.crown + wallCrownRadius * c * edge.offset;
            profile[crownStart + j] = {{xy, height_ - wallCrownRadius * (1 - s)}, {c * normal, s, 0}};
        }
    }

    // Outlines the parts of a face that no wall of another material covers.
    void traceExposed(std::size_t body, const Segment2& face)
    {
        struct Cut
        {
            float along;
            glm::vec2 place;
        };
        std::vector<Cut> cuts{{0, face.a}, {1, face.b}};
        for (std::size_t other = 0; other < faces_.size(); ++other)
            for (const auto& edge : faces_[other])
            {
                if (other == body ||
                    glm::any(glm::lessThan(glm::max(edge.a, edge.b), glm::min(face.a, face.b))) ||
                    glm::any(glm::greaterThan(glm::min(edge.a, edge.b), glm::max(face.a, face.b))))
                    continue;
                // Both faces of a joint must end at exactly the same point, so take them in the same order.
                const bool first = body < other;
                if (const auto crossing = first ? crossingOf(face, edge) : crossingOf(edge, face))
                    cuts.push_back({first ? crossing->alongFirst : crossing->alongSecond, crossing->place});
            }
        std::ranges::sort(cuts, {}, &Cut::along);
        // Look just in front of the face: where two faces coincide, both stay.
        constexpr float clearance = 1.e-4f;
        const auto along = glm::normalize(face.b - face.a);
        const auto outward = clearance * glm::vec2(along.y, -along.x);
        for (std::size_t i = 1; i < cuts.size(); ++i)
        {
            const Segment2 part{cuts[i - 1].place, cuts[i].place};
            const auto before = .5f * (part.a + part.b) + outward;
            bool covered = false;
            for (std::size_t other = 0; other < faces_.size() && !covered; ++other)
                covered = other != body && enclosed(before, faces_[other]);
            if (!covered)
                traceOutline(part);
        }
    }

    void traceOutline(const Segment2& face)
    {
        // Keep only the part inside the four straight visibility boundaries.
        if (const auto edge = clipSegment(face, halfSize_))
        {
            const auto& [u, v] = *edge;
            if (u != v && !(u.x == v.x && std::abs(u.x) == halfSize_.x) &&
                !(u.y == v.y && std::abs(u.y) == halfSize_.y))
                result_.outline.push_back(*edge);
        }
    }

    // Stitches the last narrow band to every original crown edge. No T-junctions reach physics.
    void stitchCrown(const WallContour& contour, std::size_t station, SurfaceStyle style, const BankPoint& a,
                     const BankPoint& b)
    {
        const auto& stations = contour.stations;
        const auto first = stations[station];
        const auto end = station + 1 < stations.size() ? stations[station + 1] : contour.points.size();
        const auto mid = (first + end) / 2;
        const auto top = [&](std::size_t n) -> BankPoint
        { return {{contour.points[n % contour.points.size()].position, height_}, up}; };
        triangle(style, a, b, top(mid));
        for (auto n = first; n < end; ++n)
            triangle(style, n < mid ? a : b, top(n + 1), top(n));
    }

    MeshBuilder mesh_;
    std::size_t firstVertex_;
    glm::vec2 halfSize_;
    BoardMaterial frameMaterial_;
    float height_;
    WallBank bank_;
    WallMesh result_;
    std::vector<std::vector<Segment2>> faces_; // Closed loops along the upright faces of each body.
};
} // namespace

WallMesh buildWalls(const LevelLayout& level, const TerrainSettings& terrain,
                    std::vector<glm::vec3>& vertices, std::vector<BoardMeshTriangle>& triangles,
                    const GroundHeight& floorHeight)
{
    MeshBuilder mesh{.vertices = vertices, .triangles = triangles, .indices = {}, .owner = {BoardPart::Wall}};
    WallBuilder builder(level, std::move(mesh), floorHeight);
    for (const auto& body : buildWallFootprints(level, terrain))
        builder.add(body);
    return builder.finish();
}

void removeBuriedFloor(std::span<const glm::vec3> vertices, std::vector<BoardMeshTriangle>& triangles,
                       std::span<const Segment2> closedOutline, const TriangleGrid& grid)
{
    if (closedOutline.empty())
        return;
    std::vector<std::vector<Segment2>> rows(grid.size().y);
    for (const auto& edge : closedOutline)
    {
        const auto a = grid.cell(edge.a), b = grid.cell(edge.b);
        for (int y = std::min(a.y, b.y); y <= std::max(a.y, b.y); ++y)
            rows[y].push_back(edge);
    }

    // The contours include the parts beyond the frame, so parity also works at the perimeter.
    std::unordered_map<float, std::vector<float>> crossings;
    const auto inside = [&](glm::vec2 p)
    {
        auto [it, first] = crossings.try_emplace(p.y);
        auto& xs = it->second;
        if (first)
        {
            for (const auto& [a, b] : rows[grid.cell(p).y])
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
        const glm::vec2 a(vertices[i]), b(vertices[j]), c(vertices[k]);
        if (!inside((a + b + c) / 3.f))
            return false;
        const auto lo = glm::min(a, glm::min(b, c)), hi = glm::max(a, glm::max(b, c));
        const auto center = .5f * (lo + hi), half = .5f * (hi - lo) + glm::vec2(.00001f);
        const int last = grid.cell(hi).y;
        for (int y = grid.cell(lo).y; y <= last; ++y)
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
    std::erase_if(triangles, hidden);
}
} // namespace vt
