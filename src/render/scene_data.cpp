#include "render/scene_data.h"
#include "level/altar.h"
#include "play/hold_trigger.h"
#include "view/altar_sites.h"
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

void packTrail(SceneData& scene, const WorldFrame& world)
{
    const auto path = world.grassTrail.samples();
    const float width = .82f * ballRadius;
    scene.trailCount = static_cast<int>(path.size());
    scene.trailScale = 1.f / width;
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
        bounds.low = glm::min(bounds.low, end - width);
        bounds.high = glm::max(bounds.high, end + width);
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
    scene.altars[gpu::startSite].tint = glm::convertSRGBToLinear(startTint);
    scene.altars[gpu::startSite].highlight = 1;
    scene.altars[gpu::goalSite].tint = glm::convertSRGBToLinear(goalTint(world.finished));
    // A site without an altar keeps a zero radius.
    for (const auto& [site, object] : altarSites(level.objects))
    {
        const auto& source = *level.objects[object];
        const auto& state = world.objects[object];
        const bool respawnsHere = world.respawnObject == object;
        auto& altar = scene.altars[site];
        altar.center = source.seat().center;
        altar.radius = source.seat().radius;
        if (site == gpu::startSite)
            altar.highlight = respawnsHere ? 1.f : 0.f;
        else if (site == gpu::goalSite)
        {
            altar.progress = state.hold;
            altar.capture = world.finished ? 2.f : state.occupied ? 1.f : 0.f;
        }
        else
        {
            const bool inZone = state.hold > 0 || ballInZone(source.holdRule()->zone, world);
            altar.progress = checkpointProgress(world, object);
            altar.tint = glm::convertSRGBToLinear(checkpointTint(respawnsHere));
            altar.highlight = state.visited ? 1.f : 0.f;
            altar.capture = inZone ? 1.f : 0.f;
        }
    }

    const auto phrases = altarRunePhrases(level.floorPatternSeed);
    for (std::size_t site = 0; site < phrases.size(); ++site)
    {
        scene.altars[site].runes = packRunes(phrases[site]);
        scene.altars[site].pulse = pulses[site];
    }
}

// Radius of the braking bottom of the goal cup.
float cupRadius(const BoardObjects& objects)
{
    const auto* goal = firstOf<GoalAltar>(objects);
    return goal ? goal->seat().radius * goal->seat().centerMaterialRadius : 0.f;
}
} // namespace

glm::vec3 goalTint(bool finished)
{
    return finished ? glm::vec3(.65f, 1, .45f) : glm::vec3(1, .77f, .29f);
}

glm::vec3 checkpointTint(bool active)
{
    return active ? respawnTint : inactiveCheckpointTint;
}

float checkpointProgress(const WorldFrame& world, std::size_t object)
{
    return world.respawnObject == object ? 1.f : world.objects[object].hold;
}

bool ballAboveLava(const WorldFrame& world)
{
    return world.ball.position.z + ballRadius > lavaHeight;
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
    scene.worldToBoard = glm::transpose(camera.board); // Pure rotation in both cameras.
    scene.lightDirection = camera.lightDirection;
    scene.shadowTexelSize = shadow.texelSize;
    scene.eye = camera.eye;
    scene.shadowSlopeScale = shadow.slopeScale;
    scene.roomUp = camera.roomUp;
    scene.skyBrightness = view.skyBrightness;

    scene.boardSize = 2.0f * level.halfSize;
    scene.lavaLevel = lavaHeight;
    scene.smoothResistance = rolling(BoardMaterial::Smooth);
    scene.roughResistance = rolling(BoardMaterial::Grip);
    scene.cupResistance = rolling(BoardMaterial::Cup);
    scene.cupRadius = cupRadius(level.objects);
    scene.gravelRadius = GardenGrid::gravelRadius;
    scene.floorPattern = level.floorPatternSeed.has_value();
    scene.frameHalfWidth = .5f * boardWallThickness;
    scene.cornerRadius = boardCornerRadius;
    scene.wallHeight = frame.drawing.mesh->wallHeight();
    scene.throatScale = throatScale;
    scene.lavaLightReach = LavaLightGrid::reach;
    scene.contactScale = passes.contactScale;
    packAltars(scene, level, world, passes.altarPulses);
    scene.sight = passes.sight;

    if (world.fall)
        scene.lavaImpact = glm::vec2(world.fall->origin);
    scene.lavaFlash = lavaFlash(world);
    scene.seconds = view.ambientSeconds;
    scene.skyOffset = camera.skyOffset;
    scene.galaxySpin = sky.spin;
    scene.cloudDrift = sky.drift;
    scene.meteorLight = sky.meteorLight;
    scene.meteorHead = sky.meteorHead;
    scene.meteorDirection = sky.meteorDirection;
    scene.framebufferSize = {float(extent.width), float(extent.height)};

    scene.ballCenter = world.ball.position;
    scene.ballRadius = ballAboveLava(world) ? ballRadius : 0.f;
    scene.ballColor = glm::convertSRGBToLinear(ball.color);
    scene.ballPanels = ball.panels;
    scene.ballRoughness = ball.roughness;
    scene.ballMetallic = ball.metallic;
    scene.ballLightSize = {float(ballLightExtent.width),
                           float(ballLightExtent.height / gpu::ballLightSlices)};
    scene.boardToBall = glm::transpose(glm::mat4_cast(world.ball.orientation));
    packTrail(scene, world);
    scene.linearShadows = passes.linearShadows;
    scene.wireframe = view.wireframe;

    const auto regions = frame.drawing.mesh->materialRegions();
    for (std::size_t i = 0; i < regions.size(); ++i)
    {
        const auto& region = regions[i];
        const auto paint = appearance(region.material);
        scene.materialRegions[i] = {region.center, region.radius, paint.a,
                                    glm::convertSRGBToLinear(glm::vec3(paint)), 0};
    }
    return scene;
}
} // namespace vt
