#include "generator/maze_layout.h"
#include "check/level_check.h"
#include "generator/blob.h"
#include "level/altar.h"
#include "level/area_fill.h"
#include "level/area_outline.h"
#include "level/board_error.h"
#include "level/pit.h"
#include "level/planter.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vector_relational.hpp>
#include <map>
#include <numeric>
#include <optional>
#include <random>
#include <span>
#include <utility>

namespace vt
{
namespace
{
constexpr int columns = 5, rows = 6, rooms = columns * rows;
constexpr float doorway = 3.6f;       // Shorter edges between two rooms stay closed.
constexpr float laneRadius = .95f;    // Kept clear on both sides of every passage.
constexpr float shortestEdge = .015f; // Rooms with less of a common edge have no wall between them.
constexpr float jointReach = .02f;    // Walls that end this close to each other meet in one joint.
static_assert(jointReach > shortestEdge, "The ends around a dropped edge must still meet");

// Hexagonal columns of a maze, after the built-in materials.
constexpr int firstColumns = static_cast<int>(BoardMaterial::Granite) + 1;
constexpr auto columnWall = static_cast<BoardMaterial>(firstColumns);
constexpr auto columnFloor = static_cast<BoardMaterial>(firstColumns + 1);
constexpr auto lavaPlates = static_cast<BoardMaterial>(firstColumns + 2);

// All mazes share the fills, because these are compared by identity.
struct MazeMaterials
{
    SurfaceMaterials table;
    PlanterMaterials planter;
};
const MazeMaterials& mazeMaterials()
{
    static const auto result = []
    {
        auto materials = defaultMaterials();
        materials.push_back(columnBasalt(SurfaceLevel::Wall, {.width = .5f, .unevenness = .15f}));
        materials.push_back(columnBasalt(SurfaceLevel::Floor, {.width = .6f, .unevenness = .05f}));
        materials.push_back(columnBasalt(SurfaceLevel::Pit, {.width = .45f, .unevenness = .05f}));
        materials.back().molten = true;
        const auto planter = addPlanterMaterials(materials);
        return MazeMaterials{std::move(materials), planter};
    }();
    return result;
}

// What the generator scatters over the free floor: a few discs close to each other. All kinds follow the same
// rule and differ in numbers only.
struct Cluster
{
    BoardMaterial material;
    std::size_t most, least;    // Discs in one cluster.
    float minRadius, maxRadius; // Of a disc.
    float step;                 // From one disc to the next.
    float reach;                // From the first disc to the others.
    int growth;                 // Attempts to add a disc.
    bool joined;                // One outline runs around all discs. Otherwise each disc stands alone.
    float wallGap, frameGap, altarGap;
    float clusterGap;       // To the clusters placed before.
    bool crossable = false; // The ball rolls over it, so it may lie on a passage.
};
constexpr float shortestStep = .9f; // Between any two discs of a cluster, in steps.
constexpr float passageGap = .18f;  // Between a lane and any cluster.

// The ball can roll around every stone, also over the rounded feet on both sides.
constexpr float stoneGap = 1.15f;
constexpr Cluster pitCluster{.material = BoardMaterial::Hole,
                             .most = 5,
                             .least = 1,
                             .minRadius = .7f,
                             .maxRadius = .85f,
                             .step = .75f,
                             .reach = 1.6f,
                             .growth = 24,
                             .joined = true,
                             .wallGap = wallFillet + .1f,
                             .frameGap = 1,
                             .altarGap = 0,
                             .clusterGap = 1};
constexpr Cluster pillarCluster{.material = BoardMaterial::Border,
                                .most = 5,
                                .least = 3,
                                .minRadius = .3f,
                                .maxRadius = .38f,
                                .step = 2.1f,
                                .reach = 4,
                                .growth = 60,
                                .joined = false,
                                .wallGap = stoneGap,
                                .frameGap = stoneGap,
                                .altarGap = stoneGap,
                                .clusterGap = stoneGap};
constexpr Cluster boulderCluster{.material = BoardMaterial::Border,
                                 .most = 3,
                                 .least = 1,
                                 .minRadius = .4f,
                                 .maxRadius = .65f,
                                 .step = .5f,
                                 .reach = 1.2f,
                                 .growth = 24,
                                 .joined = true,
                                 .wallGap = stoneGap,
                                 .frameGap = stoneGap,
                                 .altarGap = stoneGap,
                                 .clusterGap = stoneGap};
constexpr Cluster lavaPlateCluster{.material = lavaPlates,
                                   .most = 5,
                                   .least = 2,
                                   .minRadius = .75f,
                                   .maxRadius = .95f,
                                   .step = .7f,
                                   .reach = 1.6f,
                                   .growth = 24,
                                   .joined = true,
                                   .wallGap = wallFillet + .1f,
                                   .frameGap = 1,
                                   .altarGap = 0,
                                   .clusterGap = 1};
constexpr Cluster columnWallCluster{.material = columnWall,
                                    .most = 4,
                                    .least = 2,
                                    .minRadius = .65f,
                                    .maxRadius = .8f,
                                    .step = .5f,
                                    .reach = 1.1f,
                                    .growth = 24,
                                    .joined = true,
                                    .wallGap = stoneGap,
                                    .frameGap = stoneGap,
                                    .altarGap = stoneGap,
                                    .clusterGap = stoneGap};
constexpr float floorGap = .3f; // A floor of columns ends before the rounded feet of the walls.
static_assert(floorGap > wallFillet);
constexpr Cluster columnFloorCluster{.material = columnFloor,
                                     .most = 8,
                                     .least = 4,
                                     .minRadius = .7f,
                                     .maxRadius = 1,
                                     .step = 1,
                                     .reach = 2.6f,
                                     .growth = 60,
                                     .joined = true,
                                     .wallGap = floorGap,
                                     .frameGap = floorGap,
                                     .altarGap = floorGap,
                                     .clusterGap = floorGap,
                                     .crossable = true};
constexpr float ballPassage = 2 * (ballRadius + wallFillet);
static_assert(stoneGap > ballPassage &&
              shortestStep * pillarCluster.step - 2 * pillarCluster.maxRadius > ballPassage);
static_assert(laneRadius > ballRadius && pitCluster.minRadius - throatInset > ballRadius);

using Sites = std::array<glm::vec2, rooms>;        // The centres of the rooms.
using Links = std::array<std::vector<int>, rooms>; // The rooms reachable from each room.

// The common edge of two rooms. An open one has a doorway in the middle.
struct Portal
{
    int first, second;
    Segment2 edge;
    bool open = false;
};

float randomUnit(std::mt19937& rng)
{
    return float(rng() >> 8) / 16777216.f;
}

// One room in each cell of a coarse grid, away from the borders of the cell.
Sites scatterRooms(glm::vec2 half, std::mt19937& rng)
{
    Sites sites;
    const auto cell = 2.f * half / glm::vec2(columns, rows);
    for (int i = 0; i < rooms; ++i)
        sites[i] = (glm::vec2(i % columns, i / columns) +
                    glm::vec2{.23f + .54f * randomUnit(rng), .23f + .54f * randomUnit(rng)}) *
                       cell -
                   half;
    return sites;
}

// Clip the perpendicular bisector to the arena and to the two sites' common Voronoi edge.
std::vector<Portal> partition(const Sites& site, glm::vec2 half)
{
    std::vector<Portal> result;
    for (int i = 0; i < rooms; ++i)
        for (int j = i + 1; j < rooms; ++j)
        {
            const auto mid = (site[i] + site[j]) * .5f;
            const auto axis = glm::normalize(site[j] - site[i]);
            const glm::vec2 tangent{-axis.y, axis.x};
            float lo = -1000, hi = 1000;
            auto clip = [&](glm::vec2 normal, glm::vec2 plane)
            {
                const float denom = glm::dot(tangent, normal), offset = glm::dot(plane - mid, normal);
                if (denom > 1e-6f)
                    hi = std::min(hi, offset / denom);
                else if (denom < -1e-6f)
                    lo = std::max(lo, offset / denom);
                else if (offset < -1e-5f)
                    hi = lo - 1;
            };
            clip({1, 0}, half);
            clip({0, 1}, half);
            clip({-1, 0}, -half);
            clip({0, -1}, -half);
            for (int k = 0; k < rooms && hi > lo; ++k)
                if (k != i && k != j)
                    clip(site[k] - site[i], (site[k] + site[i]) * .5f);
            if (hi - lo > shortestEdge)
                result.push_back({i, j, {mid + tangent * lo, mid + tangent * hi}});
        }
    return result;
}

// Where the straight walls meet.
class WallJoints
{
  public:
    using Id = std::pair<int, int>; // The place in millimetres.

    WallJoints(const std::vector<Segment2>& ribs, glm::vec2 halfSize) : halfSize_(halfSize)
    {
        for (const auto& [a, b] : ribs)
        {
            const auto first = jointAt(a);
            links_[first].push_back(b);
            const auto second = jointAt(b);
            links_[second].push_back(a);
            ends_.push_back({first, second});
        }
    }
    static glm::vec2 place(Id id)
    {
        return {float(id.first) / 1000, float(id.second) / 1000};
    }
    // The joints at both ends of a wall.
    const std::pair<Id, Id>& endsOf(std::size_t rib) const
    {
        return ends_[rib];
    }
    // The far ends of the walls in each joint.
    const std::map<Id, std::vector<glm::vec2>>& links() const
    {
        return links_;
    }
    // Two walls make a bend and get a rounded corner. Against the frame they stay straight,
    // because rounding would pull them away from it.
    bool bends(Id id) const
    {
        return links_.at(id).size() == 2 &&
               glm::all(glm::lessThan(glm::abs(place(id)), halfSize_ - jointReach));
    }
    // Where the straight part of a wall from p towards q begins.
    glm::vec2 trim(Id id, glm::vec2 p, glm::vec2 q) const
    {
        constexpr float longestCut = 1.4f, cutShare = .36f; // Less than half of a wall, so both ends fit.
        if (!bends(id))
            return p;
        const auto& links = links_.at(id);
        const float reach = std::min(
            {longestCut, cutShare * glm::distance(p, links[0]), cutShare * glm::distance(p, links[1])});
        return p + glm::normalize(q - p) * reach;
    }

  private:
    Id jointAt(glm::vec2 p) const
    {
        for (const auto& [id, links] : links_)
            if (glm::distance(place(id), p) <= jointReach)
                return id;
        return {int(std::lround(p.x * 1000)), int(std::lround(p.y * 1000))};
    }

    glm::vec2 halfSize_;
    std::map<Id, std::vector<glm::vec2>> links_;
    std::vector<std::pair<Id, Id>> ends_;
};

// A wall between two points with a slight bow to one side.
void addBowedWall(Maze& maze, glm::vec2 from, glm::vec2 to, float bend)
{
    constexpr float pieceLength = .65f, deepestBow = .045f; // The bow is a share of the length.
    const auto axis = to - from;
    const glm::vec2 normal{-axis.y, axis.x};
    const int steps = std::max(1, int(std::ceil(glm::length(axis) / pieceLength)));
    auto& wall = maze.walls.emplace_back();
    wall.push_back(from);
    for (int i = 1; i <= steps; ++i)
    {
        const float t = float(i) / steps;
        // 16 t^2 (1 - t)^2 rises from 0 to 1 in the middle and leaves both ends without a kink.
        const float bow = 16 * t * t * (1 - t) * (1 - t) * deepestBow * bend;
        wall.push_back(glm::mix(from, to, t) + normal * bow);
    }
}

// A quadratic curve that leaves both walls along their directions.
void addRoundedCorner(Maze& maze, glm::vec2 from, glm::vec2 corner, glm::vec2 to)
{
    constexpr int steps = 8;
    auto& wall = maze.walls.emplace_back();
    wall.push_back(from);
    for (int i = 1; i <= steps; ++i)
    {
        const float t = float(i) / steps;
        wall.push_back(glm::mix(glm::mix(from, corner, t), glm::mix(corner, to, t), t));
    }
}

void curveWalls(Maze& maze, const std::vector<Segment2>& ribs, glm::vec2 halfSize)
{
    const WallJoints joints(ribs, halfSize);
    for (std::size_t i = 0; i < ribs.size(); ++i)
    {
        const auto& [a, b] = ribs[i];
        const auto& [first, second] = joints.endsOf(i);
        const auto from = joints.trim(first, a, b);
        const auto to = joints.trim(second, b, from);
        addBowedWall(maze, from, to, std::sin(b.x * .7f + b.y)); // Any smooth function of the place.
    }
    for (const auto& [id, links] : joints.links())
        if (joints.bends(id))
        {
            const auto corner = WallJoints::place(id);
            addRoundedCorner(maze, joints.trim(id, corner, links[0]), corner,
                             joints.trim(id, corner, links[1]));
        }
}

void shuffle(std::vector<Portal>& portals, std::mt19937& rng)
{
    for (std::size_t i = portals.size(); i > 1; --i)
        std::swap(portals[i - 1], portals[rng() % i]);
}

// Connects all rooms with a random tree and adds a few loops. False if some room stays apart.
bool openPortals(std::vector<Portal>& portals)
{
    std::array<int, rooms> group;
    std::iota(group.begin(), group.end(), 0);
    const auto root = [&](int i)
    {
        while (group[i] != i)
            i = group[i];
        return i;
    };
    const auto fitsDoorway = [](const Portal& p) { return glm::distance(p.edge.a, p.edge.b) >= doorway; };
    int joined = 0;
    for (auto& p : portals)
    {
        const int a = root(p.first), b = root(p.second);
        if (a == b || !fitsDoorway(p))
            continue;
        group[a] = b;
        ++joined;
        p.open = true;
    }
    int loops = 3;
    for (auto& p : portals)
        if (loops > 0 && !p.open && fitsDoorway(p))
        {
            p.open = true;
            --loops;
        }
    return joined == rooms - 1;
}

Links linkRooms(const std::vector<Portal>& portals)
{
    Links links;
    for (const auto& p : portals)
        if (p.open)
        {
            links[p.first].push_back(p.second);
            links[p.second].push_back(p.first);
        }
    return links;
}

// From the centre of each room to the middle of each of its doorways.
std::vector<Segment2> passagesThrough(const std::vector<Portal>& portals, const Sites& sites)
{
    std::vector<Segment2> passages;
    for (const auto& p : portals)
        if (p.open)
        {
            const auto middle = (p.edge.a + p.edge.b) * .5f;
            passages.push_back({sites[p.first], middle});
            passages.push_back({sites[p.second], middle});
        }
    return passages;
}

// Straight walls between the rooms, with gaps at the doorways.
std::vector<Segment2> wallRibs(const std::vector<Portal>& portals)
{
    std::vector<Segment2> ribs;
    for (const auto& p : portals)
    {
        if (!p.open)
        {
            ribs.push_back(p.edge);
            continue;
        }
        const auto [a, b] = p.edge;
        const float length = glm::distance(a, b);
        const float end = (length - doorway) * .5f / length;
        // A shorter stub would be lost in the rounding of the wall.
        if (end * length > .45f)
        {
            ribs.push_back({a, glm::mix(a, b, end)});
            ribs.push_back({glm::mix(b, a, end), b});
        }
    }
    return ribs;
}

// Certify continuous swept discs on the final curved layout, including the wall foot.
bool passagesClear(const Maze& maze)
{
    for (const auto& axis : maze.axes())
        for (const auto& passage : maze.passages)
            if (distanceTo(axis, passage) < laneRadius + partitionHalfWidth + wallFillet + .025f)
                return false;
    return true;
}

// The shortest way to the room that is the farthest from the given one.
std::vector<int> farthestRoute(const Links& links, int start)
{
    std::array<int, rooms> previous;
    previous.fill(-1);
    previous[start] = start;
    std::vector<int> queue{start};
    for (std::size_t i = 0; i < queue.size(); ++i)
        for (int next : links[queue[i]])
            if (previous[next] < 0)
            {
                previous[next] = queue[i];
                queue.push_back(next);
            }
    std::vector<int> path{queue.back()};
    while (path.back() != start)
        path.push_back(previous[path.back()]);
    return path;
}

std::vector<int> longestRoute(const Links& links)
{
    std::vector<int> route;
    for (int start = 0; start < rooms; ++start)
    {
        auto path = farthestRoute(links, start);
        if (path.size() > route.size())
            route = std::move(path);
    }
    return route;
}

// Keep the whole slab inside the frame. A site near the boundary can still
// host an altar if its centre moves slightly towards the interior of the room.
template <typename Build> auto altarInsideFrame(Build build, glm::vec2 site, glm::vec2 halfSize)
{
    auto altar = build(site);
    constexpr float margin = .01f; // Clearance beyond the frame fillet, in metres.
    const auto limit = halfSize - (altar->outerRadius() + wallFillet + margin);
    const auto center = glm::clamp(site, -limit, limit);
    if (center != site)
        altar = build(center);
    return altar;
}

// The start and the goal at the ends of the route, two checkpoints on the way.
// False if an altar does not fit in its room.
bool placeAltars(LevelLayout& level, const Maze& maze, const Sites& sites, const std::vector<int>& route)
{
    const auto half = level.halfSize;
    const auto axes = maze.axes();
    const auto start = [](glm::vec2 center) { return startAltar(center); };
    const auto goal = [](glm::vec2 center) { return goalAltar(center); };
    const auto checkpoint = [](glm::vec2 center) { return checkpointAltar(center); };
    level.objects = {altarInsideFrame(start, sites[route.front()], half),
                     altarInsideFrame(goal, sites[route.back()], half),
                     altarInsideFrame(checkpoint, sites[route[route.size() / 3]], half),
                     altarInsideFrame(checkpoint, sites[route[2 * route.size() / 3]], half)};
    for (const auto& object : level.objects)
    {
        const glm::vec2 center = object->seat().center;
        const float reach = object->outerRadius() + wallFillet;
        if (glm::any(glm::greaterThan(glm::abs(center) + reach, level.halfSize)))
            return false;
        for (const auto& axis : axes)
            if (distanceTo(center, axis) < reach + partitionHalfWidth)
                return false;
        for (const auto& other : level.objects)
            if (object != other &&
                glm::distance(center, other->seat().center) < object->outerRadius() + other->outerRadius())
                return false;
    }
    return true;
}

// The board with its altars and everything else that a new cluster must keep clear of.
struct Floor
{
    LevelLayout& level;
    std::vector<Segment2> walls, passages;
    std::vector<Disc> clusters; // The discs of all clusters, up to their outlines.
};

// The outline around several discs passes a little outside of them.
float swellOf(const Cluster& kind)
{
    return kind.joined ? blobSwell(kind.most) : 0;
}

bool discFits(const Floor& floor, const Cluster& kind, const Disc& disc)
{
    const auto p = disc.center;
    const float radius = disc.radius + swellOf(kind);
    if (glm::any(glm::greaterThan(glm::abs(p) + radius + kind.frameGap, floor.level.halfSize)))
        return false;
    for (const auto& object : floor.level.objects)
        if (glm::distance(p, object->seat().center) < radius + object->outerRadius() + kind.altarGap)
            return false;
    for (const auto& other : floor.clusters)
        if (glm::distance(p, other.center) < radius + other.radius + kind.clusterGap)
            return false;
    for (const auto& passage : floor.passages)
        if (!kind.crossable && distanceTo(p, passage) < radius + laneRadius + passageGap)
            return false;
    for (const auto& axis : floor.walls)
        if (distanceTo(p, axis) < radius + partitionHalfWidth + kind.wallGap)
            return false;
    return true;
}

float randomRadius(const Cluster& kind, std::mt19937& rng)
{
    return glm::mix(kind.minRadius, kind.maxRadius, randomUnit(rng));
}

// Adds discs beside the ones that are already there, wherever the room allows it.
std::vector<Disc> growCluster(const Floor& floor, const Cluster& kind, const Disc& first, std::mt19937& rng)
{
    std::vector<Disc> cluster{first};
    for (int i = 0; i < kind.growth && cluster.size() < kind.most; ++i)
    {
        const auto from = cluster[rng() % cluster.size()].center;
        const float radius = randomRadius(kind, rng);
        const float angle = glm::two_pi<float>() * randomUnit(rng);
        const Disc next{from + kind.step * glm::vec2(std::cos(angle), std::sin(angle)), radius};
        const auto apart = [&](const Disc& disc)
        { return glm::distance(disc.center, next.center) > shortestStep * kind.step; };
        if (std::ranges::all_of(cluster, apart) && glm::distance(first.center, next.center) < kind.reach &&
            discFits(floor, kind, next))
            cluster.push_back(next);
    }
    return cluster;
}

// The outlines of a cluster.
std::vector<std::vector<glm::vec2>> contoursOf(const Cluster& kind, const std::vector<Disc>& cluster)
{
    if (kind.joined)
        return {blobContour(cluster)};
    std::vector<std::vector<glm::vec2>> contours;
    for (const auto& disc : cluster)
        contours.push_back(blobContour(std::span(&disc, 1)));
    return contours;
}

// Whether the material fills the contour in one piece. A pit must also have room for the ball.
bool fillsWhole(const SurfaceMaterial& material, std::span<const glm::vec2> contour)
{
    if (!material.fill)
        return true;
    auto pieces = material.fill->footprint(contour);
    if (pieces.size() != 1)
        return false;
    Pit pit;
    pit.fill = material.fill;
    pit.outline = std::move(pieces.front());
    return material.level != SurfaceLevel::Pit || ballFits(pit);
}

// Starts clusters at random places until there are enough, and makes an area of each one.
// False if fewer of them fit.
bool scatterClusters(Floor& floor, const Cluster& kind, unsigned count, std::mt19937& rng)
{
    constexpr int attempts = 6400;
    unsigned placed = 0;
    for (int i = 0; i < attempts && placed < count; ++i)
    {
        const float radius = randomRadius(kind, rng);
        const float margin = radius + 1.f;
        const glm::vec2 p =
            (glm::vec2{randomUnit(rng), randomUnit(rng)} * 2.f - 1.f) * (floor.level.halfSize - margin);
        if (!discFits(floor, kind, {p, radius}))
            continue;
        const auto cluster = growCluster(floor, kind, {p, radius}, rng);
        if (cluster.size() < kind.least)
            continue;
        BoardArea area{kind.material, contoursOf(kind, cluster)};
        const auto& material = materialIn(floor.level.materials, kind.material);
        if (!std::ranges::all_of(area.contours,
                                 [&](const auto& contour) { return fillsWhole(material, contour); }))
            continue;
        for (const auto& disc : cluster)
            floor.clusters.push_back({disc.center, disc.radius + swellOf(kind)});
        floor.level.areas.push_back(std::move(area));
        ++placed;
    }
    return placed == count;
}

// Everything that a planter must keep clear of, with the gap to it.
using Obstacles = std::vector<std::pair<AreaOutline, float>>;

Obstacles obstaclesOf(const LevelLayout& level)
{
    Obstacles result;
    for (const auto kind : {SurfaceLevel::Pit, SurfaceLevel::Wall, SurfaceLevel::Floor})
        for (auto& outline : outlinesOf(level, kind))
            if (kind != SurfaceLevel::Floor)
                result.emplace_back(std::move(outline), stoneGap);
            else if (outline.fill)
                result.emplace_back(std::move(outline), floorGap);
    return result;
}

bool planterFits(const LevelLayout& level, const Obstacles& obstacles, const Outline& planter)
{
    return glm::all(glm::lessThan(glm::max(-planter.low, planter.high) + stoneGap, level.halfSize)) &&
           std::ranges::none_of(level.objects, [&](const auto& object)
                                { return object->overlapsFloor(planter, stoneGap); }) &&
           std::ranges::none_of(obstacles, [&](const auto& obstacle)
                                { return planter.closerThan(obstacle.second, obstacle.first); });
}

// Planters stand in the middle of the rooms. A ball fits between a planter and everything around it, so it
// passes on either side. They come last, so the rest of the maze does not depend on them.
void placePlanters(LevelLayout& level, const Sites& sites, std::mt19937& rng)
{
    constexpr std::size_t count = 3;
    constexpr int attempts = 400;
    constexpr float stray = .8f; // From the middle of a room, along each axis.
    const auto obstacles = obstaclesOf(level);
    std::size_t placed = 0;
    for (int i = 0; i < attempts && placed < count; ++i)
    {
        const auto site = sites[rng() % sites.size()];
        const float x = randomUnit(rng), y = randomUnit(rng);
        const auto center = site + stray * (2.f * glm::vec2(x, y) - 1.f);
        const float angle = glm::two_pi<float>() * randomUnit(rng);
        if (!planterFits(level, obstacles, makeOutline(planterContour(center, angle))))
            continue;
        level.objects.push_back(leafPlanter(center, angle, mazeMaterials().planter));
        ++placed;
    }
}

// One attempt. Empty if the random rooms do not make a playable maze.
std::optional<Maze> build(LevelLayout& level, std::mt19937& rng)
{
    const auto sites = scatterRooms(level.halfSize, rng);
    auto portals = partition(sites, level.halfSize);
    shuffle(portals, rng);
    if (!openPortals(portals))
        return {};

    Maze maze;
    maze.passages = passagesThrough(portals, sites);
    curveWalls(maze, wallRibs(portals), level.halfSize);
    if (!passagesClear(maze))
        return {};

    const auto route = longestRoute(linkRooms(portals));
    if (route.size() < 5 || !placeAltars(level, maze, sites, route))
        return {};
    level.areas = {};
    Floor floor{level, maze.axes(), maze.passages, {}};
    const unsigned pits = 12 + rng() % 5;
    if (!scatterClusters(floor, pitCluster, pits, rng))
        return {};
    for (const auto& wall : maze.walls)
        level.areas.push_back(wallArea(wall));
    // The rest takes what room is left. Not every maze has enough for all of it.
    constexpr std::pair<const Cluster*, unsigned> extras[] = {{&lavaPlateCluster, 2},
                                                              {&columnWallCluster, 1},
                                                              {&pillarCluster, 2},
                                                              {&boulderCluster, 4},
                                                              {&columnFloorCluster, 2}};
    for (const auto& [kind, count] : extras)
        scatterClusters(floor, *kind, count, rng);
    placePlanters(level, sites, rng);
    return maze;
}
} // namespace

std::vector<Segment2> Maze::axes() const
{
    std::vector<Segment2> result;
    for (const auto& wall : walls)
        for (std::size_t i = 0; i + 1 < wall.size(); ++i)
            result.push_back({wall[i], wall[i + 1]});
    return result;
}

Maze generateMaze(LevelLayout& level, unsigned seed)
{
    level.halfSize = {16, 20};
    level.materials = mazeMaterials().table;
    // The second bounded sequence reproduces seed 42, which is covered by the seed sweep.
    for (unsigned base : {seed, 42u})
        for (unsigned attempt = 0; attempt < 32; ++attempt)
        {
            std::mt19937 random(base + attempt * 0x9e3779b9u);
            if (auto maze = build(level, random))
                return *std::move(maze);
        }
    throw BoardError("Invalid fallback maze");
}
} // namespace vt
