#include "render/scene_data.h"
#include "level/altar.h"
#include "level/altar_runes.h"
#include "view/altar_sites.h"
#include "view/garden_grid.h"
#include "view/lava_flash.h"
#include "view/lava_light.h"
#include "view/shadow_projection.h"
#include "view/sky_motion.h"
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

void packTrail(SceneData& scene, const WorldFrame& world)
{
    const auto path = world.grassTrail.samples();
    constexpr float width = .82f * ballRadius; // From the middle of the trail to its edge.
    constexpr float standstill = 1.e-12f;      // Squared metres. Shorter segments are single prints.
    scene.trailCount = static_cast<int>(path.size());
    scene.trailScale = 1.f / width;
    for (std::size_t i = 0; i < path.size(); ++i)
    {
        const auto& sample = path[i];
        const auto end = sample.point;
        const auto begin = sample.start ? end : path[i - 1].point;
        const float length2 = glm::dot(end - begin, end - begin);
        const float age = float(world.tick - sample.tick) / GrassTrail::lifetimeTicks;
        scene.trailPoints[i] = {end, age, length2 > standstill ? 1.f / length2 : 0.f};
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
    constexpr std::size_t glyphsPerWord = gpu::runeGlyphsPerWord;
    static_assert(altarRuneSlots <= 2 * glyphsPerWord && glyphsPerWord * gpu::runeBitsPerGlyph <= 32 &&
                  elderFutharkCount <= (1u << gpu::runeBitsPerGlyph));
    glm::uvec2 words{0};
    for (std::size_t slot = 0; slot < phrase.size(); ++slot)
        words[static_cast<glm::length_t>(slot / glyphsPerWord)] |=
            std::uint32_t(phrase[slot]) << (gpu::runeBitsPerGlyph * (slot % glyphsPerWord));
    return words;
}

void packAltars(SceneData& scene, const AltarLayout& altars, const AltarVisuals& visuals,
                const AltarPulses::Strengths& pulses)
{
    // A site without an altar keeps a zero radius.
    for (std::size_t site = 0; site < visuals.size(); ++site)
        if (const auto& visual = visuals[site])
        {
            auto& altar = scene.altars[site];
            altar.center = visual->center;
            altar.radius = visual->radius;
            altar.tint = glm::convertSRGBToLinear(visual->tint);
            altar.progress = visual->progress;
            altar.highlight = visual->highlight;
            altar.capture = visual->capture;
        }

    const auto& phrases = altars.runes();
    for (std::size_t site = 0; site < phrases.size(); ++site)
    {
        scene.altars[site].runes = packRunes(phrases[site]);
        scene.altars[site].pulse = pulses[site];
    }
}
} // namespace

bool ballAboveLava(const WorldFrame& world, const BoardMesh* mesh)
{
    const float height = mesh ? mesh->pitLossHeight(glm::vec2(world.ball.position)) : lavaHeight;
    return world.ball.position.z + ballRadius > height;
}

SceneData makeSceneData(VkExtent2D extent, const FrameScene& frame, const BoardCamera& camera,
                        const ScenePassInputs& passes, const AltarVisuals& visuals)
{
    const auto& mesh = *frame.drawing.mesh;
    const auto& world = frame.world;
    const auto& view = frame.view;
    const auto shadow = makeShadowProjection(camera, mesh, world);
    const auto& ball = view.ballAppearance;
    const auto sky = makeSkyMotion(view.ambientSeconds, float(extent.width) / extent.height);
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

    scene.boardSize = 2.0f * mesh.halfSize();
    scene.lavaLevel = lavaHeight;
    if (const auto& cup = frame.drawing.altars.cup())
    {
        scene.cupMaterial = static_cast<int>(cup->material);
        scene.cupRadius = cup->area.radius;
    }
    scene.gravelRadius = GardenGrid::gravelRadius;
    scene.frameHalfWidth = .5f * boardWallThickness;
    scene.wallHeight = mesh.wallHeight();
    scene.lavaImpactPit = -1;
    scene.lavaLightReach = LavaLightGrid::reach;
    scene.contactScale = passes.contactScale;
    packAltars(scene, frame.drawing.altars, visuals, passes.altarPulses);
    scene.sight = passes.sight;

    if (world.fall)
    {
        scene.lavaImpact = glm::vec2(world.fall->origin);
        if (const auto pit = mesh.pitAt(scene.lavaImpact))
            scene.lavaImpactPit = static_cast<int>(*pit);
    }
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
    scene.ballVisible = ballAboveLava(world, &mesh);
    scene.ballColor = glm::convertSRGBToLinear(ball.color);
    scene.ballGold = ball.gold.value_or(-1.f);
    scene.ballRoughness = ball.roughness;
    scene.ballMetallic = ball.metallic;
    scene.ballLightSize = {float(ballLightExtent.width),
                           float(ballLightExtent.height / gpu::ballLightSlices)};
    scene.boardToBall = glm::transpose(glm::mat4_cast(world.ball.orientation));
    packTrail(scene, world);
    scene.linearShadows = passes.linearShadows;
    scene.wireframe = view.wireframe;

    scene.materialMapSize = frame.drawing.mesh->materialMap().size();
    return scene;
}
} // namespace vt
