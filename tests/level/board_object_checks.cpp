#include "check/level_check.h"
#include "level/altar.h"
#include "level/board_error.h"
#include "level/contour.h"
#include "level_checks.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace vt::checks
{
namespace
{
std::shared_ptr<const BoardObject> build(ObjectDesign design)
{
    return std::make_shared<const BoardObject>(std::move(design));
}

// Only keeps a free circle around itself.
std::shared_ptr<const BoardObject> decoration()
{
    return build({.roomRadius = 1});
}

// Writes down what an object asks for: r(espawn), c(apture) or f(inish).
class RequestLog final : public RunControl
{
  public:
    bool ballOnFloor() const override
    {
        return onFloor;
    }
    float ballSpeed() const override
    {
        return speed;
    }
    bool respawnHere() override
    {
        requests += 'r';
        respawns = true;
        return true;
    }
    bool respawnsHere() const override
    {
        return respawns;
    }
    void captureCheckpoint() override
    {
        requests += 'c';
    }
    void finish() override
    {
        requests += 'f';
    }
    void listenToTicks(bool listen) override
    {
        listens = listen;
    }
    unsigned& counter() override
    {
        return count;
    }
    void showProgress(float share) override
    {
        progress = share;
    }

    std::string requests;
    bool respawns = false, onFloor = true, listens = false;
    float speed = 0, progress = 0;
    unsigned count = 0;
};

std::string onRunStart(const BoardObject& object)
{
    RequestLog log;
    object.behavior()->onRunStart(log);
    return log.requests;
}

void passTicks(const ObjectBehavior& behavior, RequestLog& log, unsigned ticks)
{
    for (unsigned tick = 0; tick < ticks && log.listens; ++tick)
        behavior.onTick(log);
}

// What the object has asked for after the ball has stayed for a second.
std::string onStay(const BoardObject& object)
{
    RequestLog log;
    object.behavior()->onEnter(log);
    passTicks(*object.behavior(), log, boardTicksPerSecond);
    return log.requests;
}

void invalidObjectChecks()
{
    const auto site = [](float radius)
    { return build({.seat = {{2, 2}}, .site = FloorArea::disc({2, 2}, radius)}); };
    const auto part = [](float radius)
    { return build({.parts = {{FloorArea::disc({2, 2}, radius), BoardMaterial::Stone}}}); };
    const auto rimless = build({.seat = {{2, 2}}, .ground = BoardMaterial::Gravel});
    const auto unknown = build({.seat = roundSeat({2, 2}, .5f), .ground = BoardMaterial(200)});
    for (const auto& invalid :
         BoardObjects{nullptr, site(-1), site(std::nanf("")), part(-1), part(std::nanf("")), part(.06f),
                      rimless, unknown, build({.pad = FloorArea::disc({2, 2}, -1)}),
                      build({.altar = AltarArtwork{AltarKind::Checkpoint, 0}}),
                      build({.altar = AltarArtwork{AltarKind(999), .5f}})})
    {
        LevelDefinition bad;
        bad.layout.objects = {invalid};
        bool rejected = false;
        try
        {
            checkLevel(bad);
        }
        catch (const BoardError&)
        {
            rejected = true;
        }
        expect(rejected, "Missing objects, invalid sites, invalid parts and invalid grounds are rejected");
    }
}

void footprintChecks()
{
    LevelDefinition arrow;
    arrow.layout.objects = {checkpointAltar(glm::vec2(0), 1.f)};
    arrow.layout.areas = {circularPit({2.24f, 0}, .60f)};
    bool overlapRejected = false;
    try
    {
        checkLevel(arrow);
    }
    catch (const BoardError&)
    {
        overlapRejected = true;
    }
    expect(overlapRejected, "A pit cannot intersect a checkpoint arrow");
    arrow.layout.areas = {circularPit({2.1f, 2.1f}, .60f)};
    checkLevel(arrow);

    expect(!decoration()->site() && !decoration()->behavior() && !decoration()->materialAt({0, 0}),
           "An object needs neither a behaviour nor a material");

    const auto stripObject =
        build({.parts = {{{{{-2, 0}, {2, 0}}, .2f}, BoardMaterial::Stone}}, .roomRadius = .2f});
    const auto& strip = *stripObject;
    expect(strip.materialAt({1.9f, 0}) == BoardMaterial::Stone && strip.occupies({1.9f, 0}) &&
               !strip.occupies({1.9f, .3f}),
           "Elongated parts keep their material and occupancy along the entire strip");
    expectNear({{strip.outerRadius(), 2.2f, 1e-5f}}, "The footprint determines the broad-phase radius");
    expect(strip.overlapsFloor(FloorArea::disc({1.9f, 0}, .15f)) &&
               !strip.overlapsFloor(FloorArea::disc({0, 1.5f}, .15f)),
           "The footprint includes the entire strip without reserving its bounding circle");
    LevelDefinition stripLevel;
    stripLevel.layout.objects = {stripObject};
    stripLevel.layout.areas = {circularPit({2.5f, 0}, .7f)};
    bool stripRejected = false;
    try
    {
        checkLevel(stripLevel);
    }
    catch (const BoardError&)
    {
        stripRejected = true;
    }
    expect(stripRejected, "A seatless floor part cannot overlap a pit");
    stripLevel.layout.areas = {circularPit({0, 1.5f}, .7f)};
    checkLevel(stripLevel);
}

// A slab given by its rim alone, or with triangles of its own.
std::shared_ptr<const BoardObject> slabOf(std::vector<glm::vec2> rim, SeatMesh mesh = {})
{
    return build({.seat = {.rim = makeOutline(std::move(rim)), .mesh = std::move(mesh)}});
}

std::shared_ptr<const BoardObject> standOn(FloorSeat seat, const BodyMesh& solid, glm::vec3 foot = {},
                                           BoardMaterial material = BoardMaterial::Stone)
{
    const auto shape = std::make_shared<const BodyShape>(BodyShape{solid, solid});
    return build({.seat = std::move(seat), .bodies = {{shape, foot, material}}});
}

bool accepted(const BoardObjects& objects, std::vector<BoardArea> areas = {})
{
    LevelDefinition level;
    level.layout.halfSize = {6, 6};
    level.layout.spawn = {-5, -5};
    level.layout.objects = objects;
    level.layout.areas = std::move(areas);
    try
    {
        checkLevel(level);
        return true;
    }
    catch (const BoardError&)
    {
        return false;
    }
}

class SlopedSeat final : public SeatShape
{
  public:
    float height(glm::vec2 p) const override
    {
        return .1f * p.x;
    }
    SeatEdge edge(glm::vec2 p) const override
    {
        return {.height = height(p), .slope = {.1f, 0}};
    }
    HeightRange heights() const override
    {
        return {-.08f, .08f};
    }
};

void slabShapeChecks()
{
    const auto patch = build({.parts = {{FloorArea::disc({1.2f, 0}, .2f), BoardMaterial::Stone}}});
    const auto bent = build({.seat = roundSeat({0, 0}, .8f, std::make_shared<SlopedSeat>())});
    expect(!accepted({bent, patch}) && !accepted({patch, bent}),
           "A bent seat keeps the same clearance from a part in either object order");
    const auto flat = build({.seat = roundSeat({0, 0}, .8f)});
    const auto near = build({.parts = {{FloorArea::disc({1.0005f, 0}, .2f), BoardMaterial::Stone}}});
    expect(!accepted({flat, near}) && !accepted({near, flat}), "The cut seam also has symmetric clearance");

    // The bay in the middle is wide enough for another object.
    const std::vector<glm::vec2> bay{{-3, -2},   {3, -2},     {3, 2},     {1.5f, 2},
                                     {1.5f, -1}, {-1.5f, -1}, {-1.5f, 2}, {-3, 2}};
    const auto slab = slabOf(bay);
    const auto small = [](glm::vec2 p)
    { return slabOf(std::vector{p, p + glm::vec2(1, 0), p + glm::vec2(1, 1)}); };
    expect(slab->occupies({2, 0}) && !slab->occupies({0, 1}) && !slab->materialAt({2, 0}),
           "A slab of any shape is occupied inside its rim and shows the ground by default");
    expectNear({{slab->outerRadius(), std::sqrt(13.f), 1e-5f}}, "The farthest corner sets the outer radius");
    expect(accepted({slab}) && accepted({slab, small({-.5f, 0})}) && !accepted({slab, small({1, 0})}) &&
               !accepted({slab, small({1.8f, 0})}) && !accepted({slab, small({5.5f, 0})}),
           "Objects may stand in the bay of another one, but not on it and not in the frame");
    expect(accepted({slab}, {circularPit({0, .8f}, .8f)}) && !accepted({slab}, {circularPit({0, .8f}, 1.6f)}),
           "A pit may lie in the bay of a slab, but not reach under it");

    const std::vector<glm::vec2> square{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const auto meshed = [&](std::vector<std::vector<std::uint32_t>> faces)
    { return accepted({slabOf(square, SeatMesh{{glm::vec2(.5f)}, std::move(faces)})}); };
    expect(meshed({{0, 1, 4}, {1, 2, 4}, {2, 3, 4}, {3, 0, 4}}) && meshed({{0, 1, 2}, {0, 2, 3}}) &&
               meshed({{0, 1, 2, 4}, {2, 3, 0, 4}}),
           "The faces of a slab may have any shape and use points inside its rim");
    expect(!meshed({{0, 1, 4}, {1, 2, 4}, {2, 3, 4}}) && !meshed({{0, 1, 5}}) &&
               !meshed({{1, 0, 2}, {0, 2, 3}}),
           "Faces that leave a hole, name no point or face down are rejected");
}

void bodyChecks()
{
    // A cone with a sharp edge around its base.
    const glm::vec2 cone[] = {{0, 0}, {.5f, 0}, {.5f, 0}, {0, 1}};
    const auto mesh = revolve(cone, 64);
    expect(closedBody(mesh) && mesh.points.size() == 2 + 2 * 64 && mesh.triangles.size() == 2 * 64,
           "A solid of revolution is closed and repeats the points of a sharp edge");
    expectNear({{bodyVolume(mesh), 3.14159f * .25f / 3, .001}}, "A solid of revolution faces outwards");

    const auto stands =
        [&](const BodyMesh& solid, glm::vec3 foot = {}, BoardMaterial material = BoardMaterial::Stone)
    { return accepted({standOn(roundSeat({0, 0}, 1), solid, foot, material)}); };
    expect(stands(mesh) && stands(mesh, {.4f, 0, .5f}), "A body may stand anywhere on its slab");
    expect(!stands(mesh, {.6f, 0, 0}) && !stands(mesh, {0, 0, 1.5f}) &&
               !stands(mesh, {}, BoardMaterial{200}) && !accepted({standOn(FloorSeat{}, mesh)}),
           "A body beyond the slab, above the walls, of no material or without a slab is rejected");
    const glm::vec2 cylinder[] = {{0, -.15f}, {.65f, -.15f}, {.65f, 1.2f}, {0, 1.2f}};
    const auto wide = revolve(cylinder, 32);
    expect(overlapsBody(wide, {0, 0, ballRadius}, ballRadius),
           "A sphere enclosed inside a wide body intersects its volume");
    expect(!overlapsBody(wide, {.77f, .77f, ballRadius}, ballRadius),
           "A sphere outside a diagonal corner of the bounding box is clear");
    LevelDefinition blocked;
    blocked.layout.spawn = {0, 0};
    blocked.layout.objects = {standOn(roundSeat({0, 0}, 1.2f), wide)};
    bool rejected = false;
    try
    {
        checkLevel(blocked);
    }
    catch (const BoardError&)
    {
        rejected = true;
    }
    expect(rejected, "The start cannot lie inside a closed body");
    auto open = mesh, inverted = mesh, broken = mesh;
    open.triangles.pop_back();
    for (auto& [a, b, c] : inverted.triangles)
        std::swap(b, c);
    broken.triangles[0][0] = 1000;
    expect(!stands(open) && !stands(inverted) && !stands(broken),
           "The ball needs a closed surface that faces outwards");
}

void altarContractChecks()
{
    for (float height :
         {-1.f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        bool startRejected = false, goalRejected = false;
        try
        {
            startAltar({}, 1.f, height);
        }
        catch (const BoardError&)
        {
            startRejected = true;
        }
        try
        {
            goalAltar({}, 1.f, height);
        }
        catch (const BoardError&)
        {
            goalRejected = true;
        }
        expect(startRejected && goalRejected, "Invalid hill heights and cup depths are rejected");
    }
    const auto startObject = startAltar({-1, 0}), goalObject = goalAltar({1, 0}),
               checkpointObject = checkpointAltar({1, 2});
    const auto &start = *startObject, &goal = *goalObject, &checkpoint = *checkpointObject;
    const auto inMiddle = [](const BoardObject& altar)
    {
        const auto& site = altar.site();
        return site && site->axis.a == altar.seat().center && site->axis.b == altar.seat().center &&
               site->radius < altar.altar()->radius;
    };
    expect(!start.site() && start.behavior()->startsRun(),
           "The ball starts on the start and does not activate it");
    expect(inMiddle(goal) && !goal.behavior()->startsRun(),
           "The goal wants the ball to settle in its middle");
    expect(!checkpoint.seat().shape && inMiddle(checkpoint),
           "A checkpoint is a flat slab captured inside its channel");

    const auto& slab = checkpoint.seat();
    const auto along = [&](glm::vec2 direction, float distance)
    { return checkpoint.materialAt(slab.center + direction * (distance * checkpoint.altar()->radius)); };
    expect(checkpoint.materialAt(slab.center) == BoardMaterial::Stone &&
               along({1, 0}, 1.5f) == BoardMaterial::Stone && along({0, -1}, 1.5f) == BoardMaterial::Stone,
           "The slab and the arrows of an altar are stone");
    expect(!along(glm::normalize(glm::vec2(1, 1)), 1.5f) && !along({1, 0}, 1.9f),
           "The ground shows between the arrows and beyond them");
    expect(!start.materialAt(start.seat().center + glm::vec2(1.158f * start.altar()->radius, 0)),
           "The baked gap between the start slab and arrow has no stone contact material");
    expect(goal.materialAt(goal.seat().center + glm::vec2(.79f * goal.altar()->radius, 0)) ==
                   BoardMaterial::Cup &&
               goal.materialAt(goal.seat().center + glm::vec2(.81f * goal.altar()->radius, 0)) ==
                   BoardMaterial::Stone,
           "The braking mosaic reaches the centre of the jewelled channel");
    expect(goal.altar()->cup && goal.materialAt(goal.seat().center) == BoardMaterial::Cup &&
               goalAltar(glm::vec2(0), 1, 0)->materialAt({0, 0}) == BoardMaterial::Stone,
           "A cup covers the stone in the middle of the goal");

    expect(onRunStart(start) == "r" && onRunStart(goal).empty() && onRunStart(checkpoint).empty(),
           "Only the start decides where a run begins");
    expect(onStay(goal) == "f" && onStay(checkpoint) == "rc" && onStay(start).empty(),
           "The goal finishes the run, a checkpoint is captured and takes the ball back");
}

void captureChecks()
{
    const auto behavior = checkpointBehavior(3.f / boardTicksPerSecond);
    RequestLog run;
    behavior->onEnter(run);
    passTicks(*behavior, run, 2);
    expect(near(run.progress, 2.f / 3.f) && run.requests.empty(), "A capture shows its progress");
    behavior->onLeave(run);
    expect(run.progress == 0 && !run.listens, "Leaving the site drops the progress and the object sleeps");
    behavior->onEnter(run);
    passTicks(*behavior, run, 2);
    run.onFloor = false;
    passTicks(*behavior, run, 1);
    expect(run.progress == 0, "A ball in the air captures nothing");
    run.onFloor = true;
    passTicks(*behavior, run, 2);
    expect(run.requests.empty(), "A break starts the time anew");
    passTicks(*behavior, run, 5);
    expect(run.requests == "rc" && run.progress == 0,
           "A capture happens once and the active checkpoint is not charged");
    run.respawns = false;
    passTicks(*behavior, run, 1);
    expect(near(run.progress, 1.f / 3.f), "A checkpoint that is no longer active can be captured again");

    const auto finish = finishBehavior(1.f / boardTicksPerSecond, .2f);
    RequestLog end;
    end.speed = .3f;
    finish->onEnter(end);
    passTicks(*finish, end, 5);
    expect(end.requests.empty() && end.progress == 0, "A fast ball does not finish the run");
    end.speed = .1f;
    passTicks(*finish, end, 5);
    expect(end.requests == "f" && end.progress == 1,
           "A ball that slows down on the site finishes the run once and the capture stays complete");
    for (const float seconds : {0.f, -1.f, std::nanf("")})
    {
        bool rejected = false;
        try
        {
            finishBehavior(seconds, 1);
        }
        catch (const BoardError&)
        {
            rejected = true;
        }
        expect(rejected, "A capture needs a positive time");
    }
}

void objectLookupChecks()
{
    LevelDefinition level;
    expect(startPlace(level.layout).center == level.layout.spawn &&
               startPlace(level.layout).area.radius == ballRadius && level.layout.objects.empty(),
           "A board without altars starts at its spawn point");

    const auto first = checkpointAltar(glm::vec2(0, 1)), second = checkpointAltar(glm::vec2(0, -1)),
               third = checkpointAltar(glm::vec2(2, -1));
    level.layout.objects = {first, decoration(), second, startAltar(glm::vec2(3, 1)), third};
    expect(altarsOf(level.layout.objects, AltarKind::Checkpoint) ==
                   std::vector<const BoardObject*>{first.get(), second.get(), third.get()} &&
               altarIndices(level.layout.objects, AltarKind::Checkpoint) == std::vector<std::size_t>{0, 2, 4},
           "The lookup keeps the order of matching objects");
    expect(findAltar(level.layout.objects, AltarKind::Start) &&
               !findAltar(level.layout.objects, AltarKind::Goal),
           "An altar is found by its kind");
    expectEqual(startPlace(level.layout).center, glm::vec2(3, 1),
                "The start altar decides where the run starts");
}
} // namespace

void boardObjectChecks()
{
    invalidObjectChecks();
    footprintChecks();
    slabShapeChecks();
    bodyChecks();
    altarContractChecks();
    captureChecks();
    objectLookupChecks();
}
} // namespace vt::checks
