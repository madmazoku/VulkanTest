#include "render/board_renderer.h"
#include "board_shaders.h"
#include "render/scene_data.h"
#include "render/vk/descriptors.h"
#include "render/vk/pipeline.h"
#include "render/vk/vulkan_helpers.h"
#include "view/altar_sites.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <glm/common.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/color_space.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <utility>
#include <vector>

namespace vt
{
namespace
{
using namespace boardvk;

using gpu::SceneData;

// Surface IDs index mesh ranges and shader data. The rendering order can be tuned separately.
constexpr std::array opaqueSurfaceOrder{BoardSurface::Floor, BoardSurface::Frame,     BoardSurface::Hole,
                                        BoardSurface::Lava,  BoardSurface::InnerWall, BoardSurface::WallTop};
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

// Level buffer order: material map and table, garden, light grid, vertices. The blocks use the std430 layout.
static_assert(sizeof(LavaLightGrid::ranges) % 16 == 0 && sizeof(glm::ivec4) == 16 && sizeof(glm::vec4) == 16);

constexpr VkVertexInputBindingDescription vertexBuffers[] = {
    {0, sizeof(BoardVertex), VK_VERTEX_INPUT_RATE_VERTEX}};
constexpr VkVertexInputAttributeDescription vertexAttributes[] = {
    {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(BoardVertex, position)},
    {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(BoardVertex, normal)},
    {2, 0, VK_FORMAT_R32_SFLOAT, offsetof(BoardVertex, opacity)},
    {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(BoardVertex, materialPoint)}};

void sphere(std::vector<BoardVertex>& v)
{
    constexpr int rows = 32, columns = 48;
    auto point = [](int row, int col)
    {
        const float phi = glm::pi<float>() * float(row) / rows;
        const float theta = glm::two_pi<float>() * float(col) / columns;
        return glm::vec3(std::sin(phi) * std::cos(theta), std::sin(phi) * std::sin(theta), std::cos(phi));
    };
    for (int y = 0; y < rows; ++y)
    {
        for (int x = 0; x < columns; ++x)
        {
            const auto a = point(y, x), b = point(y + 1, x);
            const auto c = point(y + 1, x + 1), d = point(y, x + 1);
            for (auto p : {a, b, c, a, c, d})
                v.push_back({p, p});
        }
    }
}

void beaconColumn(std::vector<BoardVertex>& v)
{
    constexpr int sides = 32;
    for (int i = 0; i < sides; ++i)
    {
        const float a = glm::two_pi<float>() * float(i) / sides;
        const float b = glm::two_pi<float>() * float(i + 1) / sides;
        const glm::vec2 p{std::cos(a), std::sin(a)}, q{std::cos(b), std::sin(b)};
        const glm::vec3 nP = glm::normalize(glm::vec3(p, .5f));
        const glm::vec3 nQ = glm::normalize(glm::vec3(q, .5f));
        const BoardVertex bottomP{{p, 0}, nP, 1, {0, 0}}, bottomQ{{q, 0}, nQ, 1, {0, 0}};
        const BoardVertex topP{{p * .50f, 1}, nP, 0, {0, 0}}, topQ{{q * .50f, 1}, nQ, 0, {0, 0}};
        for (const auto& vertex : {bottomP, bottomQ, topQ, bottomP, topQ, topP})
            v.push_back(vertex);
        // Add a radial base disk tagged with uv.y = 1 so the pillar never looks hollow from above.
        const glm::vec3 upNormal{0, 0, 1};
        v.push_back({{0, 0, .01f}, upNormal, 1, {0, 1}});
        v.push_back({{p, .01f}, upNormal, 1, {1, 1}});
        v.push_back({{q, .01f}, upNormal, 1, {1, 1}});
    }
}

glm::mat4 modelMatrix(const glm::mat4& board, glm::vec3 position, glm::vec3 scale,
                      glm::quat orientation = glm::quat(1, 0, 0, 0))
{
    return glm::scale(board * glm::translate(glm::mat4(1), position) * glm::mat4_cast(orientation), scale);
}

} // namespace

BoardRenderer::BoardRenderer(VkPhysicalDevice physicalDevice, VkDevice device)
    : turf_(physicalDevice, device), sky_(physicalDevice, device), contacts_(physicalDevice, device),
      shadows_(physicalDevice, device),
      ballLight_(physicalDevice, device, ballLightExtent, VK_FORMAT_R8G8B8A8_UNORM,
                 VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_SAMPLER_ADDRESS_MODE_REPEAT),
      visibilityMask_(physicalDevice, device),
      scene_(physicalDevice, device, sizeof(SceneData),
             VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
             VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)
{
    createGeometry(physicalDevice, device);
    createDescriptors(device);
    createBallLightPipeline(device);
}

void BoardRenderer::createGeometry(VkPhysicalDevice physicalDevice, VkDevice device)
{
    std::vector<BoardVertex> geometry;
    const auto append = [&](Mesh& range, auto generate)
    {
        range.first = static_cast<uint32_t>(geometry.size());
        generate(geometry);
        range.count = static_cast<uint32_t>(geometry.size()) - range.first;
    };
    append(ball_, sphere);
    append(beacon_, beaconColumn);
    const auto bytes = geometry.size() * sizeof(BoardVertex);
    vertices_ = Buffer(physicalDevice, device, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    std::memcpy(vertices_.map().data(), geometry.data(), bytes);
}

void BoardRenderer::createDescriptors(VkDevice device)
{
    constexpr auto storage = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    constexpr DescriptorSlot slots[] = {{gpu::sceneBinding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                                         VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT},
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
                                        {gpu::materialLooksBinding, storage}};
    descriptorLayout_ = makeDescriptorLayout(device, slots);
    descriptorPool_ = makeDescriptorPool(device, slots);
    descriptors_ = allocateDescriptors(device, descriptorPool_, descriptorLayout_);
    // setMesh() binds the storage buffers.
    bindUniforms(device, descriptors_, gpu::sceneBinding, {scene_, 0, sizeof(SceneData)});
    bindImage(device, descriptors_, gpu::shadowMapBinding, shadows_.descriptor());
    bindImage(device, descriptors_, gpu::sightMaskBinding, visibilityMask_.descriptor());
    bindImage(device, descriptors_, gpu::skyBinding, sky_.descriptor());
    bindImage(device, descriptors_, gpu::contactMapBinding, contacts_.descriptor());
    bindImage(device, descriptors_, gpu::geometryMapBinding, contacts_.geometry());
    bindImage(device, descriptors_, gpu::ballLightBinding, ballLight_.descriptor());
    bindImage(device, descriptors_, gpu::gardenBinding, turf_.descriptor());

    const VkPushConstantRange drawRange{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                                        sizeof(gpu::DrawData)};
    layout_ = makePipelineLayout(device, descriptorLayout_, {&drawRange, 1});
}

void BoardRenderer::createBallLightPipeline(VkDevice device)
{
    ballLightPipeline_ = makePipeline(device, ballLight_.pass(), layout_,
                                      {.vertexShader = shaders::fullscreenVertex,
                                       .fragmentShader = shaders::ballLightFragment,
                                       .blend = replaceColor()});
}

void BoardRenderer::setMesh(VkPhysicalDevice physicalDevice, VkDevice device, const BoardDrawing& drawing)
{
    const auto& mesh = drawing.mesh;
    if (mesh == mesh_)
        return;
    const auto& vertices = drawing.vertices;
    const auto& garden = drawing.garden;
    const auto nodes = mesh->materialMap().nodes();
    const auto groupBytes = garden.groups.size() * sizeof(gpu::GardenGroup);
    const auto aligned = [](VkDeviceSize offset)
    {
        constexpr VkDeviceSize alignment = 256; // Maximum Vulkan storage buffer offset alignment.
        return (offset + alignment - 1) / alignment * alignment;
    };
    const VkDeviceSize mapBytes = nodes.size_bytes();
    std::vector<gpu::MaterialLook> looks;
    for (const auto& material : mesh->materials())
        looks.push_back({glm::convertSRGBToLinear(material.color),
                         static_cast<int>(material.cover),
                         material.coarseness,
                         {}});
    const VkDeviceSize looksOffset = aligned(mapBytes);
    const VkDeviceSize looksBytes = looks.size() * sizeof(gpu::MaterialLook);
    const VkDeviceSize gardenOffset = aligned(looksOffset + looksBytes);
    const VkDeviceSize gardenBytes = sizeof(gpu::GardenHeader) + groupBytes;
    const VkDeviceSize gridOffset = aligned(gardenOffset + gardenBytes);
    const LavaLightGrid grid(mesh->halfSize(), drawing.heatSources);
    const VkDeviceSize diskBytes = grid.disks.size() * sizeof(gpu::LavaLightDisk);
    const VkDeviceSize gridBytes = sizeof(grid.ranges) + diskBytes;
    const VkDeviceSize vertexOffset = gridOffset + gridBytes;
    const VkDeviceSize vertexBytes = vertices.size() * sizeof(BoardVertex);
    // Every frame reads the vertices several times, so they must not stay in host memory.
    Buffer buffer(physicalDevice, device, vertexOffset + vertexBytes,
                  VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                      VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    StagedUpload upload(physicalDevice, device, buffer.size());
    {
        const auto mapped = upload.map();
        auto* base = mapped.data();
        std::memcpy(base, nodes.data(), mapBytes);
        std::memcpy(base + looksOffset, looks.data(), looksBytes);
        auto* plants = base + gardenOffset;
        const gpu::GardenHeader header{garden.transform, garden.bounds};
        std::memcpy(plants, &header, sizeof(header));
        if (groupBytes)
            std::memcpy(plants + sizeof(header), garden.groups.data(), groupBytes);
        std::memcpy(base + gridOffset, grid.ranges.data(), sizeof(grid.ranges));
        if (diskBytes)
            std::memcpy(base + gridOffset + sizeof(grid.ranges), grid.disks.data(), diskBytes);
        std::memcpy(base + vertexOffset, vertices.data(), vertexBytes);
    }
    // Submitted frames still read the previous level.
    if (surfaceVertices_)
        check(vkDeviceWaitIdle(device));
    visibilityMask_.setMesh(physicalDevice, device, *mesh);
    bindStorage(device, descriptors_, gpu::materialMapBinding, {buffer, 0, mapBytes});
    bindStorage(device, descriptors_, gpu::materialLooksBinding, {buffer, looksOffset, looksBytes});
    bindStorage(device, descriptors_, gpu::gardenGridBinding, {buffer, gardenOffset, gardenBytes});
    bindStorage(device, descriptors_, gpu::lavaLightsBinding, {buffer, gridOffset, gridBytes});
    surfaceVertexOffset_ = vertexOffset;
    surfaceVertices_ = std::move(buffer);
    levelUpload_ = std::move(upload);
    surfaceRanges_ = drawing.ranges;
    contacts_.setMesh(*mesh);
    glow_ = drawing.glow;
    mesh_ = mesh;
}

void BoardRenderer::createPipelines(VkDevice device, VkRenderPass renderPass)
{
    opaquePipeline_ = {};
    overlayPipeline_ = {};
    glowPipeline_ = {};
    PipelineDesc desc{.vertexShader = shaders::boardVertex,
                      .fragmentShader = shaders::boardFragment,
                      .vertexBuffers = vertexBuffers,
                      .vertexAttributes = vertexAttributes,
                      .cull = VK_CULL_MODE_BACK_BIT,
                      .depth = DepthTest{}};
    opaquePipeline_ = makePipeline(device, renderPass, layout_, desc);

    // Blended geometry tests against the opaque depth without writing.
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
    overlayPipeline_ = makePipeline(device, renderPass, layout_, desc);

    // Resolve the thin halo even at 16-bit depth.
    desc.depth->compare = VK_COMPARE_OP_LESS_OR_EQUAL;
    // Add light from the cracks without changing the underlying heat mask.
    desc.blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    desc.blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    glowPipeline_ = makePipeline(device, renderPass, layout_, desc);
}

void BoardRenderer::releaseCompletedUploads() noexcept
{
    // A retired swapchain cannot recycle the frame that submitted the upload.
    turf_.releaseCompletedUpload();
    levelUpload_.releaseCompleted();
}

void BoardRenderer::uploadLevel(VkCommandBuffer commands)
{
    if (!levelUpload_.startCopy(commands))
        return;
    const VkBufferCopy copy{0, 0, surfaceVertices_.size()};
    vkCmdCopyBuffer(commands, levelUpload_.source(), surfaceVertices_, 1, &copy);
    VkMemoryBarrier uploaded{};
    uploaded.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    uploaded.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    uploaded.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1,
                         &uploaded, 0, nullptr, 0, nullptr);
}

void BoardRenderer::prepare(VkCommandBuffer commands, VkExtent2D extent, const FrameScene& frame,
                            const BoardCamera& camera)
{
    if (!extent.width || !extent.height)
        return;
    const auto& world = frame.world;
    const auto& view = frame.view;
    turf_.prepare(commands);
    uploadLevel(commands);
    sky_.record(commands);
    contacts_.record(commands, surfaceVertices_, surfaceVertexOffset_, surfaceRanges_);
    // The main shader statically samples these descriptors even in its sky-only
    // branch. Initialize their layouts on the first frame, then reuse them.
    const bool skyPreview = view.skyOnly && lightingTargetsReady_;
    if (!skyPreview)
        visibilityMask_.record(commands, frame.sight);
    const SceneData scene =
        makeSceneData(extent, frame, camera,
                      {.sight = visibilityMask_.mapping(),
                       .contactScale = contacts_.scale(),
                       .linearShadows = shadows_.linear(),
                       .altarPulses = altarPulses_.update(frame.drawing.altars, world, view.ambientSeconds,
                                                          frame.attempt)});
    board_ = camera.board;

    // Replace the uniforms in command order: wait for earlier frames' reads, then publish the new values.
    VkMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(commands,
                         VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    vkCmdUpdateBuffer(commands, scene_, 0, sizeof(SceneData), &scene);
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_UNIFORM_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1,
                         &barrier, 0, nullptr, 0, nullptr);

    if (skyPreview)
        return;

    {
        const auto pass = shadows_.begin(commands);
        const VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(commands, 0, 1, &surfaceVertices_.get(), &surfaceVertexOffset_);
        for (const Mesh range : surfaceRanges_)
            if (range.count)
                shadows_.cast(commands, range, scene.lightViewProjection * board_);
        vkCmdBindVertexBuffers(commands, 0, 1, &vertices_.get(), &offset);
        if (ballAboveLava(world))
            shadows_.cast(commands, ball_,
                          scene.lightViewProjection *
                              modelMatrix(board_, world.ball.position, glm::vec3(ballRadius)));
    }

    // Only the main pass samples this target. The producer uses the current shadow map.
    {
        const auto pass = ballLight_.begin(commands);
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, ballLightPipeline_);
        vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &descriptors_, 0,
                                nullptr);
        vkCmdDraw(commands, 3, 1, 0, 0);
    }
    lightingTargetsReady_ = true;
}

void BoardRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const FrameScene& frame) const
{
    if (!extent.width || !extent.height)
        return;
    const auto& level = frame.level;
    const auto& world = frame.world;
    coverTarget(commands, extent);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &descriptors_, 0,
                            nullptr);
    const VkDeviceSize offset = 0;
    auto draw = [&](Mesh mesh, glm::vec3 position, glm::vec3 scale, glm::vec4 color, int mode,
                    glm::quat orientation = glm::quat(1, 0, 0, 0), int surface = -1)
    {
        const gpu::DrawData push{modelMatrix(board_, position, scale, orientation),
                                 glm::convertSRGBToLinear(color), mode, surface, glm::vec2(0)};
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(push), &push);
        vkCmdDraw(commands, mesh.count, 1, mesh.first, 0);
    };

    // Opaque pass: floor, walls and ball write depth.
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, opaquePipeline_);
    if (frame.view.skyOnly)
    {
        vkCmdBindVertexBuffers(commands, 0, 1, &vertices_.get(), &offset);
        draw({0, 3}, glm::vec3(0), glm::vec3(1), glm::vec4(1), gpu::drawSky);
        return;
    }
    vkCmdBindVertexBuffers(commands, 0, 1, &surfaceVertices_.get(), &surfaceVertexOffset_);
    for (const auto surface : opaqueSurfaceOrder)
    {
        const auto i = static_cast<std::size_t>(surface);
        if (!surfaceRanges_[i].count)
            continue;
        const auto material = baseMaterial(surface);
        draw(surfaceRanges_[i], glm::vec3(0), glm::vec3(1),
             {frame.drawing.mesh->properties(material).color, 1}, gpu::drawSurface, glm::quat(1, 0, 0, 0),
             static_cast<int>(i));
    }
    vkCmdBindVertexBuffers(commands, 0, 1, &vertices_.get(), &offset);
    if (ballAboveLava(world))
        draw(ball_, world.ball.position, glm::vec3(ballRadius), {1, 1, 1, 1}, gpu::drawFootball,
             world.ball.orientation);
    draw({0, 3}, glm::vec3(0), glm::vec3(1), glm::vec4(1), gpu::drawSky);
    if (glow_.count)
    {
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, glowPipeline_);
        vkCmdBindVertexBuffers(commands, 0, 1, &surfaceVertices_.get(), &surfaceVertexOffset_);
        draw(glow_, glm::vec3(0), glm::vec3(1), glm::vec4(1), gpu::drawLavaGlow);
        vkCmdBindVertexBuffers(commands, 0, 1, &vertices_.get(), &offset);
    }
    // Alpha-blend beacons with soft cone edges so both inactive and active beams
    // stay clearly readable in daylight and glow softly in dark fog.
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, overlayPipeline_);
    const float glassHeight = boardGlassHeight(level.layout, level.physics.terrain);
    const auto beacon = [&](const BoardObject& altar, float progress, glm::vec3 tint)
    {
        const glm::vec2 p = altar.seat().center;
        const float radius = altar.seat().radius;
        const float base = mesh_->floorHeight(p) + .012f;
        const float height = beaconHeight(glassHeight - base, progress);
        if (height <= 0.f)
            return;
        draw(beacon_, {p, base}, {radius * .27f, radius * .27f, height},
             {tint, glm::mix(.36f, .60f, progress)}, gpu::drawBeacon);
    };
    for (const auto& [site, object] : frame.drawing.altars.sites())
    {
        const auto& altar = *level.layout.objects[object];
        if (site == gpu::goalSite)
            beacon(altar, world.finished || world.objects[object].occupied ? 1.f : 0.f,
                   goalTint(world.finished));
        else if (site != gpu::startSite)
            beacon(altar, checkpointProgress(world, object), checkpointTint(world.respawnObject == object));
    }
}
} // namespace vt
