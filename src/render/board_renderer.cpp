#include "render/board_renderer.h"
#include "board_shaders.h"
#include "play/hold_trigger.h"
#include "render/vk/vulkan_helpers.h"
#include "view/visual_geometry.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/color_space.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <stdexcept>
#include <utility>
#include <vector>

namespace vt
{
namespace
{
using namespace boardvk;

using gpu::SceneData;
using gpu::trailBlock;

// Level buffer order: floor lattice and garden, std430 light grid, vertices.
static_assert(sizeof(FloorPattern::Samples) % 16 == 0 && sizeof(LavaLightGrid::ranges) % 16 == 0 &&
              sizeof(glm::ivec4) == 16 && sizeof(glm::vec4) == 16);

constexpr VkExtent2D skyExtent{1024, 1024};
// Distance slices of 32 longitudes by 16 latitudes. See ball_light.frag.
constexpr VkExtent2D ballLightExtent{32, gpu::ballLightSlices * 16};
constexpr VkVertexInputBindingDescription vertexBinding{0, sizeof(BoardVertex), VK_VERTEX_INPUT_RATE_VERTEX};
constexpr VkVertexInputAttributeDescription vertexAttributes[] = {
    {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(BoardVertex, position)},
    {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(BoardVertex, normal)},
    {2, 0, VK_FORMAT_R32_SFLOAT, offsetof(BoardVertex, opacity)},
    {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(BoardVertex, materialPoint)}};

constexpr glm::vec3 startTint{.18f, .58f, 1.00f};
constexpr glm::vec3 respawnTint{.58f, .95f, 1.00f};
constexpr glm::vec3 inactiveCheckpointTint{.69f, .51f, 1};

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

SceneData makeScene(VkExtent2D extent, const LevelDefinition& level, const WorldFrame& world,
                    const BoardCamera& camera, const BoardView& view, const BoardMesh& mesh, glm::vec4 sight,
                    glm::vec2 contact, bool linearShadows, glm::vec4 altarPulse)
{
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
    scene.sight = sight;
    scene.shadow = {shadow.texelSize, shadow.slopeScale, linearShadows ? 1.f : 0.f, 0.f};
    scene.roomUp = camera.roomUp;
    scene.skyBrightness = view.skyBrightness;
    scene.ball = glm::vec4(world.ball.position, ballAboveLava(level, world) ? level.ball.radius : 0.f);
    scene.contact = glm::vec4(contact, throatScale, LavaLightGrid::reach);
    scene.worldToBoard = glm::transpose(camera.board); // Pure rotation in both cameras.
    scene.ballPaint = {glm::convertSRGBToLinear(ball.color), ball.panels ? 1.f : 0.f};
    scene.ballFinish = {ball.roughness, ball.metallic, float(ballLightExtent.width),
                        float(ballLightExtent.height / gpu::ballLightSlices)};
    scene.boardToBall = glm::transpose(glm::mat4_cast(world.ball.orientation));
    scene.masonry = {.5f * boardWallThickness, boardCornerRadius, 0, 0};
    packTrail(scene, world, level.ball.radius);
    scene.markers[0] = {level.start, level.startRadius, 0};
    scene.markers[1] = {level.goal, level.goalRadius, world.goalHold};
    scene.markerPaint[0] = {startTint, world.activeCheckpoint ? 0.f : 1.f};
    scene.markerPaint[1] = {goalTint(world.goal), world.goal == GoalState::Outside ? 0.f : 1.f};
    scene.altarCapture = {
        0.f, world.goal == GoalState::Complete ? 2.f : (world.goal == GoalState::InGoal ? 1.f : 0.f), 0.f,
        0.f};
    for (std::size_t i = 0; i < level.checkpoints.size(); ++i)
    {
        const bool active = world.activeCheckpoint == i;
        const auto& pad = level.checkpoints[i];
        scene.markers[2 + i] = {pad.center, pad.radius, checkpointProgress(world, i)};
        scene.markerPaint[2 + i] = {checkpointTint(active), world.visitedCheckpoints[i] ? 1.f : 0.f};
        const bool inZone =
            world.chargingCheckpoint == i || ballInZone(HoldZone{pad.center, pad.captureRadius()}, world);
        scene.altarCapture[static_cast<glm::length_t>(2 + i)] = inZone ? 1.f : 0.f;
    }
    for (auto& paint : scene.markerPaint)
        paint = glm::convertSRGBToLinear(paint); // Preserve marker flags in alpha.
    const auto phrases = altarRunePhrases(level.floorPatternSeed);
    for (std::size_t site = 0; site < phrases.size(); ++site)
    {
        std::uint32_t lo = 0, hi = 0;
        for (std::size_t slot = 0; slot < 6; ++slot)
        {
            lo |= std::uint32_t(phrases[site][slot]) << (5u * slot);
            hi |= std::uint32_t(phrases[site][slot + 6]) << (5u * slot);
        }
        scene.altarRunes[site / 2][2 * (site % 2)] = lo;
        scene.altarRunes[site / 2][2 * (site % 2) + 1] = hi;
    }
    scene.altarPulse = altarPulse;
    scene.lava = {glm::vec2(world.fallOrigin), world.lavaFlash, view.ambientSeconds};
    const auto regions = mesh.materialRegions();
    for (std::size_t i = 0; i < regions.size(); ++i)
    {
        const auto& region = regions[i];
        scene.materialRegions[i] = {region.center, region.radius, 0};
        scene.regionAppearance[i] = glm::convertSRGBToLinear(appearance(region.material));
    }
    return scene;
}
} // namespace

BoardRenderer::BoardRenderer(VkPhysicalDevice physicalDevice, VkDevice device)
    : turf_(physicalDevice, device),
      // One texture for the whole device lifetime. RGB is the galaxy, A is tileable cloud noise.
      sky_(physicalDevice, device, skyExtent, VK_FORMAT_R8G8B8A8_UNORM, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
           VK_SAMPLER_ADDRESS_MODE_REPEAT),
      contacts_(physicalDevice, device),
      ballLight_(physicalDevice, device, ballLightExtent, VK_FORMAT_R8G8B8A8_UNORM,
                 VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_SAMPLER_ADDRESS_MODE_REPEAT),
      visibilityMask_(physicalDevice, device),
      scene_(physicalDevice, device, sizeof(SceneData),
             VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
             VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)
{
    createSkyPipeline(device);
    createGeometry(physicalDevice, device);
    createShadowMap(physicalDevice, device);
    createDescriptors(device);
    createBallLightPipeline(device);
    createShadowPipeline(device);
}

void BoardRenderer::createSkyPipeline(VkDevice device)
{
    const VkPushConstantRange scale{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(float)};
    skyLayout_ = makePipelineLayout(device, VK_NULL_HANDLE, {&scale, 1});
    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                           VK_COLOR_COMPONENT_A_BIT;
    skyPipeline_ = createTrianglePipeline(device, sky_.pass(), skyLayout_, skyExtent, input, blend,
                                          shaders::fullscreenVertex, shaders::skyFragment);
}

void BoardRenderer::bakeSky(VkCommandBuffer commands)
{
    if (skyReady_)
        return;

    sky_.begin(commands);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipeline_);
    constexpr float inverseSide = 1.f / skyExtent.width;
    vkCmdPushConstants(commands, skyLayout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(inverseSide),
                       &inverseSide);
    vkCmdDraw(commands, 3, 1, 0, 0);
    vkCmdEndRenderPass(commands);
    skyReady_ = true;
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

// A depth image, sampled by the main pass with hardware depth comparison.
void BoardRenderer::createShadowMap(VkPhysicalDevice physicalDevice, VkDevice device)
{
    const VkFormat format = sampledDepthFormat(physicalDevice);
    constexpr VkExtent2D extent{shadowSize, shadowSize};
    shadowImage_ = Image(
        physicalDevice, device,
        imageInfo(extent, format, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT),
        VK_IMAGE_ASPECT_DEPTH_BIT);

    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(physicalDevice, format, &properties);
    linearShadows_ =
        (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) != 0;
    auto sampler = samplerInfo(linearShadows_ ? VK_FILTER_LINEAR : VK_FILTER_NEAREST,
                               VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
    sampler.compareEnable = VK_TRUE;
    sampler.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    shadowSampler_ = makeSampler(device, sampler);

    VkAttachmentDescription depthAttachment{};
    depthAttachment.format = format;
    depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    const VkAttachmentReference depthReference{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.pDepthStencilAttachment = &depthReference;
    constexpr auto depthStages =
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    VkSubpassDependency dependencies[2]{};
    // Wait for the previous frame's sampling before overwriting the map.
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[0].dstStageMask = depthStages;
    dependencies[0].dstAccessMask =
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    // Make the map visible to the fragment shaders of the main pass.
    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    VkRenderPassCreateInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass.attachmentCount = 1;
    pass.pAttachments = &depthAttachment;
    pass.subpassCount = 1;
    pass.pSubpasses = &subpass;
    pass.dependencyCount = 2;
    pass.pDependencies = dependencies;
    check(vkCreateRenderPass(device, &pass, nullptr, shadowPass_.receive(device)));
    const VkImageView views[] = {shadowImage_.view()};
    shadowFramebuffer_ = makeFramebuffer(device, shadowPass_, views, extent);
}

void BoardRenderer::createDescriptors(VkDevice device)
{
    // The floor pattern is bound when the level is uploaded.
    const VkDescriptorSetLayoutBinding bindings[] = {
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
         nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {8, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {9, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo setLayout{};
    setLayout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    setLayout.bindingCount = std::size(bindings);
    setLayout.pBindings = bindings;
    check(vkCreateDescriptorSetLayout(device, &setLayout, nullptr, descriptorLayout_.receive(device)));
    const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1},
                                          {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 7},
                                          {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2}};
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = std::size(sizes);
    poolInfo.pPoolSizes = sizes;
    check(vkCreateDescriptorPool(device, &poolInfo, nullptr, descriptorPool_.receive(device)));
    VkDescriptorSetAllocateInfo setInfo{};
    setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    setInfo.descriptorPool = descriptorPool_;
    setInfo.descriptorSetCount = 1;
    setInfo.pSetLayouts = &descriptorLayout_.get();
    check(vkAllocateDescriptorSets(device, &setInfo, &descriptors_));

    const VkDescriptorBufferInfo sceneInfo{scene_, 0, sizeof(SceneData)};
    struct ImageBinding
    {
        uint32_t binding;
        VkDescriptorImageInfo image;
    };
    const ImageBinding images[] = {
        {1, {shadowSampler_, shadowImage_.view(), VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL}},
        {3, visibilityMask_.descriptor()},
        {4, sky_.descriptor()},
        {5, contacts_.descriptor()},
        {6, contacts_.geometry()},
        {7, ballLight_.descriptor()},
        {9, turf_.descriptor()}};
    std::array<VkWriteDescriptorSet, 1 + std::size(images)> writes{};
    for (auto& write : writes)
    {
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = descriptors_;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    }
    writes[0].dstBinding = 0;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].pBufferInfo = &sceneInfo;
    for (std::size_t i = 0; i < std::size(images); ++i)
    {
        writes[1 + i].dstBinding = images[i].binding;
        writes[1 + i].pImageInfo = &images[i].image;
    }
    vkUpdateDescriptorSets(device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);

    const VkPushConstantRange drawRange{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                                        sizeof(gpu::DrawData)};
    layout_ = makePipelineLayout(device, descriptorLayout_, {&drawRange, 1});
}

void BoardRenderer::createBallLightPipeline(VkDevice device)
{
    VkPipelineVertexInputStateCreateInfo fullscreen{};
    fullscreen.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineColorBlendAttachmentState rgb{};
    rgb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
    ballLightPipeline_ =
        createTrianglePipeline(device, ballLight_.pass(), layout_, ballLightExtent, fullscreen, rgb,
                               shaders::fullscreenVertex, shaders::ballLightFragment);
}

// Depth-only pipeline for casters; position is the only attribute it reads.
void BoardRenderer::createShadowPipeline(VkDevice device)
{
    const VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4)};
    shadowLayout_ = makePipelineLayout(device, VK_NULL_HANDLE, {&range, 1});
    const auto shadowShader = shader(device, shaders::shadowVertex, sizeof(shaders::shadowVertex));
    VkPipelineShaderStageCreateInfo stage{};
    stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stage.stage = VK_SHADER_STAGE_VERTEX_BIT;
    stage.module = shadowShader;
    stage.pName = "main";
    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    input.vertexBindingDescriptionCount = 1;
    input.pVertexBindingDescriptions = &vertexBinding;
    input.vertexAttributeDescriptionCount = 1;
    input.pVertexAttributeDescriptions = vertexAttributes;
    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_NONE;
    raster.depthBiasEnable = VK_TRUE;
    raster.depthBiasConstantFactor = 0.6f;
    raster.depthBiasSlopeFactor = 1.45f; // Bound the bilinear taps around each corrected sample.
    raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo samples{};
    samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depth.depthTestEnable = depth.depthWriteEnable = VK_TRUE;
    depth.depthCompareOp = VK_COMPARE_OP_LESS;
    const VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = states;
    VkGraphicsPipelineCreateInfo config{};
    config.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    config.stageCount = 1;
    config.pStages = &stage;
    config.pVertexInputState = &input;
    config.pInputAssemblyState = &assembly;
    config.pViewportState = &viewport;
    config.pRasterizationState = &raster;
    config.pMultisampleState = &samples;
    config.pDepthStencilState = &depth;
    config.pDynamicState = &dynamic;
    config.layout = shadowLayout_;
    config.renderPass = shadowPass_;
    check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &config, nullptr,
                                    shadowPipeline_.receive(device)));
}

void BoardRenderer::setMesh(VkPhysicalDevice physicalDevice, VkDevice device, const BoardDrawing& drawing)
{
    const auto& mesh = drawing.mesh;
    if (mesh == mesh_)
        return;
    const auto& vertices = drawing.vertices;
    const auto& garden = drawing.garden;
    const auto& samples = mesh->floorPattern().samples();
    const auto groupBytes = garden.groups.size() * sizeof(glm::vec4);
    const VkDeviceSize patternBytes =
        sizeof(samples) + sizeof(garden.transform) + sizeof(garden.bounds) + groupBytes;
    constexpr VkDeviceSize alignment = 256; // Maximum Vulkan storage buffer offset alignment.
    const VkDeviceSize gridOffset = (patternBytes + alignment - 1) / alignment * alignment;
    const LavaLightGrid grid(mesh->halfSize(), drawing.heatSources);
    const VkDeviceSize diskBytes = grid.disks.size() * sizeof(glm::vec4);
    const VkDeviceSize gridBytes = sizeof(grid.ranges) + diskBytes;
    const VkDeviceSize vertexOffset = gridOffset + gridBytes;
    const VkDeviceSize vertexBytes = vertices.size() * sizeof(BoardVertex);
    Buffer buffer(physicalDevice, device, vertexOffset + vertexBytes,
                  VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    {
        const auto mapped = buffer.map();
        auto* base = mapped.data();
        std::memcpy(base, samples.data(), sizeof(samples));
        auto* layout = base + sizeof(samples);
        std::memcpy(layout, &garden.transform, sizeof(garden.transform));
        std::memcpy(layout + sizeof(garden.transform), &garden.bounds, sizeof(garden.bounds));
        std::memcpy(base + patternBytes - groupBytes, garden.groups.data(), groupBytes);
        std::memcpy(base + gridOffset, grid.ranges.data(), sizeof(grid.ranges));
        if (diskBytes)
            std::memcpy(base + gridOffset + sizeof(grid.ranges), grid.disks.data(), diskBytes);
        std::memcpy(base + vertexOffset, vertices.data(), vertexBytes);
    }
    // Submitted frames still read the previous level.
    if (surfaceVertices_)
        check(vkDeviceWaitIdle(device));
    visibilityMask_.setMesh(physicalDevice, device, *mesh);
    const VkDescriptorBufferInfo patternInfo{buffer, 0, patternBytes};
    const VkDescriptorBufferInfo gridInfo{buffer, gridOffset, gridBytes};
    VkWriteDescriptorSet writes[2]{};
    for (auto& write : writes)
    {
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = descriptors_;
        write.descriptorCount = 1;
    }
    writes[0].dstBinding = 2;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[0].pBufferInfo = &patternInfo;
    writes[1].dstBinding = 8;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[1].pBufferInfo = &gridInfo;
    vkUpdateDescriptorSets(device, std::size(writes), writes, 0, nullptr);
    surfaceVertexOffset_ = vertexOffset;
    surfaceVertices_ = std::move(buffer);
    surfaceRanges_ = drawing.ranges;
    contacts_.setMesh(*mesh);
    glow_ = drawing.glow;
    mesh_ = mesh;
}

void BoardRenderer::createPipelines(VkDevice device, VkRenderPass renderPass)
{
    destroyPipelines();
    const auto vertexShader = shader(device, shaders::boardVertex, sizeof(shaders::boardVertex));
    const auto fragmentShader = shader(device, shaders::boardFragment, sizeof(shaders::boardFragment));
    std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
    stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertexShader;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragmentShader;
    stages[0].pName = stages[1].pName = "main";

    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    input.vertexBindingDescriptionCount = 1;
    input.pVertexBindingDescriptions = &vertexBinding;
    input.vertexAttributeDescriptionCount = std::size(vertexAttributes);
    input.pVertexAttributeDescriptions = vertexAttributes;
    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = viewport.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode = VK_CULL_MODE_BACK_BIT;
    // The projection flips Y for Vulkan, so counter-clockwise mesh faces stay counter-clockwise on
    // screen.
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo samples{};
    samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{};
    depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depth.depthTestEnable = VK_TRUE;
    depth.depthWriteEnable = VK_TRUE;
    depth.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                           VK_COLOR_COMPONENT_A_BIT;
    blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.colorBlendOp = VK_BLEND_OP_ADD;
    // Scene alpha holds direct visibility. Beacons attenuate refraction behind them.
    blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend.alphaBlendOp = VK_BLEND_OP_ADD;
    VkPipelineColorBlendStateCreateInfo colors{};
    colors.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colors.attachmentCount = 1;
    colors.pAttachments = &blend;
    const VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = states;
    VkGraphicsPipelineCreateInfo config{};
    config.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    config.stageCount = static_cast<uint32_t>(stages.size());
    config.pStages = stages.data();
    config.pVertexInputState = &input;
    config.pInputAssemblyState = &assembly;
    config.pViewportState = &viewport;
    config.pRasterizationState = &raster;
    config.pMultisampleState = &samples;
    config.pDepthStencilState = &depth;
    config.pColorBlendState = &colors;
    config.pDynamicState = &dynamic;
    config.layout = layout_;
    config.renderPass = renderPass;
    // Opaque geometry writes depth; blended decals and beacons test against it without writing.
    check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &config, nullptr,
                                    opaquePipeline_.receive(device)));
    blend.blendEnable = VK_TRUE;
    depth.depthWriteEnable = VK_FALSE;
    raster.cullMode = VK_CULL_MODE_NONE;
    check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &config, nullptr,
                                    overlayPipeline_.receive(device)));
    depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL; // Resolve the thin halo even at 16-bit depth.
    blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    // Add light from the cracks without changing the underlying heat mask.
    blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &config, nullptr,
                                    glowPipeline_.receive(device)));
}

void BoardRenderer::destroyPipelines() noexcept
{
    // A retired swapchain cannot recycle the frame that submitted the upload.
    turf_.releaseCompletedUpload();
    opaquePipeline_ = {};
    overlayPipeline_ = {};
    glowPipeline_ = {};
}

void BoardRenderer::prepare(VkCommandBuffer commands, VkExtent2D extent, const LevelDefinition& level,
                            const WorldFrame& world, const BoardCamera& camera, const BoardView& view,
                            const VisibilityFrame& sight)
{
    if (!extent.width || !extent.height)
        return;
    turf_.prepare(commands);
    bakeSky(commands);
    contacts_.record(commands, surfaceVertices_, surfaceVertexOffset_, surfaceRanges_);
    // The main shader statically samples these descriptors even in its sky-only
    // branch. Initialize their layouts on the first frame, then reuse them.
    const bool skyPreview = view.skyOnly && lightingTargetsReady_;
    if (!skyPreview)
        visibilityMask_.record(commands, sight);
    const auto pulses = altarPulses_.update(world, view.ambientSeconds);
    const SceneData scene =
        makeScene(extent, level, world, camera, view, *mesh_, visibilityMask_.parameters(),
                  contacts_.parameters(), linearShadows_, {pulses[0], pulses[1], pulses[2], pulses[3]});
    board_ = camera.board;
    lightViewProjection_ = scene.lightViewProjection;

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

    VkClearValue clear{};
    clear.depthStencil = {1.0f, 0};
    VkRenderPassBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    begin.renderPass = shadowPass_;
    begin.framebuffer = shadowFramebuffer_;
    begin.renderArea.extent = {shadowSize, shadowSize};
    begin.clearValueCount = 1;
    begin.pClearValues = &clear;
    vkCmdBeginRenderPass(commands, &begin, VK_SUBPASS_CONTENTS_INLINE);
    const VkViewport viewport{0, 0, float(shadowSize), float(shadowSize), 0, 1};
    const VkRect2D scissor{{0, 0}, {shadowSize, shadowSize}};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &scissor);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipeline_);
    const VkDeviceSize offset = 0;
    auto cast = [&](Mesh range, const glm::mat4& model)
    {
        const glm::mat4 mvp = lightViewProjection_ * model;
        vkCmdPushConstants(commands, shadowLayout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(mvp), &mvp);
        vkCmdDraw(commands, range.count, 1, range.first, 0);
    };
    vkCmdBindVertexBuffers(commands, 0, 1, &surfaceVertices_.get(), &surfaceVertexOffset_);
    for (const Mesh range : surfaceRanges_)
        if (range.count)
            cast(range, board_);
    vkCmdBindVertexBuffers(commands, 0, 1, &vertices_.get(), &offset);
    if (ballAboveLava(level, world))
        cast(ball_, modelMatrix(board_, world.ball.position, glm::vec3(level.ball.radius)));
    vkCmdEndRenderPass(commands);

    // Only the main pass samples this target. The producer uses the current shadow map.
    ballLight_.begin(commands);
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, ballLightPipeline_);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &descriptors_, 0,
                            nullptr);
    vkCmdDraw(commands, 3, 1, 0, 0);
    vkCmdEndRenderPass(commands);
    lightingTargetsReady_ = true;
}

void BoardRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const LevelDefinition& level,
                         const WorldFrame& world, bool skyOnly) const
{
    if (!extent.width || !extent.height)
        return;
    const VkViewport viewport{0, 0, float(extent.width), float(extent.height), 0, 1};
    const VkRect2D scissor{{0, 0}, extent};
    vkCmdSetViewport(commands, 0, 1, &viewport);
    vkCmdSetScissor(commands, 0, 1, &scissor);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &descriptors_, 0,
                            nullptr);
    const VkDeviceSize offset = 0;
    auto draw = [&](Mesh mesh, glm::vec3 position, glm::vec3 scale, glm::vec4 color, int mode,
                    glm::quat orientation = glm::quat(1, 0, 0, 0), float surface = -1)
    {
        const gpu::DrawData push{modelMatrix(board_, position, scale, orientation),
                                 glm::convertSRGBToLinear(color),
                                 {float(mode), surface, 0, 0}};
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(push), &push);
        vkCmdDraw(commands, mesh.count, 1, mesh.first, 0);
    };

    // Opaque pass: floor, walls and ball write depth.
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, opaquePipeline_);
    if (skyOnly)
    {
        vkCmdBindVertexBuffers(commands, 0, 1, &vertices_.get(), &offset);
        draw({0, 3}, glm::vec3(0), glm::vec3(1), glm::vec4(1), gpu::drawSky);
        return;
    }
    vkCmdBindVertexBuffers(commands, 0, 1, &surfaceVertices_.get(), &surfaceVertexOffset_);
    for (std::size_t i = 0; i < surfaceRanges_.size(); ++i)
    {
        if (!surfaceRanges_[i].count)
            continue;
        const auto material = baseMaterial(static_cast<BoardSurface>(i));
        const auto shading = material == BoardMaterial::Smooth ? gpu::drawFloor : gpu::drawLit;
        draw(surfaceRanges_[i], glm::vec3(0), glm::vec3(1), {glm::vec3(appearance(material)), 1}, shading,
             glm::quat(1, 0, 0, 0), float(i));
    }
    vkCmdBindVertexBuffers(commands, 0, 1, &vertices_.get(), &offset);
    if (ballAboveLava(level, world))
        draw(ball_, world.ball.position, glm::vec3(level.ball.radius), {1, 1, 1, 1}, gpu::drawFootball,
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
    const float glassHeight = boardGlassHeight(level);
    const auto beacon = [&](glm::vec2 p, float radius, float progress, glm::vec3 tint)
    {
        const float base = mesh_->floorHeight(p) + .012f;
        const float height = beaconHeight(glassHeight - base, progress);
        if (height <= 0.f)
            return;
        draw(beacon_, {p, base}, {radius * .27f, radius * .27f, height},
             {tint, glm::mix(.36f, .60f, progress)}, gpu::drawBeacon);
    };
    beacon(level.goal, level.goalRadius, world.goal == GoalState::Outside ? 0.f : 1.f, goalTint(world.goal));
    for (std::size_t i = 0; i < level.checkpoints.size(); ++i)
        if (level.checkpoints[i].radius > 0)
            beacon(level.checkpoints[i].center, level.checkpoints[i].radius, checkpointProgress(world, i),
                   checkpointTint(world.activeCheckpoint == i));
}
} // namespace vt
