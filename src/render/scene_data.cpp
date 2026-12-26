#include "render/scene_data.h"
#include "play/hold_trigger.h"
#include "view/lava_flash.h"
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/color_space.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/matrix.hpp>

namespace vt
{
namespace
{
using gpu::SceneData;
using gpu::trailBlock;

constexpr glm::vec3 startTint{.18f, .58f, 1.00f};
constexpr glm::vec3 respawnTint{.58f, .95f, 1.00f};
constexpr glm::vec3 inactiveCheckpointTint{.69f, .51f, 1};

void packTrail(SceneData& scene, const WorldFrame& world, float ballRadius)
{
    const auto path = world.grassTrail.samples();
    const float width = .82f * ballRadius;
    scene.trailParams = {float(path.size()), 1.f / width, 0, 0};
    for (std::size_t i = 0; i < path.size(); ++i)
    {
        const auto& sample = path[i];
        const auto end = sample.point;
        const auto begin = sample.start ? end : path[i - 1].point;
        const float length2 = glm::dot(end - begin, end - begin);
        const float age = float(world.tick - sample.tick) / GrassTrail::lifetimeTicks;
        scene.trailPoints[i] = {end, age, length2 > 1.e-12f ? 1.f / length2 : 0.f};
        // Include the segment crossing each block boundary, even on a fast straight run.
        auto& bounds = scene.trailBounds[i / trailBlock];
        if (i % trailBlock == 0)
            bounds = {begin - width, begin + width};
        bounds = {glm::min(glm::vec2(bounds), end - width),
                  glm::max(glm::vec2(bounds.z, bounds.w), end + width)};
    }
}

glm::uvec2 packRunes(const AltarRunePhrase& phrase)
{
    constexpr std::size_t glyphsPerWord = 6;
    glm::uvec2 words{0};
    for (std::size_t slot = 0; slot < phrase.size(); ++slot)
        words[static_cast<glm::length_t>(slot / glyphsPerWord)] |= std::uint32_t(phrase[slot])
                                                                   << (5u * (slot % glyphsPerWord));
    return words;
}

void packAltars(SceneData& scene, const LevelDefinition& level, const WorldFrame& world,
                const AltarPulses::Strengths& pulses)
{
    auto& start = scene.altars[gpu::startSite];
    start.center = level.start;
    start.radius = level.startRadius;
    start.tint = glm::convertSRGBToLinear(startTint);
    start.highlight = world.activeCheckpoint ? 0.f : 1.f;

    auto& goal = scene.altars[gpu::goalSite];
    goal.center = level.goal;
    goal.radius = level.goalRadius;
    goal.progress = world.goalHold;
    goal.tint = glm::convertSRGBToLinear(goalTint(world.goal));
    goal.capture = world.goal == GoalState::Complete ? 2.f : world.goal == GoalState::InGoal ? 1.f : 0.f;

    for (std::size_t i = 0; i < level.checkpoints.size(); ++i)
    {
        const auto& pad = level.checkpoints[i];
        const bool inZone =
            world.chargingCheckpoint == i || ballInZone(HoldZone{pad.center, pad.captureRadius()}, world);
        auto& checkpoint = scene.altars[gpu::firstCheckpointSite + i];
        checkpoint.center = pad.center;
        checkpoint.radius = pad.radius;
        checkpoint.progress = checkpointProgress(world, i);
        checkpoint.tint = glm::convertSRGBToLinear(checkpointTint(world.activeCheckpoint == i));
        checkpoint.highlight = world.visitedCheckpoints[i] ? 1.f : 0.f;
        checkpoint.capture = inZone ? 1.f : 0.f;
    }

    const auto phrases = altarRunePhrases(level.floorPatternSeed);
    for (std::size_t site = 0; site < phrases.size(); ++site)
    {
        scene.altars[site].runes = packRunes(phrases[site]);
        scene.altars[site].pulse = pulses[site];
    }
}

} // namespace

glm::vec3 goalTint(GoalState goal)
{
    return goal == GoalState::Complete ? glm::vec3(.65f, 1, .45f) : glm::vec3(1, .77f, .29f);
}

glm::vec3 checkpointTint(bool active)
{
    return active ? respawnTint : inactiveCheckpointTint;
}

float checkpointProgress(const WorldFrame& world, std::size_t index)
{
    if (world.activeCheckpoint == index)
        return 1.f;
    return world.chargingCheckpoint == index ? world.checkpointHold : 0.f;
}

bool ballAboveLava(const LevelDefinition& level, const WorldFrame& world)
{
    return world.ball.position.z + level.ball.radius > lavaHeight;
}

glm::vec4 appearance(BoardMaterial material)
{
    switch (material)
    {
    case BoardMaterial::Smooth:
        return {1, 1, 1, gpu::finishSmooth};
    case BoardMaterial::Hole:
        return {.26f, .22f, .20f, gpu::finishPlain};
    case BoardMaterial::Grip:
        return {1, 1, 1, gpu::finishRough}; // Both floor finishes share one physical scale.
    case BoardMaterial::Cup:
        return {.40f, .34f, .19f, gpu::finishCup};
    case BoardMaterial::Border:
        return {.23f, .38f, .45f, gpu::finishPlain};
    }
    return glm::vec4(1);
}

SceneData makeSceneData(VkExtent2D extent, const FrameScene& frame, const BoardCamera& camera,
                        const ScenePassInputs& passes)
{
    const auto& level = frame.level;
    const auto& world = frame.world;
    const auto& view = frame.view;
    const auto shadow = makeShadowProjection(camera, level, world);
    const auto& ball = view.ballAppearance;
    const auto sky = makeSkyMotion(view.ambientSeconds, float(extent.width) / extent.height);
    const auto rolling = [&level](BoardMaterial material)
    { return level.surfaces[static_cast<std::size_t>(material)].rollingResistance; };
    SceneData scene{};
    scene.viewProjection = camera.viewProjection;
    scene.lightViewProjection = shadow.viewProjection;
    scene.lightDirection = glm::vec4(camera.lightDirection, 0);
    scene.eye = glm::vec4(camera.eye, 1);
    scene.boardSize = glm::vec4(2.0f * level.halfSize, standardBallRadius, lavaHeight);
    scene.floorFinish = {rolling(BoardMaterial::Smooth), rolling(BoardMaterial::Grip),
                         level.floorPatternSeed ? 1.f : 0.f, GardenGrid::gravelRadius};
    scene.cup = {level.goalDepth > 0 ? level.goalRadius * cupMaterialRadiusFactor : 0.f,
                 rolling(BoardMaterial::Cup)};
    scene.wireframe = view.wireframe ? 1.f : 0.f;
    scene.skyOffset = glm::vec4(camera.skyOffset, float(extent.width), float(extent.height));
    scene.skyMotion = {sky.spin, sky.drift, sky.meteorLight};
    scene.meteor = {sky.meteorHead, sky.meteorDirection};
    scene.sight = passes.sight;
    scene.shadow = {shadow.texelSize, shadow.slopeScale, passes.linearShadows ? 1.f : 0.f, 0.f};
    scene.roomUp = camera.roomUp;
    scene.skyBrightness = view.skyBrightness;
    scene.ball = glm::vec4(world.ball.position, ballAboveLava(level, world) ? level.ball.radius : 0.f);
    scene.contact = glm::vec4(passes.contact, throatScale, LavaLightGrid::reach);
    scene.worldToBoard = glm::transpose(camera.board); // Pure rotation in both cameras.
    scene.ballPaint = {glm::convertSRGBToLinear(ball.color), ball.panels ? 1.f : 0.f};
    scene.ballFinish = {ball.roughness, ball.metallic, float(ballLightExtent.width),
                        float(ballLightExtent.height / gpu::ballLightSlices)};
    scene.boardToBall = glm::transpose(glm::mat4_cast(world.ball.orientation));
    scene.masonry = {.5f * boardWallThickness, boardCornerRadius, 0, 0};
    packTrail(scene, world, level.ball.radius);
    packAltars(scene, level, world, passes.altarPulses);
    scene.lava = {glm::vec2(world.fallOrigin), lavaFlash(world), view.ambientSeconds};
    const auto regions = frame.drawing.mesh->materialRegions();
    for (std::size_t i = 0; i < regions.size(); ++i)
    {
        const auto& region = regions[i];
        scene.materialRegions[i] = {region.center, region.radius, 0};
        scene.regionAppearance[i] = glm::convertSRGBToLinear(appearance(region.material));
    }
    return scene;
}
} // namespace vt
