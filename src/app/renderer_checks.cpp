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
#include <filesystem>
#include <fstream>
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

constexpr unsigned markerSweepFrames = 40;   // The sweep repeats after changing the active checkpoint.
constexpr unsigned northWallViewFrames = 64; // For each of the two cameras.

enum class SceneKind
{
    Markers,
    Sight,
    NorthWall,
    Heat,
    GlassHeat,
    Fall,
    Lighting,
    Hop,
    Material,
    Bounce,
    Partition,
    LavaLight,
    FloorMaterials
};

enum class SceneEntry
{
    None,
    LoadMaze,
    Shutdown,
    CornerLevel,
    Suspend,
    FlatLevel,
    FallLevel,
    RestartKeepFog,
    PartitionLevel,
    LavaLightLevel,
    MaterialLevel
};

enum class SceneId
{
    Markers,
    Beacon,
    HiddenShaft,
    RoundedWall,
    GrazingRay,
    WallTip,
    OppositeTip,
    SightCut,
    Corner,
    Retreat,
    FogDecay,
    NorthWall,
    Heat,
    GlassHeat,
    Fall,
    Lighting,
    Hop,
    Material,
    Bounce,
    Partition,
    LavaLight,
    FloorMaterials,
};

struct CheckScene
{
    SceneId id;
    SceneKind kind;
    unsigned frames;
    SceneEntry entry = SceneEntry::None;
    std::uint32_t minimumImages = 2;
};

constexpr CheckScene scenes[] = {
    {SceneId::Markers, SceneKind::Markers, 2 * markerSweepFrames},
    {SceneId::Beacon, SceneKind::Sight, 80, SceneEntry::LoadMaze, 4}, // Beacon on generated maze (seed 913).
    {SceneId::HiddenShaft, SceneKind::Sight, 64, SceneEntry::Shutdown}, // Partly hidden shaft after shutdown.
    {SceneId::RoundedWall, SceneKind::Sight, 8},                        // Rounded wall.
    {SceneId::GrazingRay, SceneKind::Sight, 8},  // Grazing ray and sky brightness sweep.
    {SceneId::WallTip, SceneKind::Sight, 8},     // Rounded tip and three-way joint.
    {SceneId::OppositeTip, SceneKind::Sight, 8}, // Opposite tip and joint with the frame.
    {SceneId::SightCut, SceneKind::Sight, 65},   // Moving sight cut.
    {SceneId::Corner, SceneKind::Sight, 97, SceneEntry::CornerLevel}, // L-shaped corner wall.
    {SceneId::Retreat, SceneKind::Sight, 7},                          // Retreat behind corner before suspend.
    {SceneId::FogDecay, SceneKind::Sight, 68,
     SceneEntry::Suspend}, // Hold view through suspend and fog decay.
    {SceneId::NorthWall, SceneKind::NorthWall, 2 * northWallViewFrames, SceneEntry::FlatLevel},
    {SceneId::Heat, SceneKind::Heat, 120},
    {SceneId::GlassHeat, SceneKind::GlassHeat, 120},
    {SceneId::Fall, SceneKind::Fall, 170, SceneEntry::FallLevel},
    {SceneId::Lighting, SceneKind::Lighting, roomViews + 2 * static_cast<unsigned>(std::size(lifts))},
    {SceneId::Hop, SceneKind::Hop, 60, SceneEntry::RestartKeepFog},
    {SceneId::Material, SceneKind::Material, static_cast<unsigned>(std::size(materialChecks))},
    {SceneId::Bounce, SceneKind::Bounce, 3 * static_cast<unsigned>(std::size(bounceMaterials))},
    {SceneId::Partition, SceneKind::Partition, 2, SceneEntry::PartitionLevel},
    {SceneId::LavaLight, SceneKind::LavaLight, 10, SceneEntry::LavaLightLevel},
    {SceneId::FloorMaterials, SceneKind::FloorMaterials, 3, SceneEntry::MaterialLevel},
};

struct ActiveScene
{
    const CheckScene* scene;
    unsigned local;
};

constexpr unsigned sceneStart(SceneId id)
{
    unsigned offset = 0;
    for (const auto& scene : scenes)
    {
        if (scene.id == id)
            return offset;
        offset += scene.frames;
    }
    return offset;
}

constexpr unsigned totalFrames()
{
    unsigned total = 0;
    for (const auto& scene : scenes)
        total += scene.frames;
    return total;
}

constexpr unsigned at(SceneId id, unsigned local = 0)
{
    for (const auto& scene : scenes)
        if (scene.id == id && local < scene.frames)
            return sceneStart(id) + local;
    throw std::logic_error("Invalid renderer check phase or local frame");
}

constexpr unsigned firstBeaconFrame = at(SceneId::Beacon);
constexpr unsigned firstHiddenShaftFrame = at(SceneId::HiddenShaft);
constexpr unsigned firstRoundedWallFrame = at(SceneId::RoundedWall);
constexpr unsigned firstGrazingRayFrame = at(SceneId::GrazingRay);
constexpr unsigned firstWallTipFrame = at(SceneId::WallTip);
constexpr unsigned firstOppositeTipFrame = at(SceneId::OppositeTip);
constexpr unsigned firstSightCutFrame = at(SceneId::SightCut);
constexpr unsigned firstCornerFrame = at(SceneId::Corner);
constexpr unsigned firstMemoryFrame = at(SceneId::Retreat);
constexpr unsigned firstLightingFrame = at(SceneId::Lighting);
constexpr unsigned firstLavaLightFrame = at(SceneId::LavaLight);
constexpr unsigned firstSkyFrame = at(SceneId::GrazingRay, 5);
constexpr unsigned endFrame = totalFrames();

constexpr unsigned decayStart = at(SceneId::FogDecay, 9);
constexpr unsigned decayEnd = at(SceneId::FogDecay, 57);
constexpr unsigned revisit = at(SceneId::FogDecay, 58);
constexpr unsigned restartMemory = at(SceneId::FogDecay, 60);
constexpr unsigned revisitAfterRestart = at(SceneId::FogDecay, 61);
constexpr unsigned instantMemory = at(SceneId::FogDecay, 62);
constexpr unsigned instantAfterRevisit = at(SceneId::FogDecay, 64);
constexpr unsigned restartInstant = at(SceneId::FogDecay, 66);

static_assert(firstBeaconFrame == 80 && firstLightingFrame == 1031 && firstLavaLightFrame == 1131 &&
              endFrame == 1144);

ActiveScene sceneAt(unsigned frame)
{
    unsigned offset = 0;
    for (const auto& scene : scenes)
    {
        if (frame < offset + scene.frames)
            return {&scene, frame - offset};
        offset += scene.frames;
    }
    return {&scenes[std::size(scenes) - 1], 0};
}

std::string captureName(unsigned frame)
{
    // Sample long scenes. Later scenes change with every frame, apart from the hop.
    constexpr unsigned sampling = 10;
    const auto kind = sceneAt(frame).scene->kind;
    if (frame % sampling != 0 && (frame < firstLightingFrame || kind == SceneKind::Hop))
        return {};
    char name[32];
    std::snprintf(name, sizeof(name), "frame-%04u.bmp", frame);
    return name;
}

constexpr bool within(unsigned frame, unsigned first, unsigned end)
{
    return frame >= first && frame < end;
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
        return {-6.46f, -13.67f + .045f * (float(frame) - at(SceneId::RoundedWall, 4))};
    if (frame < firstWallTipFrame)
        return {13, -15}; // A hidden wall runs close to a grazing sight ray.
    if (frame < firstOppositeTipFrame)
        return {11.15f, -14.32f}; // Rounded tip and three-way joint.
    if (frame < firstSightCutFrame)
        return {14.1f, -14.35f}; // Opposite tip and its joint with the frame.
    if (frame < firstCornerFrame)
        return {12.36f, -13.3f + .01f * (float(frame) - at(SceneId::SightCut, 32))};
    if (frame < firstMemoryFrame)
        return {-2.65f, -.65f - .01f * (frame - firstCornerFrame)};
    const bool seesPit = frame == firstMemoryFrame || frame == revisit || frame == revisitAfterRestart;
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

void poseLighting(unsigned index, const LevelLayout& layout, WorldFrame& visible, BoardView& view)
{
    const float radius = ballRadius;
    visible.ball.orientation = {1, 0, 0, 0};
    if (index < roomViews)
    {
        // Same ball in the north wall's shadow in both views.
        visible.ball.position = {0, layout.halfSize.y - radius - .08f, radius};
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
        visible.ball.position = {corner * (layout.halfSize - 1.3f * radius),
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

void poseMaterial(unsigned index, const LevelLayout& layout, WorldFrame& visible, BoardView& view)
{
    // Isolate the optical finish with a fixed pose next to the north-wall shadow.
    visible.ball.position = {0, layout.halfSize.y - 1.7f, ballRadius};
    visible.ball.orientation = {1, 0, 0, 0};
    visible.riseAboveSupport = 0;
    view.mode = CameraMode::TiltBoard;
    view.zoom = 1.9f;
    view.ballAppearance = materialChecks[index];
}

void poseBouncedLight(unsigned index, const LevelLayout& layout, WorldFrame& visible, BoardView& view)
{
    const auto pose = index / std::size(bounceMaterials);
    const auto finish = index % std::size(bounceMaterials);
    const float r = ballRadius;
    visible.riseAboveSupport = pose == 2 ? 1.5f * r : 0.f;
    visible.ball.position = {0, layout.halfSize.y - 1.35f * r, r + visible.riseAboveSupport};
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
    level.layout.halfSize = {8, 10};
    level.layout.holes = {{{.7f, 3.1f}, .86f}};
    auto maze = std::make_shared<MazeLayout>();
    maze->axes = {{{-1.5f, -.1f}, {-1.5f, 1.2f}}, {{-1.5f, 1.2f}, {3.5f, 1.2f}}};
    level.layout.maze = maze;
    return level;
}

LevelDefinition flatLevel()
{
    LevelDefinition level;
    level.layout.halfSize = {16, 20};
    level.layout.holes = {{{-5.f, 0.f}, 1.18f}}; // Outside the north-wall test view.
    return level;
}

LevelDefinition partitionLevel(float wallY)
{
    auto level = flatLevel();
    auto maze = std::make_shared<MazeLayout>();
    maze->axes = {{{-3, wallY}, {3, wallY}}};
    level.layout.maze = maze;
    return level;
}
} // namespace

void poseMarkerPreview(WorldFrame& visible, const GameSession& session, glm::vec2 point)
{
    visible.grassTrail = {}; // The pose does not follow the simulated contact path.
    // Boards without altars take the rest of the pose only.
    const auto& objects = session.level().layout.objects;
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
    writeCaptureManifest(false);
}

void RendererChecks::writeCaptureManifest(bool complete) const
{
    if (captureDirectory_.empty())
        return;
    const auto path =
        std::filesystem::path(std::u8string(captureDirectory_.begin(), captureDirectory_.end())) /
        "frames.txt";
    std::ofstream manifest(path, std::ios::trunc);
    manifest << (complete ? "complete" : "incomplete") << '\n';
    for (unsigned frame = 0; frame < endFrame; ++frame)
        if (const auto name = captureName(frame); !name.empty())
            manifest << name << '\n';
    manifest.close();
    if (!manifest)
        throw std::runtime_error("Could not write renderer capture manifest");
}

std::uint32_t RendererChecks::minimumImages() const
{
    return sceneAt(frame_).scene->minimumImages;
}

void RendererChecks::simulate(GameSession& session)
{
    const auto active = sceneAt(frame_);
    if (active.scene->kind == SceneKind::Hop)
    {
        // Launch once after six resting frames. Let the usual contact solver land the ball.
        session.step({.liftSpeed = active.local == 6 ? 4.f : 0.f});
        session.step({});
    }
    else if (active.scene->kind == SceneKind::Fall)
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
    const auto kind = sceneAt(frame_).scene->kind;
    if (kind == SceneKind::Fall)
        return;
    if (kind != SceneKind::Markers && kind != SceneKind::Sight)
    {
        visible.grassTrail = {}; // These poses do not follow the simulated contact path either.
        return;
    }
    if (kind == SceneKind::Markers)
    {
        poseMarkerPreview(visible, session);
        poseCheckpointCapture(frame_, session.level().layout.objects, visible);
        return;
    }
    poseMarkerPreview(visible, session, sightPoint(frame_));
    visible.tiltRadians = {0, 0};
    visible.riseAboveSupport = 0;
}

void RendererChecks::poseScene(WorldFrame& visible, BoardView& view, const LevelDefinition& level) const
{
    const auto active = sceneAt(frame_);
    if (frame_ < firstHiddenShaftFrame)
        view.mode = CameraMode::BehindGlass;
    if (active.scene->kind == SceneKind::Markers)
        poseMarkerView(frame_, view);
    else
        poseSightView(frame_, view);

    switch (active.scene->kind)
    {
    case SceneKind::Markers:
    case SceneKind::Sight:
        break;
    case SceneKind::NorthWall:
        poseNorthWall(active.local, visible, view);
        break;
    case SceneKind::Heat:
        poseHeat(false, visible, view);
        break;
    case SceneKind::GlassHeat:
        poseHeat(true, visible, view);
        break;
    case SceneKind::Fall:
        poseFall(view);
        break;
    case SceneKind::Lighting:
        poseLighting(active.local, level.layout, visible, view);
        break;
    case SceneKind::Hop:
        poseHop(visible, view);
        break;
    case SceneKind::Material:
        poseMaterial(active.local, level.layout, visible, view);
        break;
    case SceneKind::Bounce:
        poseBouncedLight(active.local, level.layout, visible, view);
        break;
    case SceneKind::Partition:
        posePartition(active.local, visible, view);
        break;
    case SceneKind::LavaLight:
        poseLavaLight(active.local, visible, view);
        break;
    case SceneKind::FloorMaterials:
        poseFloorMaterials(active.local, visible, view);
        break;
    }

    // Make lava and stars reproducible across GPU captures at different frame rates.
    view.ambientSeconds = float(std::min(frame_, firstLavaLightFrame)) / 60.f;
    // Keep the same grazing view and sky time at the two slider limits and default.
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
    if (frame_ == restartMemory || frame_ == restartInstant)
        fog.restart();
    const bool instant =
        frame_ < at(SceneId::Corner, 96) || frame_ == instantMemory || frame_ >= instantAfterRevisit;
    const double seconds = within(frame_, decayStart, decayEnd) ? 1. / 6 : 0;
    fog.advance(seconds, instant ? std::numeric_limits<float>::infinity() : 1.f);
}

bool RendererChecks::dropsSight() const
{
    // Drop a view during decay, on switching to instant mode and on restart at the same spot.
    return frame_ == decayStart + 1 || frame_ == instantAfterRevisit || frame_ == restartInstant;
}

std::string RendererChecks::capturePath() const
{
    if (captureDirectory_.empty())
        return {};
    const auto name = captureName(frame_);
    return name.empty() ? std::string{} : captureDirectory_ + "/" + name;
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
        if (session.level().layout.floorPatternSeed != mazeSeed)
            throw std::runtime_error("The renderer checks could not build their maze");
        SDL_Log("Seed %u ready in %.1f ms, %u loading frames", static_cast<unsigned>(mazeSeed),
                double(SDL_GetTicksNS() - loadStartNs_) / 1.e6, loadingFrames_);
        loadStartNs_ = 0;
    }
    const unsigned nextFrame = ++frame_;
    if (nextFrame >= endFrame)
    {
        writeCaptureManifest(true);
        return Lifecycle::Keep;
    }
    const auto active = sceneAt(nextFrame);
    if (active.local != 0)
        return Lifecycle::Keep;

    switch (active.scene->entry)
    {
    case SceneEntry::None:
        break;
    case SceneEntry::LoadMaze:
    {
        auto settings = session.level().physics;
        settings.terrain = {.8f, 3.2f};
        loadStartNs_ = SDL_GetTicksNS();
        loader.start(session.simulation(), settings, mazeSeed);
        SDL_SetWindowSize(window, 900, 700);
        break;
    }
    case SceneEntry::Shutdown:
        return Lifecycle::Shutdown;
    case SceneEntry::CornerLevel:
        session.show(cornerLevel());
        break;
    case SceneEntry::Suspend:
        return Lifecycle::Suspend;
    case SceneEntry::FlatLevel:
        session.show(flatLevel());
        break;
    case SceneEntry::FallLevel:
    {
        auto level = flatLevel();
        level.layout.spawn = {-7.5f, 0};
        session.show(level);
        break;
    }
    case SceneEntry::RestartKeepFog:
        session.restart(FogReset::Keep);
        break;
    // Show both sides of the partition only here so fog cannot hide a lighting leak.
    case SceneEntry::PartitionLevel:
        session.show(partitionLevel(0), false);
        break;
    case SceneEntry::LavaLightLevel:
    {
        auto level = partitionLevel(1.72f);
        level.layout.holes = {{{0.f, 0.f}, 1.18f}};
        session.show(level, false);
        break;
    }
    case SceneEntry::MaterialLevel:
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
