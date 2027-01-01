#include "render/board_renderer.h"
#include "board_shaders.h"
#include "render/board_vertices.h"
#include "render/scene_data.h"
#include "render/vk/barriers.h"
#include "render/vk/descriptors.h"
#include "render/vk/vulkan_helpers.h"
#include "view/altar_sites.h"
#include <array>
#include <cstddef>
#include <functional>
#include <future>
#include <glm/common.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/color_space.hpp>
#include <glm/gtc/quaternion.hpp>
#include <iterator>
#include <utility>

namespace vt
{
namespace
{
using namespace boardvk;

using gpu::SceneData;

constexpr VkShaderStageFlags drawStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
constexpr BoardDrawRange screenTriangle{0, 3}; // The shader ignores the vertices.

// Walls before the floor, so that the depth test drops the pixels they hide before shading. Where surfaces
// meet at the same depth, the later one stays: the floor wins its seams with the walls and pits.
constexpr std::array opaqueSurfaceOrder{BoardSurface::Body, BoardSurface::WallTop, BoardSurface::InnerWall,
                                        BoardSurface::Lava, BoardSurface::Hole,    BoardSurface::Frame,
                                        BoardSurface::Floor};
static_assert(
    []
    {
        std::array<bool, static_cast<std::size_t>(BoardSurface::Count)> seen{};
        for (const auto surface : opaqueSurfaceOrder)
        {
            const auto id = static_cast<std::size_t>(surface);
            if (id >= seen.size() || seen[id])
                return false;
            seen[id] = true;
        }
        return opaqueSurfaceOrder.size() == seen.size();
    }());

// How board.frag draws a surface.
constexpr int partOf(BoardSurface surface, bool nearAltar)
{
    switch (surface)
    {
    case BoardSurface::Floor:
        return nearAltar ? gpu::partAltarFloor : gpu::partFloor;
    case BoardSurface::Hole:
        return gpu::partPit;
    case BoardSurface::Lava:
        return gpu::partLava;
    default:
        return nearAltar ? gpu::partAltarWall : gpu::partWall;
    }
}

Pipeline makePart(PipelineBuilder& pipelines, VkRenderPass pass, VkPipelineLayout layout, PipelineDesc desc,
                  int part)
{
    constexpr const char* names[] = {"floor", "walls", "altar floor", "altar walls",
                                     "pits",  "lava",  "ball",        "night sky"};
    static_assert(std::size(names) == gpu::partCount);
    const VkSpecializationMapEntry entry{0, 0, sizeof(part)};
    const VkSpecializationInfo constants{1, &entry, sizeof(part), &part};
    desc.name = names[part];
    desc.fragmentConstants = &constants;
    return pipelines.make(pass, layout, desc);
}

glm::mat4 modelMatrix(const glm::mat4& board, glm::vec3 position, glm::vec3 scale,
                      glm::quat orientation = glm::quat(1, 0, 0, 0))
{
    return glm::scale(board * glm::translate(glm::mat4(1), position) * glm::mat4_cast(orientation), scale);
}
} // namespace

BoardRenderer::BoardRenderer(const GraphicsDevice& gpu, PipelineBuilder& pipelines, VkRenderPass scenePass)
    : turf_(gpu), sky_(gpu, pipelines), contacts_(gpu, pipelines), shadows_(gpu, pipelines),
      ballLight_(gpu, ballLightExtent, VK_FORMAT_R8G8B8A8_UNORM, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                 VK_SAMPLER_ADDRESS_MODE_REPEAT),
      visibilityMask_(gpu, pipelines),
      scene_(gpu, sizeof(SceneData), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
             VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT),
      shapes_(gpu)
{
    createDescriptors(gpu.device());
    createBallLightPipeline(pipelines);
    createScenePipelines(pipelines, scenePass);
}

void BoardRenderer::createDescriptors(VkDevice device)
{
    constexpr auto storage = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    constexpr DescriptorSlot slots[] = {{gpu::sceneBinding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, drawStages},
                                        {gpu::shadowMapBinding},
                                        {gpu::materialMapBinding, storage},
                                        {gpu::sightMaskBinding},
                                        {gpu::skyBinding},
                                        {gpu::contactMapBinding},
                                        {gpu::geometryMapBinding},
                                        {gpu::ballLightBinding},
                                        {gpu::lavaLightsBinding, storage},
                                        {gpu::gardenBinding},
                                        {gpu::gardenGridBinding, storage},
                                        {gpu::materialLooksBinding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER}};
    descriptorLayout_ = makeDescriptorLayout(device, slots);
    descriptorPool_ = makeDescriptorPool(device, slots);
    descriptors_ = allocateDescriptors(device, descriptorPool_, descriptorLayout_);
    // setMesh() binds the tables of the level.
    bindUniforms(device, descriptors_, gpu::sceneBinding, {scene_, 0, sizeof(SceneData)});
    bindImage(device, descriptors_, gpu::shadowMapBinding, shadows_.descriptor());
    bindImage(device, descriptors_, gpu::sightMaskBinding, visibilityMask_.descriptor());
    bindImage(device, descriptors_, gpu::skyBinding, sky_.descriptor());
    bindImage(device, descriptors_, gpu::contactMapBinding, contacts_.descriptor());
    bindImage(device, descriptors_, gpu::geometryMapBinding, contacts_.geometry());
    bindImage(device, descriptors_, gpu::ballLightBinding, ballLight_.descriptor());
    bindImage(device, descriptors_, gpu::gardenBinding, turf_.descriptor());

    const VkPushConstantRange drawData{drawStages, 0, sizeof(gpu::DrawData)};
    layout_ = makePipelineLayout(device, descriptorLayout_, {&drawData, 1});
}

void BoardRenderer::createBallLightPipeline(PipelineBuilder& pipelines)
{
    ballLightPipeline_ = pipelines.make(ballLight_.pass(), layout_,
                                        {.name = "ball light",
                                         .vertexShader = shaders::fullscreenVertex,
                                         .fragmentShader = shaders::ballLightFragment,
                                         .blend = replaceColor()});
}

void BoardRenderer::setMesh(const GraphicsDevice& gpu, const BoardDrawing& drawing)
{
    if (drawing.mesh == mesh_)
        return;
    LevelBuffer level(gpu, drawing);
    // Submitted frames still read the previous level.
    if (mesh_)
        check(vkDeviceWaitIdle(gpu.device()));
    level.bindTables(gpu.device(), descriptors_);
    level_ = std::move(level);
    visibilityMask_.setMesh(gpu, *drawing.mesh);
    contacts_.setMesh(*drawing.mesh);
    mesh_ = drawing.mesh;
}

void BoardRenderer::createScenePipelines(PipelineBuilder& pipelines, VkRenderPass scenePass)
{
    PipelineDesc desc{.vertexShader = shaders::boardVertex,
                      .fragmentShader = shaders::boardFragment,
                      .vertexBuffers = boardVertexBuffers,
                      .vertexAttributes = boardVertexAttributes,
                      .cull = VK_CULL_MODE_BACK_BIT,
                      .depth = DepthTest{.compare = VK_COMPARE_OP_LESS_OR_EQUAL}};
    // By far the largest shaders. Compile the parts at the same time, each on a thread of its own.
    std::array<std::future<Pipeline>, gpu::partCount> parts;
    for (int part = 0; part < gpu::partCount; ++part)
        parts[part] = std::async(std::launch::async, makePart, std::ref(pipelines), scenePass,
                                 VkPipelineLayout(layout_), desc, part);

    // Blended geometry tests against the opaque depth without writing.
    desc.name = "beacons";
    desc.fragmentShader = shaders::beaconFragment;
    desc.cull = VK_CULL_MODE_NONE;
    desc.depth = DepthTest{.write = false};
    desc.blend.blendEnable = VK_TRUE;
    desc.blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    desc.blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    desc.blend.colorBlendOp = VK_BLEND_OP_ADD;
    // Scene alpha holds direct visibility. Beacons attenuate refraction behind them.
    desc.blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    desc.blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    desc.blend.alphaBlendOp = VK_BLEND_OP_ADD;
    overlayPipeline_ = pipelines.make(scenePass, layout_, desc);

    // Resolve the thin halo even at 16-bit depth.
    desc.name = "lava glow";
    desc.fragmentShader = shaders::lavaGlowFragment;
    desc.depth->compare = VK_COMPARE_OP_LESS_OR_EQUAL;
    // Add light from the cracks without changing the underlying heat mask.
    desc.blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    desc.blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    glowPipeline_ = pipelines.make(scenePass, layout_, desc);
    for (int part = 0; part < gpu::partCount; ++part)
        opaquePipelines_[part] = parts[part].get();
}

void BoardRenderer::releaseCompletedUploads() noexcept
{
    // A retired swapchain cannot recycle the frame that submitted the upload.
    turf_.releaseCompletedUpload();
    level_.releaseCompletedUpload();
}

void BoardRenderer::prepare(VkCommandBuffer commands, VkExtent2D extent, const FrameScene& frame,
                            const BoardCamera& camera)
{
    const auto& view = frame.view;
    turf_.prepare(commands);
    level_.upload(commands);
    sky_.record(commands);
    contacts_.record(commands, level_);
    // The main shader statically samples these descriptors even in its sky-only
    // branch. Initialize their layouts on the first frame, then reuse them.
    const bool skyPreview = view.skyOnly && lightingTargetsReady_;
    if (!skyPreview)
        visibilityMask_.record(commands, frame.sight);
    altarVisuals_ = frame.drawing.altars.visuals(frame.drawing.mesh->objects(), frame.world);
    const SceneData scene =
        makeSceneData(extent, frame, camera,
                      {.sight = visibilityMask_.mapping(),
                       .contactScale = contacts_.scale(),
                       .linearShadows = shadows_.linear(),
                       .altarPulses = altarPulses_.update(frame.drawing.altars, frame.world,
                                                          view.ambientSeconds, frame.attempt)},
                      altarVisuals_);
    board_ = camera.board;
    writeScene(commands, scene);
    if (skyPreview)
        return;
    castShadows(commands, frame.world, scene.lightViewProjection);
    lightFromBall(commands);
    lightingTargetsReady_ = true;
}

void BoardRenderer::writeScene(VkCommandBuffer commands, const SceneData& scene)
{
    // Replace the uniforms in command order: wait for earlier frames' reads, then publish the new values.
    constexpr VkPipelineStageFlags shaderStages =
        VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    constexpr Access write{VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT};
    memoryBarrier(commands, {shaderStages, 0}, write);
    vkCmdUpdateBuffer(commands, scene_, 0, sizeof(SceneData), &scene);
    memoryBarrier(commands, write, {shaderStages, VK_ACCESS_UNIFORM_READ_BIT});
}

void BoardRenderer::castShadows(VkCommandBuffer commands, const WorldFrame& world,
                                const glm::mat4& worldToLight) const
{
    const auto pass = shadows_.begin(commands);
    level_.bindVertices(commands);
    for (const auto range : level_.surfaces())
        if (range.count)
            shadows_.cast(commands, range, worldToLight * board_);
    shapes_.bindVertices(commands);
    if (ballAboveLava(world, mesh_.get()))
        shadows_.cast(commands, shapes_.ball(),
                      worldToLight * modelMatrix(board_, world.ball.position, glm::vec3(ballRadius)));
}

// Only the main pass samples this target. It reads the current shadow map.
void BoardRenderer::lightFromBall(VkCommandBuffer commands) const
{
    const auto pass = ballLight_.begin(commands);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, ballLightPipeline_);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &descriptors_, 0,
                            nullptr);
    vkCmdDraw(commands, 3, 1, 0, 0);
}

void BoardRenderer::draw(VkCommandBuffer commands, const FrameScene& frame) const
{
    const auto& world = frame.world;
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &descriptors_, 0,
                            nullptr);
    // The ball, walls and floor write depth. The ball hides the floor below it, and the sky fills the rest.
    shapes_.bindVertices(commands);
    if (!frame.view.skyOnly && ballAboveLava(world, mesh_.get()))
    {
        bindPart(commands, gpu::partBall);
        drawRange(commands, shapes_.ball(),
                  modelMatrix(board_, world.ball.position, glm::vec3(ballRadius), world.ball.orientation),
                  {.mode = gpu::drawBall});
    }
    if (!frame.view.skyOnly)
    {
        drawSurfaces(commands);
        shapes_.bindVertices(commands);
    }
    bindPart(commands, gpu::partSky);
    drawRange(commands, screenTriangle, board_, {.mode = gpu::drawSky});
    if (frame.view.skyOnly)
        return;
    if (level_.glow().count)
    {
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, glowPipeline_);
        level_.bindVertices(commands);
        drawRange(commands, level_.glow(), board_, {.mode = gpu::drawLavaGlow});
    }
    drawBeacons(commands, frame);
}

void BoardRenderer::bindPart(VkCommandBuffer commands, int part) const
{
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, opaquePipelines_[part]);
}

void BoardRenderer::drawSurfaces(VkCommandBuffer commands) const
{
    level_.bindVertices(commands);
    for (const auto surface : opaqueSurfaceOrder)
        for (const auto& batch : level_.batches())
            if (batch.surface == surface)
            {
                bindPart(commands, partOf(surface, batch.nearAltar));
                drawRange(commands, batch.range, board_,
                          {.mode = gpu::drawSurface, .material = static_cast<int>(batch.material)});
            }
}

void BoardRenderer::drawBeacons(VkCommandBuffer commands, const FrameScene& frame) const
{
    const auto& mesh = *frame.drawing.mesh;
    const float glassHeight = boardGlassHeight(mesh);
    // Alpha-blend beacons with soft cone edges so both inactive and active beams
    // stay clearly readable in daylight and glow softly in dark fog.
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, overlayPipeline_);
    shapes_.bindVertices(commands);
    for (const auto& visual : altarVisuals_)
    {
        if (!visual || !visual->beaconProgress)
            continue;
        const float progress = *visual->beaconProgress;
        const float base = mesh.floorHeight(visual->center) + .012f;
        const float height = beaconHeight(glassHeight - base, progress);
        if (height <= 0.f)
            continue;
        const float radius = visual->radius * .27f;
        drawRange(commands, shapes_.beacon(),
                  modelMatrix(board_, {visual->center, base}, {radius, radius, height}),
                  {.mode = gpu::drawBeacon,
                   .color = {visual->tint, glm::mix(.36f, .60f, progress)},
                   .progress = progress});
    }
}

void BoardRenderer::drawRange(VkCommandBuffer commands, BoardDrawRange range, const glm::mat4& model,
                              const Paint& paint) const
{
    const gpu::DrawData push{.model = model,
                             .color = glm::convertSRGBToLinear(paint.color),
                             .mode = paint.mode,
                             .progress = paint.progress,
                             .material = paint.material};
    vkCmdPushConstants(commands, layout_, drawStages, 0, sizeof(push), &push);
    vkCmdDraw(commands, range.count, 1, range.first, 0);
}
} // namespace vt
