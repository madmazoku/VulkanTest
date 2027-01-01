#include "level/planter.h"
#include "level/outline.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <iterator>
#include <span>
#include <utility>

namespace vt
{
namespace
{
// Lengths are in metres, with the tip of the leaf on +X.
constexpr float leafReach = 1.6f;
constexpr float sunk = -.1f; // The bodies go into the ground, so no gap shows.
constexpr float kerbOuter = .02f, kerbInner = .15f, kerbHeight = .3f; // From the edge of the leaf.
constexpr float stoneBevel = .022f;
constexpr float unevenFace = .006f, unevenTop = .012f; // The ball hits the widest and highest kerbstones.
// The ball has to stand on the soil to hop. It would hang between the kerbs above a deeper one.
constexpr float soilHeight = .28f;
constexpr float soilRings[] = {.05f, .08f, .13f}; // The soil rises between the first two, under the kerb.
static_assert(kerbOuter < soilRings[0] && soilRings[2] < kerbInner);
constexpr float vasePlace = .5f, vaseRadius = .28f, vaseHeight = .92f, vaseSoilHeight = .86f;

// A cubic curve, drawn as this many sides.
struct Curve
{
    std::array<glm::vec2, 4> points;
    int sides;
};

// The left half, from the tip to the middle of the bay.
constexpr Curve halfLeaf[] = {
    {{{{leafReach, 0}, {1.2f, .38f}, {.66f, .86f}, {.17f, 1}}}, 7},
    {{{{.17f, 1}, {.15f, .87f}, {.12f, .74f}, {.1f, .6f}}}, 1}, // The slit.
    {{{{.1f, .6f}, {.085f, .48f}, {-.005f, .48f}, {-.02f, .6f}}}, 6},
    {{{{-.02f, .6f}, {-.05f, .76f}, {-.09f, .91f}, {-.12f, 1.06f}}}, 1},
    {{{{-.12f, 1.06f}, {-.24f, 1.09f}, {-.37f, 1.1f}, {-.5f, 1.1f}}}, 2},
    {{{{-.5f, 1.1f}, {-.95f, 1.1f}, {-1.3f, .98f}, {-1.3f, .7f}}}, 8},
    {{{{-1.3f, .7f}, {-1.3f, .36f}, {-.35f, .58f}, {-.35f, 0}}}, 10},
};

glm::vec2 pointOn(const Curve& curve, float t)
{
    auto [a, b, c, d] = curve.points;
    const auto ab = glm::mix(a, b, t), bc = glm::mix(b, c, t), cd = glm::mix(c, d, t);
    return glm::mix(glm::mix(ab, bc, t), glm::mix(bc, cd, t), t);
}

glm::vec2 directionOf(float angle)
{
    return {std::cos(angle), std::sin(angle)};
}

// Turns +X to the direction.
glm::vec2 turned(glm::vec2 point, glm::vec2 direction)
{
    return point.x * direction + point.y * glm::vec2(-direction.y, direction.x);
}

std::vector<glm::vec2> leafContour(glm::vec2 direction)
{
    std::vector<glm::vec2> half;
    for (const auto& curve : halfLeaf)
        for (int i = 0; i < curve.sides; ++i)
            half.push_back(pointOn(curve, float(i) / float(curve.sides)));
    half.push_back(halfLeaf[std::size(halfLeaf) - 1].points.back());
    // The other half mirrors it. The tip and the bay lie on the axis.
    for (std::size_t i = half.size() - 2; i > 0; --i)
        half.push_back({half[i].x, -half[i].y});
    for (auto& point : half)
        point = turned(point, direction);
    return half;
}

// Level soil that starts under the kerb. The rim stays on the ground around it.
class Soil final : public SeatShape
{
  public:
    explicit Soil(std::vector<glm::vec2> contour) : contour_(std::move(contour)) {}
    float height(glm::vec2 offset) const override
    {
        // The corners of a ring may lie a little farther from the edge than its sides.
        constexpr float slack = .005f;
        constexpr float low = soilRings[0] + slack, high = soilRings[1] - slack;
        const float inside = glm::distance(offset, nearestOnContour(contour_, offset));
        return soilHeight * glm::clamp((inside - low) / (high - low), 0.f, 1.f);
    }
    SeatEdge edge(glm::vec2) const override
    {
        return {};
    }
    HeightRange heights() const override
    {
        return {0, soilHeight};
    }

  private:
    std::vector<glm::vec2> contour_; // Around the centre of the seat.
};

// Strips along the edge and one piece in the middle.
SeatMesh soilMesh(std::span<const glm::vec2> contour)
{
    SeatMesh mesh;
    const auto corners = static_cast<std::uint32_t>(contour.size());
    std::uint32_t ring = 0; // The first corner. The rim has the first numbers.
    for (const float inset : soilRings)
    {
        const auto points = insetContour(contour, inset);
        mesh.points.insert(mesh.points.end(), points.begin(), points.end());
        for (std::uint32_t i = 0; i < corners; ++i)
        {
            const auto j = (i + 1) % corners;
            mesh.faces.push_back({ring + i, ring + j, ring + corners + j, ring + corners + i});
        }
        ring += corners;
    }
    auto& middle = mesh.faces.emplace_back();
    for (std::uint32_t i = 0; i < corners; ++i)
        middle.push_back(ring + i);
    return mesh;
}

// Only to look at. The ball passes through it.
std::shared_ptr<const BodyShape> decoration(BodyMesh mesh)
{
    return std::make_shared<const BodyShape>(BodyShape{std::move(mesh), {}});
}
// The bedding of the kerb. It shows in the joints, and the ball hits it instead of the single stones.
std::shared_ptr<const BodyShape> beddingShape(std::span<const glm::vec2> contour)
{
    // Below the faces of the stones. Less would show through the rounded edges of the lowest ones.
    constexpr float depth = stoneBevel + .008f;
    static_assert(depth > stoneBevel + unevenFace && depth > unevenTop);
    constexpr float outer = kerbOuter + depth, inner = kerbInner - depth, top = kerbHeight - depth;
    const glm::vec2 shown[] = {{outer, sunk}, {outer, sunk}, {outer, top},  {outer, top},
                               {inner, top},  {inner, top},  {inner, sunk}, {inner, sunk}};
    const glm::vec2 solid[] = {
        {kerbOuter, sunk}, {kerbOuter, kerbHeight}, {kerbInner, kerbHeight}, {kerbInner, sunk}};
    return std::make_shared<const BodyShape>(BodyShape{sweep(contour, shown), sweep(contour, solid)});
}

// A part of the kerb between two sharp corners of the leaf.
class KerbRun
{
  public:
    // On the edge of the leaf, and the way from there to a point one metre further in.
    struct Place
    {
        glm::vec2 edge, inward;
    };

    void add(const Place& place)
    {
        constexpr float middle = .5f * (kerbOuter + kerbInner);
        const auto centre = [](const Place& p) { return p.edge + middle * p.inward; };
        along_.push_back(places_.empty() ? 0
                                         : length() + glm::distance(centre(places_.back()), centre(place)));
        places_.push_back(place);
    }
    // Measured in the middle of the kerb.
    float length() const
    {
        return along_.back();
    }
    std::span<const float> corners() const
    {
        return along_;
    }
    Place at(float distance) const
    {
        std::size_t next = 1;
        while (next + 1 < along_.size() && along_[next] < distance)
            ++next;
        const float t = (distance - along_[next - 1]) / (along_[next] - along_[next - 1]);
        const auto &a = places_[next - 1], &b = places_[next];
        return {glm::mix(a.edge, b.edge, t), glm::mix(a.inward, b.inward, t)};
    }

  private:
    std::vector<Place> places_;
    std::vector<float> along_;
};

// The contour starts at the tip, which is sharp.
std::vector<KerbRun> kerbRuns(std::span<const glm::vec2> contour)
{
    constexpr float smoothTurn = .7f; // The cosine of the turn, as in sweep().
    std::vector<KerbRun> runs;
    const auto n = contour.size();
    for (std::size_t i = 0; i <= n; ++i)
    {
        const auto corner = contour[i % n];
        const auto before = inwardNormal(contour[(i + n - 1) % n], corner),
                   after = inwardNormal(corner, contour[(i + 1) % n]);
        const KerbRun::Place place{corner, cornerOffset(before, after)};
        if (i > 0)
            runs.back().add(place);
        if (i < n && glm::dot(before, after) < smoothTurn)
            runs.emplace_back().add(place);
    }
    return runs;
}

// One kerbstone.
struct Kerbstone
{
    float from, to; // Along the run.
    float outer = kerbOuter, inner = kerbInner, top = kerbHeight;
};

// Rounded towards the top and the joints. The bottom stays open in the ground.
void addStone(BodyMesh& mesh, const KerbRun& run, const Kerbstone& stone)
{
    constexpr float bevel = stoneBevel, cut = .3f * bevel;
    // Where the sections are, and how much smaller than the stone.
    std::vector<glm::vec2> sections{{stone.from, bevel}, {stone.from + cut, cut}, {stone.from + bevel, 0}};
    for (const float corner : run.corners())
        if (corner > stone.from + 1.1f * bevel && corner < stone.to - 1.1f * bevel)
            sections.emplace_back(corner, 0);
    sections.insert(sections.end(), {{stone.to - bevel, 0}, {stone.to - cut, cut}, {stone.to, bevel}});

    constexpr std::uint32_t rows = 8;
    const auto addSection = [&](const glm::vec2& section)
    {
        const auto place = run.at(section.x);
        const float outer = stone.outer + section.y, inner = stone.inner - section.y,
                    top = stone.top - section.y;
        const std::array<glm::vec2, rows> profile{{{outer, sunk},
                                                   {outer, top - bevel},
                                                   {outer + cut, top - cut},
                                                   {outer + bevel, top},
                                                   {inner - bevel, top},
                                                   {inner - cut, top - cut},
                                                   {inner, top - bevel},
                                                   {inner, sunk}}};
        const auto first = static_cast<std::uint32_t>(mesh.points.size());
        for (const auto point : profile)
            mesh.points.emplace_back(place.edge + point.x * place.inward, point.y);
        return first;
    };
    auto last = addSection(sections.front());
    for (std::size_t i = 1; i < sections.size(); ++i)
    {
        const auto next = addSection(sections[i]);
        for (std::uint32_t row = 0; row + 1 < rows; ++row)
        {
            mesh.triangles.push_back({last + row, next + row, next + row + 1});
            mesh.triangles.push_back({last + row, next + row + 1, last + row + 1});
        }
        last = next;
    }
    // The faces in the joints have points of their own, so their edges stay sharp.
    const auto start = addSection(sections.front()), end = addSection(sections.back());
    for (std::uint32_t row = 1; row + 1 < rows; ++row)
    {
        mesh.triangles.push_back({start, start + row, start + row + 1});
        mesh.triangles.push_back({end, end + row + 1, end + row});
    }
}

// Every second stone goes into the other mesh, for a material of its own.
std::array<BodyMesh, 2> kerbstones(std::span<const glm::vec2> contour)
{
    constexpr float usualLength = .21f, halfJoint = .005f;
    constexpr float unevenLength = .14f; // Of the usual one, in each direction.
    std::array<BodyMesh, 2> meshes;
    std::uint32_t serial = 0;
    // Evenly spread from 0 to 1 and different for every stone.
    const auto vary = [&](float factor) { return glm::fract(float(serial) * factor); };
    for (const auto& run : kerbRuns(contour))
    {
        const int count = std::max(1, int(std::lround(run.length() / usualLength)));
        const float pitch = run.length() / float(count);
        float from = 0;
        for (int i = 1; i <= count; ++i, ++serial)
        {
            const float shift = i < count ? unevenLength * (2 * vary(.618034f) - 1) : 0;
            const float to = (float(i) + shift) * pitch;
            addStone(meshes[serial % 2], run,
                     {from + halfJoint, to - halfJoint, kerbOuter + unevenFace * vary(.754878f),
                      kerbInner - unevenFace * vary(.569840f), kerbHeight - unevenTop * vary(.324718f)});
            from = to;
        }
    }
    return meshes;
}

std::shared_ptr<const BodyShape> vaseShape()
{
    constexpr glm::vec2 shown[] = {{0, sunk},
                                   {.17f, sunk},
                                   {.17f, sunk},
                                   {.17f, .03f},
                                   {.18f, .09f},
                                   {.22f, .2f},
                                   {.265f, .32f},
                                   {vaseRadius, .44f},
                                   {.27f, .57f},
                                   {.23f, .69f},
                                   {.19f, .78f},
                                   {.18f, .83f},
                                   {.2f, .89f},
                                   {.205f, vaseHeight - .01f},
                                   {.19f, vaseHeight},
                                   {.165f, vaseHeight - .01f},
                                   {.155f, vaseSoilHeight},
                                   {.155f, vaseSoilHeight},
                                   {0, vaseSoilHeight}};
    constexpr glm::vec2 solid[] = {{0, sunk},    {.18f, sunk}, {.19f, .1f},         {vaseRadius, .36f},
                                   {.28f, .52f}, {.19f, .78f}, {.205f, vaseHeight}, {0, vaseHeight}};
    return std::make_shared<const BodyShape>(BodyShape{revolve(shown, 32), revolve(solid, 12)});
}

// Blades around a point, like the petals of a flower. Heights are measured from the point.
struct Rosette
{
    int blades;
    float length, width;
    float middleRise, tipRise;
    float turn = 0;
};

// A thin four-cornered blade, seen from both sides. The side leads from its middle to its left corner.
void addBlade(BodyMesh& mesh, glm::vec3 root, glm::vec3 middle, glm::vec3 tip, glm::vec3 side)
{
    for (const auto half : {side, -side})
    {
        const auto first = static_cast<std::uint32_t>(mesh.points.size());
        mesh.points.insert(mesh.points.end(), {root, middle - half, tip, middle + half});
        mesh.triangles.push_back({first, first + 1, first + 2});
        mesh.triangles.push_back({first, first + 2, first + 3});
    }
}

void addRosette(BodyMesh& mesh, glm::vec3 center, const Rosette& rosette)
{
    for (int i = 0; i < rosette.blades; ++i)
    {
        const auto along =
            directionOf(rosette.turn + glm::two_pi<float>() * float(i) / float(rosette.blades));
        const glm::vec3 side(.5f * rosette.width * glm::vec2(-along.y, along.x), 0);
        addBlade(mesh, center, center + glm::vec3(.5f * rosette.length * along, rosette.middleRise),
                 center + glm::vec3(rosette.length * along, rosette.tipRise), side);
    }
}

void addStem(BodyMesh& mesh, glm::vec3 root, float height)
{
    constexpr float halfWidth = .012f;
    const glm::vec3 rise(0, 0, height);
    for (const auto side : {glm::vec3(halfWidth, 0, 0), glm::vec3(0, halfWidth, 0)})
        addBlade(mesh, root, root + .5f * rise, root + rise, side);
}

struct Plants
{
    BodyMesh leaves, petals;
};

// Flowers all over the bed, as far from each other as the seeds of a sunflower, and an agave in the vase.
Plants plantBed(std::span<const glm::vec2> contour, glm::vec2 vase)
{
    constexpr int places = 130; // In the circle around the leaf. Most of them lie outside.
    constexpr float room = .1f;
    constexpr Rosette foliage{4, .11f, .05f, .05f, .02f}, flower{5, .075f, .06f, .02f, .03f};
    constexpr Rosette agave{7, .42f, .1f, .27f, .2f}, heart{5, .25f, .08f, .25f, .4f, .4f};
    Plants plants;
    for (int i = 0; i < places; ++i)
    {
        const float angle = glm::golden_ratio<float>() * glm::two_pi<float>() * float(i);
        const auto place = leafReach * std::sqrt(float(i) / float(places)) * directionOf(angle);
        if (!contourContains(contour, place) ||
            glm::distance(place, nearestOnContour(contour, place)) < kerbInner + room ||
            glm::distance(place, vase) < vaseRadius + room)
            continue;
        const float height = .12f + .03f * float(i % 4);
        auto around = foliage, above = flower;
        around.turn = above.turn = angle;
        addRosette(plants.leaves, glm::vec3(place, 0), around);
        addStem(plants.leaves, glm::vec3(place, 0), height);
        addRosette(plants.petals, glm::vec3(place, height), above);
    }
    for (const auto& layer : {agave, heart})
        addRosette(plants.leaves, glm::vec3(vase, vaseSoilHeight), layer);
    return plants;
}

} // namespace

PlanterMaterials addPlanterMaterials(SurfaceMaterials& table)
{
    const auto add = [&](const SurfaceMaterial& material)
    {
        table.push_back(material);
        return static_cast<BoardMaterial>(table.size() - 1);
    };
    PlanterMaterials result{};
    result.bedding =
        add({.contact = {.10f, .07f, .010f, .475f}, .color = {.20f, .19f, .18f}, .coarseness = .9f});
    result.stone = add({.color = {.50f, .49f, .49f}, .solidFinish = SolidFinish::Dressed});
    result.paleStone = add({.color = {.57f, .55f, .53f}, .solidFinish = SolidFinish::Dressed});
    result.vase = add({.contact = {.35f, .25f, .010f, .45f}, .color = {.52f, .22f, .12f}});
    result.leaves = add({.color = {.20f, .40f, .13f}});
    result.petals = add({.color = {.88f, .45f, .62f}});
    return result;
}

std::vector<glm::vec2> planterContour(glm::vec2 center, float angle)
{
    auto contour = leafContour(directionOf(angle));
    for (auto& point : contour)
        point += center;
    return contour;
}

std::shared_ptr<const BoardObject> leafPlanter(glm::vec2 center, float angle,
                                               const PlanterMaterials& materials)
{
    static const auto vase = vaseShape();
    const auto direction = directionOf(angle);
    const auto contour = leafContour(direction);
    const auto place = vasePlace * direction;
    constexpr glm::vec3 soil(0, 0, soilHeight);
    auto plants = plantBed(contour, place);
    auto stones = kerbstones(contour);
    ObjectDesign design;
    design.seat.center = center;
    const auto edge = planterContour(center, angle);
    design.seat.rim = makeOutline(edge);
    design.seat.mesh = soilMesh(edge);
    design.seat.shape = std::make_shared<const Soil>(contour);
    design.ground = BoardMaterial::Lawn;
    design.bodies = {{beddingShape(contour), {}, materials.bedding},
                     {decoration(std::move(stones[0])), {}, materials.stone},
                     {decoration(std::move(stones[1])), {}, materials.paleStone},
                     {vase, glm::vec3(place, soilHeight), materials.vase},
                     {decoration(std::move(plants.leaves)), soil, materials.leaves},
                     {decoration(std::move(plants.petals)), soil, materials.petals}};
    return std::make_shared<const BoardObject>(std::move(design));
}
} // namespace vt
