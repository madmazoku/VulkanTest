#include "app/check_scenes.h"
#include "level/altar.h"
#include "level/builtin_levels.h"
#include <SDL3/SDL_video.h>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <iterator>

namespace vt
{
namespace
{
constexpr bool within(unsigned index, unsigned first, unsigned end)
{
    return index >= first && index < end;
}

// These poses do not follow the simulated contact path.
void placeBall(WorldFrame& visible, glm::vec3 position)
{
    visible.grassTrail = {};
    visible.ball.position = position;
    visible.ball.orientation = {1, 0, 0, 0};
}

// Both checkpoints fill, activate and accept a revisit during two equal camera sweeps.
constexpr unsigned markerSweepFrames = 40;

void poseMarkers(const SceneFrame& frame)
{
    auto& visible = frame.visible;
    poseMarkerPreview(visible, frame.session);
    const auto checkpoints = altarIndices(frame.session.level().layout.objects, AltarKind::Checkpoint);
    auto &first = visible.objects[checkpoints[0]], &second = visible.objects[checkpoints[1]];
    if (frame.index < markerSweepFrames)
        second.hold = float(frame.index) / float(markerSweepFrames);
    else
    {
        constexpr unsigned revisit = 50, activation = 76;
        visible.respawnObject = checkpoints[frame.index < activation ? 1 : 0];
        second.visited = true;
        second.hold = 0;
        if (within(frame.index, revisit, activation))
            first.hold = float(frame.index - revisit) / float(activation - revisit);
    }
    frame.view.mode = CameraMode::BehindGlass;
    frame.view.zoom = .8f;
    frame.view.viewingTilt = {.35f * std::sin((frame.index % markerSweepFrames) * .16f), -.30f};
}

// This maze has a beacon, a partly hidden shaft, a rounded wall and close wall joints.
RendererChange loadMaze(const SceneSetup& setup)
{
    auto settings = setup.session.level().physics;
    settings.terrain = {.8f, 3.2f};
    setup.loader.start(setup.session.simulation(), settings, checkMazeSeed);
    SDL_SetWindowSize(setup.window, 900, 700);
    return RendererChange::None;
}

void poseSight(const SceneFrame& frame, glm::vec2 point, float zoom)
{
    poseMarkerPreview(frame.visible, frame.session, point);
    frame.visible.tiltRadians = {0, 0};
    frame.visible.riseAboveSupport = 0;
    frame.view.zoom = zoom;
}

void poseBeacon(const SceneFrame& frame)
{
    poseSight(frame, {-13, 6}, .85f);
    frame.view.mode = CameraMode::BehindGlass;
    frame.view.viewingTilt = {.28f * std::sin(frame.index * .08f), .12f};
}

RendererChange shutdownRenderer(const SceneSetup&)
{
    return RendererChange::Shutdown;
}

void poseHiddenShaft(const SceneFrame& frame)
{
    poseSight(frame, {8.5f, 12 + .55f * std::sin(frame.index * .08f)}, .85f);
}

void poseRoundedWall(const SceneFrame& frame)
{
    poseSight(frame, {-6.46f, -13.67f + .045f * (float(frame.index) - 4)}, 1.35f);
}

// A hidden wall runs close to a grazing sight ray. The last frames keep the view and the time of the
// sky at the two limits of the brightness slider and its default.
constexpr unsigned firstSkyFrame = 5;
constexpr unsigned grazingRayFrames = firstSkyFrame + 3;

void poseGrazingRay(const SceneFrame& frame)
{
    poseSight(frame, {13, -15}, .85f);
    if (frame.index >= firstSkyFrame)
    {
        frame.view.ambientSeconds = 238 / 60.f;
        frame.view.skyBrightness = float(frame.index - firstSkyFrame);
    }
}

void poseWallTip(const SceneFrame& frame)
{
    poseSight(frame, {11.15f, -14.32f}, 1.9f);
}

void poseOppositeTip(const SceneFrame& frame)
{
    poseSight(frame, {14.1f, -14.35f}, 1.9f);
}

void poseSightCut(const SceneFrame& frame)
{
    poseSight(frame, {12.36f, -13.3f + .01f * (float(frame.index) - 32)}, 1.25f);
}

// Slide past the short leg of an L. The sight cut should travel continuously across the
// straight, long leg.
LevelDefinition cornerLevel()
{
    LevelDefinition level;
    level.layout.halfSize = {8, 10};
    level.layout.areas = {circularPit({.7f, 3.1f}, .86f)};
    level.layout.areas.push_back(wallArea({{-1.5f, -.1f}, {-1.5f, 1.2f}, {3.5f, 1.2f}}));
    return level;
}

LevelDefinition flatLevel()
{
    LevelDefinition level;
    level.layout.halfSize = {16, 20};
    level.layout.areas = {circularPit({-5.f, 0.f}, 1.18f)}; // Outside the north-wall test view.
    return level;
}

LevelDefinition partitionLevel(float wallY)
{
    auto level = flatLevel();
    level.layout.areas.push_back(wallArea({{-3, wallY}, {3, wallY}}));
    return level;
}

RendererChange showCorner(const SceneSetup& setup)
{
    setup.session.show(cornerLevel());
    return RendererChange::None;
}

constexpr float cornerZoom = .95f;
constexpr unsigned cornerFrames = 97;

void poseCorner(const SceneFrame& frame)
{
    poseSight(frame, {-2.65f, -.65f - .01f * frame.index}, cornerZoom);
}

FogStep cornerFog(unsigned index)
{
    return {.instant = index + 1 < cornerFrames}; // Remember the last view.
}

// Either see the pit beyond the wall or stand where only its memory remains.
void poseMemory(const SceneFrame& frame, bool seesPit)
{
    poseSight(frame, seesPit ? glm::vec2(-.25f, 2.65f) : glm::vec2(-2.65f, -.65f), cornerZoom);
}

void poseRetreat(const SceneFrame& frame)
{
    poseMemory(frame, frame.index == 0);
}

FogStep retreatFog(unsigned)
{
    return {.instant = false};
}

RendererChange suspendRenderer(const SceneSetup&)
{
    return RendererChange::Suspend;
}

// Hold the view through suspension, decay, revisit, restart and forget at once.
namespace fog_decay
{
constexpr unsigned decayStart = 9, decayEnd = 57;
constexpr unsigned revisit = 58;
constexpr unsigned restart = 60;
constexpr unsigned revisitAfterRestart = 61;
constexpr unsigned instant = 62;
constexpr unsigned instantAfterRevisit = 64;
constexpr unsigned restartInstant = 66;
constexpr unsigned frames = 68;
} // namespace fog_decay

void poseFogDecay(const SceneFrame& frame)
{
    poseMemory(frame, frame.index == fog_decay::revisit || frame.index == fog_decay::revisitAfterRestart);
}

FogStep decayFog(unsigned index)
{
    using namespace fog_decay;
    // Drop a view during decay, on switching to instant mode and on restart at the same spot.
    return {.seconds = within(index, decayStart, decayEnd) ? 1. / 6 : 0,
            .instant = index == instant || index >= instantAfterRevisit,
            .restart = index == restart || index == restartInstant,
            .dropSight = index == decayStart + 1 || index == instantAfterRevisit || index == restartInstant};
}

RendererChange showFlat(const SceneSetup& setup)
{
    setup.session.show(flatLevel());
    return RendererChange::None;
}

constexpr unsigned northWallViewFrames = 64; // For each of the two cameras.

void poseNorthWall(const SceneFrame& frame)
{
    // The north wall is outside the close view but its shadow falls inside it.
    const unsigned step = frame.index % northWallViewFrames;
    const float travel = float(step) / 63.f;
    const glm::vec2 tilt = step < 32 ? glm::vec2(0) : glm::vec2(.32f, -.24f) * ((step - 32) / 31.f);
    placeBall(frame.visible, {travel - .5f, 17.f, ballRadius});
    frame.visible.tiltRadians = tilt;
    frame.view.mode = frame.index < northWallViewFrames ? CameraMode::TiltBoard : CameraMode::BehindGlass;
    frame.view.viewingTilt = tilt;
    frame.view.zoom = step < 16 ? 1.f : 1.9f;
}

// Hold both cameras still so refraction is distinguishable from camera motion.
void poseHeat(const SceneFrame& frame, CameraMode mode, glm::vec2 tilt)
{
    placeBall(frame.visible, {-6.65f, 0, ballRadius});
    frame.visible.tiltRadians = tilt;
    frame.view.mode = mode;
    frame.view.viewingTilt = tilt;
    frame.view.zoom = 1.9f;
}

void poseBoardHeat(const SceneFrame& frame)
{
    poseHeat(frame, CameraMode::TiltBoard, {0, 0});
}

void poseGlassHeat(const SceneFrame& frame)
{
    poseHeat(frame, CameraMode::BehindGlass, {-.27f, .23f});
}

RendererChange showFall(const SceneSetup& setup)
{
    auto level = flatLevel();
    level.layout.spawn = {-7.5f, 0};
    setup.session.show(level);
    return RendererChange::None;
}

StepEvents simulateFall(GameSession& session, unsigned)
{
    // Two 120 Hz ticks per captured frame, independent of controller input and focus.
    const StepInput push{{1, 0}, 14.f};
    StepEvents events = session.step(push);
    events.append(session.step(push));
    return events;
}

void poseFall(const SceneFrame& frame)
{
    frame.view.mode = CameraMode::TiltBoard;
    frame.view.zoom = 1.9f;
}

constexpr unsigned roomViews = 4;
constexpr float lifts[] = {0, .5f, 2.f, 5.f};

void poseLighting(const SceneFrame& frame)
{
    constexpr float radius = ballRadius;
    auto& visible = frame.visible;
    const auto halfSize = frame.session.level().layout.halfSize;
    if (frame.index < roomViews)
    {
        // Same ball in the north wall's shadow in both views.
        placeBall(visible, {0, halfSize.y - radius - .08f, radius});
        visible.riseAboveSupport = 0;
        visible.tiltRadians = frame.index < 2 ? glm::vec2(0) : glm::vec2(.24f, -.16f);
        frame.view.mode = frame.index % 2 == 0 ? CameraMode::TiltBoard : CameraMode::BehindGlass;
    }
    else
    {
        // Hold the glass still while the ball rises past the wall in two opposite corners.
        const auto step = frame.index - roomViews;
        const glm::vec2 corner = step < std::size(lifts) ? glm::vec2(-1, 1) : glm::vec2(1, -1);
        visible.riseAboveSupport = lifts[step % std::size(lifts)] * radius;
        placeBall(visible, {corner * (halfSize - 1.3f * radius), radius + visible.riseAboveSupport});
        visible.tiltRadians = corner * .20f;
        frame.view.mode = CameraMode::BehindGlass;
    }
    frame.view.viewingTilt = visible.tiltRadians;
    frame.view.zoom = 1.9f;
}

RendererChange restartKeepingFog(const SceneSetup& setup)
{
    setup.session.restart(FogReset::Keep);
    return RendererChange::None;
}

StepEvents simulateHop(GameSession& session, unsigned index)
{
    // Launch once after six resting frames. Let the usual contact solver land the ball.
    StepEvents events = session.step({.liftSpeed = index == 6 ? 4.f : 0.f});
    events.append(session.step({}));
    return events;
}

void poseHop(const SceneFrame& frame)
{
    // Show the simulated vertical motion over unmarked flat floor, away from the start ring.
    frame.visible.grassTrail = {};
    frame.visible.ball.position.x = 0;
    frame.view.mode = CameraMode::BehindGlass;
    frame.view.viewingTilt = {-.63f, 0};
    frame.view.zoom = 1.9f;
}

constexpr BallAppearance gray{{}, {.5f, .5f, .5f}, .5f, 0};
constexpr BallAppearance red{{}, {.95f, .16f, .07f}, .5f, 0};
constexpr BallAppearance blue{{}, {.07f, .22f, .95f}, .5f, 0};
constexpr BallAppearance nearBlack{{}, {.06f, .06f, .06f}, .5f, 0};
constexpr BallAppearance glossyWhite{{}, {.88f, .88f, .88f}, .32f, 0};
constexpr BallAppearance matteWhite{{}, {.88f, .88f, .88f}, .9f, 0};
constexpr BallAppearance gold{{}, {.98f, .78f, .37f}, .4f, 1};
constexpr BallAppearance wood{};
constexpr BallAppearance halfGilded{.5f};

constexpr BallAppearance finishes[] = {gray, red, blue, nearBlack, glossyWhite, matteWhite, gold, halfGilded};

void poseFinish(const SceneFrame& frame)
{
    // Isolate the optical finish with a fixed pose next to the north-wall shadow.
    placeBall(frame.visible, {0, frame.session.level().layout.halfSize.y - 1.7f, ballRadius});
    frame.visible.riseAboveSupport = 0;
    frame.view.mode = CameraMode::TiltBoard;
    frame.view.zoom = 1.9f;
    frame.view.ballAppearance = finishes[frame.index];
}

struct BouncingBall
{
    BallAppearance appearance;
    glm::quat orientation{1, 0, 0, 0};
};
constexpr BouncingBall bouncingBalls[] = {{matteWhite}, {red},  {blue},
                                          {nearBlack},  {wood}, {halfGilded, {.5f, .5f, .5f, .5f}}};
constexpr unsigned bouncePoses = 3; // Two cameras over a resting ball, then a raised ball.

void poseBouncedLight(const SceneFrame& frame)
{
    constexpr float r = ballRadius;
    const auto pose = frame.index / std::size(bouncingBalls);
    const auto& ball = bouncingBalls[frame.index % std::size(bouncingBalls)];
    auto& visible = frame.visible;
    visible.riseAboveSupport = pose == 2 ? 1.5f * r : 0.f;
    const float y = frame.session.level().layout.halfSize.y - 1.35f * r;
    placeBall(visible, {0, y, r + visible.riseAboveSupport});
    visible.ball.orientation = ball.orientation;
    frame.view.mode = CameraMode::BehindGlass;
    frame.view.viewingTilt = {0, pose == 1 ? .16f : .61f};
    frame.view.zoom = 1.9f;
    frame.view.ballAppearance = ball.appearance;
}

// Show both sides of the partition so fog cannot hide a lighting leak.
RendererChange showPartition(const SceneSetup& setup)
{
    setup.session.show(partitionLevel(0), false);
    return RendererChange::None;
}

void posePartition(const SceneFrame& frame)
{
    // Only the ball color changes. The floor beyond the partition must stay identical.
    placeBall(frame.visible, {0, -.75f, ballRadius});
    frame.visible.tiltRadians = {};
    frame.view.mode = CameraMode::TiltBoard;
    frame.view.zoom = 1.9f;
    frame.view.ballAppearance = frame.index == 0 ? red : blue;
}

RendererChange showLavaLight(const SceneSetup& setup)
{
    auto level = partitionLevel(1.72f);
    level.layout.areas.front() = circularPit({0.f, 0.f}, 1.18f); // Beside the wall.
    setup.session.show(level, false);
    return RendererChange::None;
}

// Still lava for the scenes that compare single frames. Any moment would do.
constexpr float stillLavaSeconds = 1131 / 60.f;

// Without and with the flash at every position.
constexpr glm::vec3 lavaLightPositions[] = {{2.5f, 0, ballRadius},
                                            {1.f, 0, ballRadius},
                                            {0, 0, lavaHeight + ballRadius},
                                            {0, 0, lavaHeight - 2 * ballRadius},
                                            {0, 0, 2.5f * ballRadius}};

void poseLavaLight(const SceneFrame& frame)
{
    // Keep the camera, heat wave and ball pose fixed within each exposure pair.
    const bool flash = frame.index % 2 != 0;
    frame.visible.fall = Fall{{0, 0, lavaHeight + ballRadius}, frame.visible.tick, flash};
    placeBall(frame.visible, lavaLightPositions[frame.index / 2]);
    frame.visible.tiltRadians = {};
    frame.view.mode = CameraMode::BehindGlass;
    frame.view.viewingTilt = {0, frame.index < 8 ? .15f : .55f};
    frame.view.zoom = 1.9f;
    frame.view.heatHaze = false;
    frame.view.ambientSeconds = stillLavaSeconds;
}

RendererChange showFloorMaterials(const SceneSetup& setup)
{
    setup.session.show(makeMaterialLevel(), false);
    return RendererChange::None;
}

void poseFloorMaterials(const SceneFrame& frame)
{
    // The whole set from above, the same tilted, then the point where basalt meets both kinds of gravel.
    const bool tilted = frame.index == 1, closeUp = frame.index == 2;
    placeBall(frame.visible, {0, closeUp ? .4f : 0.f, ballRadius});
    frame.visible.tiltRadians = {};
    frame.view.mode = tilted ? CameraMode::BehindGlass : CameraMode::TiltBoard;
    frame.view.viewingTilt = tilted ? glm::vec2(.30f, -.25f) : glm::vec2(0);
    frame.view.zoom = closeUp ? 1.9f : 1.f;
    frame.view.ambientSeconds = stillLavaSeconds;
}

RendererChange showColumns(const SceneSetup& setup)
{
    setup.session.show(makeColumnLevel(), false);
    return RendererChange::None;
}

// The whole board from above and tilted, then the pit, the wall, the floor, the pit
// under a wall and the plates of lava from nearby.
constexpr glm::vec2 columnViews[] = {{0, 0},        {0, 0},         {.8f, 4},     {-3.5f, 1},
                                     {3.4f, -3.2f}, {-4.9f, -7.2f}, {1.4f, -7.6f}};

void poseColumns(const SceneFrame& frame)
{
    const auto point = columnViews[frame.index];
    const float floor = frame.session.simulation().mesh()->floorHeight(point);
    placeBall(frame.visible, {point, floor + ballRadius});
    frame.visible.tiltRadians = {};
    const bool above = frame.index == 0;
    frame.view.mode = above ? CameraMode::TiltBoard : CameraMode::BehindGlass;
    frame.view.viewingTilt = above ? glm::vec2(0) : glm::vec2(.30f, -.25f);
    frame.view.zoom = frame.index < 2 ? 1.f : 1.7f;
    frame.view.ambientSeconds = stillLavaSeconds;
}

RendererChange showBodies(const SceneSetup& setup)
{
    setup.session.show(makeBodyLevel(), false);
    return RendererChange::None;
}

// From above, tilted, and the ball behind and in front of the tall body.
constexpr glm::vec2 bodyViews[] = {{-1.2f, 1.5f}, {-1.2f, 1.5f}, {.5f, 4.7f}, {-.7f, 3.3f}};

void poseBodies(const SceneFrame& frame)
{
    const auto point = bodyViews[frame.index];
    const float floor = frame.session.simulation().mesh()->floorHeight(point);
    placeBall(frame.visible, {point, floor + ballRadius});
    frame.visible.tiltRadians = {};
    const bool above = frame.index == 0;
    frame.view.mode = above ? CameraMode::TiltBoard : CameraMode::BehindGlass;
    frame.view.viewingTilt = above ? glm::vec2(0) : glm::vec2(.30f, -.25f);
    frame.view.zoom = frame.index < 2 ? 1.2f : 1.9f;
    frame.view.ambientSeconds = stillLavaSeconds;
}

RendererChange showPlanter(const SceneSetup& setup)
{
    setup.session.show(makePlanterLevel(), false);
    return RendererChange::None;
}

// From above, tilted, the ball in the bay, at a slit, at the tip and among the flowers.
constexpr glm::vec2 planterViews[] = {{-2.2f, 1.5f}, {-2.2f, 1.5f}, {-.8f, 0},
                                      {.03f, 1.4f},  {1.9f, -.5f},  {0, -.05f}};

void posePlanter(const SceneFrame& frame)
{
    const auto point = planterViews[frame.index];
    const float floor = frame.session.simulation().mesh()->floorHeight(point);
    placeBall(frame.visible, {point, floor + ballRadius});
    frame.visible.tiltRadians = {};
    const bool above = frame.index == 0;
    frame.view.mode = above ? CameraMode::TiltBoard : CameraMode::BehindGlass;
    frame.view.viewingTilt = above ? glm::vec2(0) : glm::vec2(.30f, -.25f);
    frame.view.zoom = frame.index < 2 ? 1.4f : 2.2f;
    frame.view.ambientSeconds = stillLavaSeconds;
}

template <typename T, std::size_t Size> constexpr unsigned count(const T (&)[Size])
{
    return static_cast<unsigned>(Size);
}

constexpr CheckScene scenes[] = {
    {.name = "markers", .frames = 2 * markerSweepFrames, .pose = poseMarkers},
    {.name = "beacon", .frames = 80, .pose = poseBeacon, .enter = loadMaze, .minimumImages = 4},
    {.name = "hidden shaft", .frames = 64, .pose = poseHiddenShaft, .enter = shutdownRenderer},
    {.name = "rounded wall", .frames = 8, .pose = poseRoundedWall},
    {.name = "grazing ray", .frames = grazingRayFrames, .pose = poseGrazingRay},
    {.name = "wall tip", .frames = 8, .pose = poseWallTip},
    {.name = "opposite tip", .frames = 8, .pose = poseOppositeTip},
    {.name = "sight cut", .frames = 65, .pose = poseSightCut},
    {.name = "corner", .frames = cornerFrames, .pose = poseCorner, .enter = showCorner, .fog = cornerFog},
    {.name = "retreat", .frames = 7, .pose = poseRetreat, .fog = retreatFog},
    {.name = "fog decay",
     .frames = fog_decay::frames,
     .pose = poseFogDecay,
     .enter = suspendRenderer,
     .fog = decayFog},
    {.name = "north wall", .frames = 2 * northWallViewFrames, .pose = poseNorthWall, .enter = showFlat},
    {.name = "heat", .frames = 120, .pose = poseBoardHeat},
    {.name = "glass heat", .frames = 120, .pose = poseGlassHeat},
    {.name = "fall", .frames = 170, .pose = poseFall, .enter = showFall, .simulate = simulateFall},
    {.name = "lighting", .frames = roomViews + 2 * count(lifts), .pose = poseLighting, .captureAll = true},
    {.name = "hop", .frames = 60, .pose = poseHop, .enter = restartKeepingFog, .simulate = simulateHop},
    {.name = "ball finish", .frames = count(finishes), .pose = poseFinish, .captureAll = true},
    {.name = "bounced light",
     .frames = bouncePoses * count(bouncingBalls),
     .pose = poseBouncedLight,
     .captureAll = true},
    {.name = "partition", .frames = 2, .pose = posePartition, .enter = showPartition, .captureAll = true},
    {.name = "lava light",
     .frames = 2 * count(lavaLightPositions),
     .pose = poseLavaLight,
     .enter = showLavaLight,
     .captureAll = true},
    {.name = "floor materials",
     .frames = 3,
     .pose = poseFloorMaterials,
     .enter = showFloorMaterials,
     .captureAll = true},
    {.name = "columns",
     .frames = count(columnViews),
     .pose = poseColumns,
     .enter = showColumns,
     .captureAll = true},
    {.name = "bodies",
     .frames = count(bodyViews),
     .pose = poseBodies,
     .enter = showBodies,
     .captureAll = true},
    {.name = "planter",
     .frames = count(planterViews),
     .pose = posePlanter,
     .enter = showPlanter,
     .captureAll = true},
};
} // namespace

void poseMarkerPreview(WorldFrame& visible, const GameSession& session, glm::vec2 point)
{
    visible.grassTrail = {}; // The pose does not follow the simulated contact path.
    // Boards without altars take the rest of the pose only.
    const auto& objects = session.level().layout.objects;
    visible.objects.assign(objects.size(), {});
    for (const auto goal : altarIndices(objects, AltarKind::Goal))
        visible.objects[goal] = {.occupied = true, .hold = .64f};
    if (const auto checkpoints = altarIndices(objects, AltarKind::Checkpoint); checkpoints.size() >= 2)
    {
        visible.respawnObject = checkpoints[0];
        visible.objects[checkpoints[0]].visited = true;
        visible.objects[checkpoints[1]].hold = .56f;
    }
    visible.ball.position = {point, session.simulation().mesh()->floorHeight(point) + ballRadius};
    visible.fall.reset();
}

std::span<const CheckScene> checkScenes()
{
    return scenes;
}
} // namespace vt
