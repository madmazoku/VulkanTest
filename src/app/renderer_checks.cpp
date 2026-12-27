#include "app/renderer_checks.h"
#include "level/altar.h"
#include "level/builtin_levels.h"
#include "view/lava_flash.h"
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/gtc/quaternion.hpp>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>

namespace vt
{
namespace
{
constexpr unsigned roomViews = 4;
constexpr float lifts[] = {0, .5f, 2.f, 5.f};
constexpr BallAppearance materialChecks[] = {
    {{.5f, .5f, .5f}, .5f, 0, false},     {{.95f, .16f, .07f}, .5f, 0, false},
    {{.07f, .22f, .95f}, .5f, 0, false},  {{.06f, .06f, .06f}, .5f, 0, false},
    {{.88f, .88f, .88f}, .32f, 0, false}, {{.88f, .88f, .88f}, .9f, 0, false},
    {{.98f, .78f, .37f}, .4f, 1, false},  {}};
// White, red, blue, near-black and two orientations of the same football.
constexpr unsigned bounceMaterials[] = {5, 1, 2, 3, 7, 7};

constexpr std::uint32_t mazeSeed = 913;

// First frame of every scene, in playback order.
constexpr unsigned markerSweepFrames = 40; // The sweep repeats after changing the active checkpoint.
constexpr unsigned firstBeaconFrame = 2 * markerSweepFrames; // The generated maze from here.
constexpr unsigned firstHiddenShaftFrame = 160;
constexpr unsigned firstRoundedWallFrame = 224;
constexpr unsigned firstGrazingRayFrame = 232;
constexpr unsigned firstWallTipFrame = 240;
constexpr unsigned firstOppositeTipFrame = 248;
constexpr unsigned firstSightCutFrame = 256;
constexpr unsigned firstCornerFrame = 321;
constexpr unsigned firstMemoryFrame = 418; // The view stays behind the corner and forgets the pit.
constexpr unsigned suspendFrame = 425;
constexpr unsigned firstNorthWallFrame = 493;
constexpr unsigned northWallViewFrames = 64; // For each of the two cameras.
constexpr unsigned firstHeatFrame = firstNorthWallFrame + 2 * northWallViewFrames;
constexpr unsigned firstGlassHeatFrame = 741;
constexpr unsigned firstFallFrame = 861;
constexpr unsigned firstLightingFrame = 1031;
constexpr unsigned firstHopFrame = firstLightingFrame + roomViews + 2 * std::size(lifts);
constexpr unsigned firstMaterialFrame = firstHopFrame + 60;
constexpr unsigned firstBounceFrame = firstMaterialFrame + std::size(materialChecks);
constexpr unsigned firstPartitionFrame = firstBounceFrame + 3 * std::size(bounceMaterials);
constexpr unsigned firstLavaLightFrame = firstPartitionFrame + 2;
constexpr unsigned firstFloorMaterialFrame = firstLavaLightFrame + 10;
constexpr unsigned endFrame = firstFloorMaterialFrame + 3;

constexpr bool within(unsigned frame, unsigned first, unsigned end)
{
    return frame >= first && frame < end;
}

bool fallScene(unsigned frame)
{
    return within(frame, firstFallFrame, firstLightingFrame);
}

bool hopScene(unsigned frame)
{
    return within(frame, firstHopFrame, firstMaterialFrame);
}

// Fill, activate, revisit: the progress of both checkpoints during the marker sweeps.
void poseCheckpointCapture(unsigned frame, const BoardObjects& objects, WorldFrame& visible)
{
    const auto checkpoints = indicesOf<CheckpointAltar>(objects);
    auto &first = visible.objects[checkpoints[0]], &second = visible.objects[checkpoints[1]];
    if (frame < markerSweepFrames)
    {
        second.hold = float(frame) / float(markerSweepFrames);
        return;
    }
    constexpr unsigned firstRevisitFrame = 50, activationFrame = 76;
    visible.respawnObject = checkpoints[frame < activationFrame ? 1 : 0];
    second.visited = true;
    second.hold = 0;
    if (within(frame, firstRevisitFrame, activationFrame))
        first.hold = float(frame - firstRevisitFrame) / float(activationFrame - firstRevisitFrame);
}

// Seed 913: a beacon, a partly hidden shaft, a view along a rounded wall and a separate wall
// behind a corner. Then the L-shaped wall of the corner board.
glm::vec2 sightPoint(unsigned frame)
{
    if (frame < firstHiddenShaftFrame)
        return {-13, 6};
    if (frame < firstRoundedWallFrame)
        return {-9, 1 + .55f * std::sin((frame - firstHiddenShaftFrame) * .08f)};
    if (frame < firstGrazingRayFrame)
        return {-6.46f, -13.67f + .045f * (float(frame) - 228)};
    if (frame < firstWallTipFrame)
        return {13, -15}; // A hidden wall runs close to a grazing sight ray.
    if (frame < firstOppositeTipFrame)
        return {11.15f, -14.32f}; // Rounded tip and three-way joint.
    if (frame < firstSightCutFrame)
        return {14.1f, -14.35f}; // Opposite tip and its joint with the frame.
    if (frame < firstCornerFrame)
        return {12.36f, -13.3f + .01f * (float(frame) - 288)};
    if (frame < firstMemoryFrame)
        return {-2.65f, -.65f - .01f * (frame - firstCornerFrame)};
    const bool seesPit = frame == firstMemoryFrame || frame == 483 || frame == 486;
    return seesPit ? glm::vec2(-.25f, 2.65f)   // See the pit beyond the wall.
                   : glm::vec2(-2.65f, -.65f); // Only the memory remains.
}

void poseMarkerView(unsigned frame, BoardView& view)
{
    // Repeat the same camera sweep before and after changing the active checkpoint.
    view.zoom = .8f;
    view.viewingTilt = {.35f * std::sin((frame % markerSweepFrames) * .16f), -.30f};
}

void poseSightView(unsigned frame, BoardView& view)
{
    if (frame >= firstCornerFrame)
        view.zoom = .95f;
    else if (frame >= firstSightCutFrame)
        view.zoom = 1.25f;
    else if (frame >= firstWallTipFrame)
        view.zoom = 1.9f;
    else
        view.zoom = within(frame, firstRoundedWallFrame, firstGrazingRayFrame) ? 1.35f : .85f;
    if (frame < firstHiddenShaftFrame)
        view.viewingTilt = {.28f * std::sin((frame - firstBeaconFrame) * .08f), .12f};
}

void poseNorthWall(unsigned index, WorldFrame& visible, BoardView& view)
{
    // The north wall is outside the close view but its shadow falls inside it.
    const unsigned step = index % northWallViewFrames;
    const float travel = float(step) / 63.f;
    const glm::vec2 tilt = step < 32 ? glm::vec2(0) : glm::vec2(.32f, -.24f) * ((step - 32) / 31.f);
    visible.ball.position = {travel - .5f, 17.f, ballRadius};
    visible.ball.orientation = {1, 0, 0, 0};
    visible.tiltRadians = tilt;
    view.mode = index < northWallViewFrames ? CameraMode::TiltBoard : CameraMode::BehindGlass;
    view.viewingTilt = tilt;
    view.zoom = step < 16 ? 1.f : 1.9f;
}

void poseHeat(bool glass, WorldFrame& visible, BoardView& view)
{
    // Hold both cameras still so refraction is distinguishable from camera motion.
    visible.ball.position = {-6.65f, 0, ballRadius};
    view.mode = glass ? CameraMode::BehindGlass : CameraMode::TiltBoard;
    view.viewingTilt = glass ? glm::vec2(-.27f, .23f) : glm::vec2(0);
    visible.tiltRadians = view.viewingTilt;
    view.zoom = 1.9f;
}

void poseFall(BoardView& view)
{
    view.mode = CameraMode::TiltBoard;
    view.zoom = 1.9f;
}

void poseLighting(unsigned index, const LevelDefinition& level, WorldFrame& visible, BoardView& view)
{
    const float radius = ballRadius;
    visible.ball.orientation = {1, 0, 0, 0};
    if (index < roomViews)
    {
        // Same ball in the north wall's shadow in both views.
        visible.ball.position = {0, level.halfSize.y - radius - .08f, radius};
        visible.riseAboveSupport = 0;
        visible.tiltRadians = index < 2 ? glm::vec2(0) : glm::vec2(.24f, -.16f);
        view.mode = index % 2 == 0 ? CameraMode::TiltBoard : CameraMode::BehindGlass;
    }
    else
    {
        // Hold the glass still while the ball rises past the wall in two opposite corners.
        const auto step = index - roomViews;
        const glm::vec2 corner = step < std::size(lifts) ? glm::vec2(-1, 1) : glm::vec2(1, -1);
        visible.riseAboveSupport = lifts[step % std::size(lifts)] * radius;
        visible.ball.position = {corner * (level.halfSize - 1.3f * radius),
                                 radius + visible.riseAboveSupport};
        visible.tiltRadians = corner * .20f;
        view.mode = CameraMode::BehindGlass;
    }
    view.viewingTilt = visible.tiltRadians;
    view.zoom = 1.9f;
}

void poseHop(WorldFrame& visible, BoardView& view)
{
    // Show the simulated vertical motion over unmarked flat floor, away from the start ring.
    visible.ball.position.x = 0;
    view.mode = CameraMode::BehindGlass;
    view.viewingTilt = {-.63f, 0};
    view.zoom = 1.9f;
}

void poseMaterial(unsigned index, const LevelDefinition& level, WorldFrame& visible, BoardView& view)
{
    // Isolate the optical finish with a fixed pose next to the north-wall shadow.
    visible.ball.position = {0, level.halfSize.y - 1.7f, ballRadius};
    visible.ball.orientation = {1, 0, 0, 0};
    visible.riseAboveSupport = 0;
    view.mode = CameraMode::TiltBoard;
    view.zoom = 1.9f;
    view.ballAppearance = materialChecks[index];
}

void poseBouncedLight(unsigned index, const LevelDefinition& level, WorldFrame& visible, BoardView& view)
{
    const auto pose = index / std::size(bounceMaterials);
    const auto finish = index % std::size(bounceMaterials);
    const float r = ballRadius;
    visible.riseAboveSupport = pose == 2 ? 1.5f * r : 0.f;
    visible.ball.position = {0, level.halfSize.y - 1.35f * r, r + visible.riseAboveSupport};
    visible.ball.orientation = finish == 5 ? glm::quat(.5f, .5f, .5f, .5f) : glm::quat(1, 0, 0, 0);
    view.mode = CameraMode::BehindGlass;
    view.viewingTilt = {0, pose == 1 ? .16f : .61f};
    view.zoom = 1.9f;
    view.ballAppearance = materialChecks[bounceMaterials[finish]];
}

void posePartition(unsigned index, WorldFrame& visible, BoardView& view)
{
    // Only the ball color changes. The floor beyond the partition must stay identical.
    visible.ball.position = {0, -.75f, ballRadius};
    visible.ball.orientation = {1, 0, 0, 0};
    visible.tiltRadians = {};
    view.mode = CameraMode::TiltBoard;
    view.zoom = 1.9f;
    view.ballAppearance = materialChecks[index == 0 ? 1 : 2];
}

void poseLavaLight(unsigned index, WorldFrame& visible, BoardView& view)
{
    // Keep the camera, heat wave and ball pose fixed within each exposure pair.
    const float r = ballRadius;
    visible.fall = Fall{{0, 0, lavaHeight + r}, visible.tick, index % 2 != 0};
    const glm::vec3 positions[] = {
        {2.5f, 0, r}, {1.f, 0, r}, {0, 0, lavaHeight + r}, {0, 0, lavaHeight - 2 * r}, {0, 0, 2.5f * r}};
    visible.ball.position = positions[index / 2];
    visible.ball.orientation = {1, 0, 0, 0};
    visible.tiltRadians = {};
    view.mode = CameraMode::BehindGlass;
    view.viewingTilt = {0, index < 8 ? .15f : .55f};
    view.zoom = 1.9f;
    view.heatHaze = false;
}

void poseFloorMaterials(unsigned index, WorldFrame& visible, BoardView& view)
{
    // The whole set from above, the same tilted, then the point where basalt meets both kinds of gravel.
    visible.ball.position = {glm::vec2(0, index == 2 ? .4f : 0.f), ballRadius};
    visible.ball.orientation = {1, 0, 0, 0};
    visible.tiltRadians = {};
    view.mode = index == 1 ? CameraMode::BehindGlass : CameraMode::TiltBoard;
    view.viewingTilt = index == 1 ? glm::vec2(.30f, -.25f) : glm::vec2(0);
    view.zoom = index == 2 ? 1.9f : 1.f;
}

// Slide past the short leg of an L. The sight cut should travel continuously across the
// straight, long leg.
LevelDefinition cornerLevel()
{
    LevelDefinition level;
    level.halfSize = {8, 10};
    level.holes = {{{.7f, 3.1f}, .86f}};
    auto maze = std::make_shared<MazeLayout>();
    maze->axes = {{{-1.5f, -.1f}, {-1.5f, 1.2f}}, {{-1.5f, 1.2f}, {3.5f, 1.2f}}};
    level.maze = maze;
    return level;
}

LevelDefinition flatLevel()
{
    LevelDefinition level;
    level.halfSize = {16, 20};
    level.holes = {{{-5.f, 0.f}, 1.18f}}; // Outside the north-wall test view.
    return level;
}

LevelDefinition partitionLevel(float wallY)
{
    auto level = flatLevel();
    auto maze = std::make_shared<MazeLayout>();
    maze->axes = {{{-3, wallY}, {3, wallY}}};
    level.maze = maze;
    return level;
}
} // namespace

void poseMarkerPreview(WorldFrame& visible, const GameSession& session, glm::vec2 point)
{
    visible.grassTrail = {}; // The pose does not follow the simulated contact path.
    // Boards without altars take the rest of the pose only.
    const auto& objects = session.level().objects;
    visible.objects.assign(objects.size(), {});
    for (const auto goal : indicesOf<GoalAltar>(objects))
        visible.objects[goal] = {.occupied = true, .hold = .64f};
    if (const auto checkpoints = indicesOf<CheckpointAltar>(objects); checkpoints.size() >= 2)
    {
        visible.respawnObject = checkpoints[0];
        visible.objects[checkpoints[0]].visited = true;
        visible.objects[checkpoints[1]].hold = .56f;
    }
    visible.ball.position = {point, session.simulation().mesh()->floorHeight(point) + ballRadius};
    visible.fall.reset();
}

RendererChecks::RendererChecks(std::string captureDirectory) : captureDirectory_(std::move(captureDirectory))
{
}

std::uint32_t RendererChecks::minimumImages() const
{
    return within(frame_, firstBeaconFrame, firstHiddenShaftFrame) ? 4 : 2;
}

void RendererChecks::simulate(GameSession& session)
{
    if (hopScene(frame_))
    {
        // Launch once after six resting frames. Let the usual contact solver land the ball.
        session.step({.liftSpeed = frame_ == firstHopFrame + 6 ? 4.f : 0.f});
        session.step({});
    }
    else if (fallScene(frame_))
    {
        // Two 120 Hz ticks per captured frame, independent of controller input and focus.
        const StepInput push{{1, 0}, 14.f};
        StepEvents events = session.step(push);
        events.append(session.step(push));
        const auto& world = session.simulation().frame();
        if (events.has<BallLost>() || events.has<BallRespawned>())
            SDL_Log("Lava check frame=%u flash=%.2f respawns=%u", frame_, lavaFlash(world), world.respawns);
    }
    session.hold();
}

void RendererChecks::poseMarkers(WorldFrame& visible, const GameSession& session) const
{
    if (fallScene(frame_))
        return;
    if (frame_ >= firstLightingFrame)
    {
        visible.grassTrail = {}; // These poses do not follow the simulated contact path either.
        return;
    }
    if (frame_ < firstBeaconFrame)
    {
        poseMarkerPreview(visible, session);
        poseCheckpointCapture(frame_, session.level().objects, visible);
        return;
    }
    poseMarkerPreview(visible, session, sightPoint(frame_));
    visible.tiltRadians = {0, 0};
    visible.riseAboveSupport = 0;
}

void RendererChecks::poseScene(WorldFrame& visible, BoardView& view, const LevelDefinition& level) const
{
    if (frame_ < firstHiddenShaftFrame)
        view.mode = CameraMode::BehindGlass;
    if (frame_ < firstBeaconFrame)
        poseMarkerView(frame_, view);
    else
        poseSightView(frame_, view);

    if (frame_ >= firstFloorMaterialFrame)
        poseFloorMaterials(frame_ - firstFloorMaterialFrame, visible, view);
    else if (frame_ >= firstLavaLightFrame)
        poseLavaLight(frame_ - firstLavaLightFrame, visible, view);
    else if (frame_ >= firstPartitionFrame)
        posePartition(frame_ - firstPartitionFrame, visible, view);
    else if (frame_ >= firstBounceFrame)
        poseBouncedLight(frame_ - firstBounceFrame, level, visible, view);
    else if (frame_ >= firstMaterialFrame)
        poseMaterial(frame_ - firstMaterialFrame, level, visible, view);
    else if (frame_ >= firstHopFrame)
        poseHop(visible, view);
    else if (frame_ >= firstLightingFrame)
        poseLighting(frame_ - firstLightingFrame, level, visible, view);
    else if (frame_ >= firstFallFrame)
        poseFall(view);
    else if (frame_ >= firstHeatFrame)
        poseHeat(frame_ >= firstGlassHeatFrame, visible, view);
    else if (frame_ >= firstNorthWallFrame)
        poseNorthWall(frame_ - firstNorthWallFrame, visible, view);

    // Make lava and stars reproducible across GPU captures at different frame rates.
    view.ambientSeconds = float(std::min(frame_, firstLavaLightFrame)) / 60.f;
    // Keep the same grazing view and sky time at the two slider limits and default.
    constexpr unsigned firstSkyFrame = 237;
    if (within(frame_, firstSkyFrame, firstSkyFrame + 3))
    {
        view.ambientSeconds = float(firstSkyFrame + 1) / 60.f;
        view.skyBrightness = float(frame_ - firstSkyFrame);
    }
}

void RendererChecks::advanceFog(FogClock& fog) const
{
    // Keep the original sight tests isolated. Then retreat behind the corner,
    // hold the view through suspension, decay, revisit, restart and forget instantly.
    if (frame_ == 485 || frame_ == 491)
        fog.restart();
    const bool instant = frame_ < 417 || frame_ == 487 || frame_ >= 489;
    const double seconds = within(frame_, 434, 482) ? 1. / 6 : 0;
    fog.advance(seconds, instant ? std::numeric_limits<float>::infinity() : 1.f);
}

bool RendererChecks::dropsSight() const
{
    // Drop a view during decay, on switching to instant mode and on restart at the same spot.
    return frame_ == 435 || frame_ == 489 || frame_ == 491;
}

std::string RendererChecks::capturePath() const
{
    // Sample the long camera and fog scenes. Later scenes change with every frame, apart from the hop.
    constexpr unsigned sampling = 10;
    const bool saved = frame_ % sampling == 0 || (frame_ >= firstLightingFrame && !hopScene(frame_));
    if (captureDirectory_.empty() || !saved)
        return {};
    char name[32];
    std::snprintf(name, sizeof(name), "/frame-%04u.bmp", frame_);
    return captureDirectory_ + name;
}

void RendererChecks::countLoadingFrame()
{
    if (loadStartNs_)
        ++loadingFrames_;
}

RendererChecks::Lifecycle RendererChecks::finishFrame(GameSession& session, BoardLoader& loader,
                                                      SDL_Window* window)
{
    if (loadStartNs_)
    {
        // The loader falls back to other seeds, which would change every following scene.
        if (session.level().floorPatternSeed != mazeSeed)
            throw std::runtime_error("The renderer checks could not build their maze");
        SDL_Log("Seed %u ready in %.1f ms, %u loading frames", static_cast<unsigned>(mazeSeed),
                double(SDL_GetTicksNS() - loadStartNs_) / 1.e6, loadingFrames_);
        loadStartNs_ = 0;
    }
    switch (++frame_)
    {
    case firstBeaconFrame:
    {
        auto settings = session.level().physicsSettings();
        settings.terrain = {.8f, 3.2f};
        loadStartNs_ = SDL_GetTicksNS();
        loader.start(session.simulation(), settings, mazeSeed);
        SDL_SetWindowSize(window, 900, 700);
        break;
    }
    case firstHiddenShaftFrame:
        return Lifecycle::Shutdown;
    case firstCornerFrame:
        session.show(cornerLevel());
        break;
    case suspendFrame:
        return Lifecycle::Suspend;
    case firstNorthWallFrame:
        session.show(flatLevel());
        break;
    case firstFallFrame:
    {
        auto level = flatLevel();
        level.spawn = {-7.5f, 0};
        session.show(level);
        break;
    }
    case firstHopFrame:
        session.restart(FogReset::Keep);
        break;
    // Show both sides of the partition only here so fog cannot hide a lighting leak.
    case firstPartitionFrame:
        session.show(partitionLevel(0), false);
        break;
    case firstLavaLightFrame:
    {
        auto level = partitionLevel(1.72f);
        level.holes = {{{0.f, 0.f}, 1.18f}};
        session.show(level, false);
        break;
    }
    case firstFloorMaterialFrame:
        session.show(makeMaterialLevel(), false);
        break;
    }
    return Lifecycle::Keep;
}

bool RendererChecks::finished() const
{
    return frame_ >= endFrame;
}
} // namespace vt
