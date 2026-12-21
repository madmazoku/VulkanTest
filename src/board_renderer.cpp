#include "board_renderer.h"
#include "board_shaders.h"
#include "board_visual_geometry.h"
#include "board_vulkan.h"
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
#include <vector>

namespace vt
{
namespace
{
using namespace boardvk;

constexpr std::size_t trailBlock = 8;

// Shared by every draw of the main pass. Matches board_scene.glsl.
struct Scene
{
    glm::mat4 viewProjection;
    glm::mat4 lightViewProjection;
    glm::vec4 lightDirection; // World-space direction towards the light.
    glm::vec4 eye;
    glm::vec4 boardSize;
    glm::vec4 floorFinish; // Smooth and rough rolling resistance, pattern flag, blend half-width.
    std::array<glm::vec4, maxBoardMaterialRegions> materialRegions;
    std::array<glm::vec4, maxBoardMaterialRegions> regionAppearance;
    std::array<glm::vec4, 4> markers;     // center, radius, capture progress; start/goal/checkpoints.
    std::array<glm::vec4, 4> markerPaint; // Tint RGB and start/goal highlight or checkpoint visit flag.
    glm::vec2 cup;                        // Material radius and rolling resistance.
    float checkpointRadiusFactor;
    float wireframe;
    glm::vec4 lava;      // impact xy, flash intensity, animation time.
    glm::vec4 skyOffset; // Sky displacement and framebuffer extent.
    SkyMotion sky;
    glm::vec4 sight;  // Inverse field extent, wall half-width and maximum distance.
    glm::vec4 shadow; // World units per texel, receiver slope scale, linear filtering, reserved.
    glm::vec3 roomUp;
    float skyBrightness;
    glm::vec4 ball;    // Board-space center and radius. A zero radius disables the caster.
    glm::vec4 contact; // Inverse map span, wall height, throat scale, light reach in pit radii.
    glm::mat4 worldToBoard;
    glm::vec4 ballPaint;  // Linear RGB and panel flag.
    glm::vec4 ballFinish; // Roughness, metallic, directional map width and slice height.
    glm::mat4 boardToBall;
    glm::vec4 masonry; // Half frame width and inner corner radius, in board units.
    glm::vec4 trailParams{};
    std::array<glm::vec4, GrassTrail::capacity / trailBlock> trailBounds{};
    std::array<glm::vec4, GrassTrail::capacity> trailPoints{};
    std::array<glm::uvec4, 2> altarRunes{};
    glm::vec4 altarCapture{}; // Capture-zone occupancy for sites 0..3 (2.0 = goal complete).
    glm::vec4 altarPulse{};   // Brief surge-dip-lock completion pulse for sites 0..3.
};
static_assert(maxBoardMaterialRegions == 4 && offsetof(Scene, roomUp) == 560 &&
              offsetof(Scene, skyBrightness) == 572 && offsetof(Scene, ball) == 576 &&
              offsetof(Scene, ballPaint) == 672 && offsetof(Scene, boardToBall) == 704 &&
              offsetof(Scene, trailParams) == 784 && offsetof(Scene, altarRunes) == 1376 &&
              offsetof(Scene, altarCapture) == 1408 && offsetof(Scene, altarPulse) == 1424 &&
              GrassTrail::capacity == 32 && trailBlock == 8 && sizeof(Scene) == 1440 &&
              sizeof(SkyMotion) == 32 && offsetof(SkyMotion, meteorHead) == 16);

// Level buffer order: floor lattice and garden, std430 light grid, vertices.
static_assert(FloorPattern::side == 32 && sizeof(FloorPattern::Samples) == 4096);
static_assert(sizeof(glm::ivec4) == 16);
static_assert(LavaLightGrid::side == 16 && sizeof(LavaLightGrid::ranges) == 256 * 8 &&
              sizeof(glm::vec4) == 16);

struct Push
{
    glm::mat4 model;
    glm::vec4 color;
    glm::vec4 options; // x: shading mode, y: surface chart.
};
static_assert(sizeof(Push) == 96 && offsetof(Push, color) == 64);

enum Surface : int
{
    Flat = 0,
    Lit = 1,
    Football = 2,
    Floor = 3,
    LavaGlow = 4,
    Sky = 5
};

constexpr VkExtent2D skyExtent{1024, 1024};
// Four distance slices of 32 longitudes by 16 latitudes. See ball_light.frag.
constexpr VkExtent2D ballLightExtent{32, 4 * 16};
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
        return {1, 1, 1, 1}; // Alpha selects turf shading in the material overrides.
    case BoardMaterial::Hole:
        return {.26f, .22f, .20f, 0};
    case BoardMaterial::Grip:
        return {1, 1, 1, 2}; // Both floor finishes share one physical scale.
    case BoardMaterial::Cup:
        return {.40f, .34f, .19f, 3};
    case BoardMaterial::Border:
        return {.23f, .38f, .45f, 0};
    }
    return glm::vec4(1);
}

void packTrail(Scene& scene, const WorldFrame& world, float ballRadius)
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

float completionPulse(float age)
{
    constexpr float duration = 0.55f;
    if (age < 0.f || age >= duration)
        return 0.f;
    const float t = age / duration;
    const auto smooth = [](float a, float b, float x)
    {
        const float u = std::clamp((x - a) / (b - a), 0.f, 1.f);
        return u * u * (3.f - 2.f * u);
    };
    const float up1 = smooth(0.f, 0.22f, t);
    const float dip = smooth(0.22f, 0.58f, t);
    const float up2 = smooth(0.58f, 1.00f, t);
    return glm::mix(glm::mix(0.95f * up1, -0.28f, dip), 0.f, up2);
}

Scene makeScene(VkExtent2D extent, const LevelDefinition& level, const WorldFrame& world,
                const BoardCamera& camera, const BoardView& view, const BoardMesh& mesh, glm::vec4 sight,
                glm::vec2 contact, bool linearShadows, glm::vec4 altarPulse)
{
    const auto shadow = makeShadowProjection(camera, level, world);
    const auto& ball = view.ballAppearance;
    Scene scene{
        camera.viewProjection,
        shadow.viewProjection,
        glm::vec4(camera.lightDirection, 0),
        glm::vec4(camera.eye, 1),
        glm::vec4(2.0f * level.halfSize, standardBallRadius, lavaHeight),
        {level.surfaces[static_cast<std::size_t>(BoardMaterial::Smooth)].rollingResistance,
         level.surfaces[static_cast<std::size_t>(BoardMaterial::Grip)].rollingResistance,
         level.floorPatternSeed ? 1.f : 0.f, GardenGrid::gravelRadius},
        {},
        {},
        {},
        {},
        {level.goalDepth > 0 ? level.goalRadius * cupMaterialRadiusFactor : 0.f,
         level.surfaces[static_cast<std::size_t>(BoardMaterial::Cup)].rollingResistance},
        BoardCheckpoint::captureRadiusFactor,
        view.wireframe ? 1.f : 0.f,
        {},
        glm::vec4(camera.skyOffset, float(extent.width), float(extent.height)),
        makeSkyMotion(view.ambientSeconds, float(extent.width) / extent.height),
        sight,
        {shadow.texelSize, shadow.slopeScale, linearShadows ? 1.f : 0.f, 0.f},
        camera.roomUp,
        view.skyBrightness,
        glm::vec4(world.ball.position, ballAboveLava(level, world) ? level.ball.radius : 0.f),
        glm::vec4(contact, throatScale, LavaLightGrid::reach),
        glm::transpose(camera.board), // Pure rotation in both cameras.
        {glm::convertSRGBToLinear(ball.color), ball.panels ? 1.f : 0.f},
        {ball.roughness, ball.metallic, float(ballLightExtent.width), float(ballLightExtent.height / 4)},
        glm::transpose(glm::mat4_cast(world.ball.orientation)),
        {.5f * boardWallThickness, boardCornerRadius, 0, 0}};
    packTrail(scene, world, level.ball.radius);
    const auto altars = level.altars();
    for (std::size_t i = 0; i < altars.size(); ++i)
        scene.markers[i] = {altars[i].center, altars[i].radius, 0};
    scene.markers[1].w = world.goalHold;
    scene.markerPaint[0] = {startTint, world.activeCheckpoint ? 0.f : 1.f};
    scene.markerPaint[1] = {goalTint(world.goal), world.goal == GoalState::Outside ? 0.f : 1.f};
    scene.altarCapture = {
        0.f, world.goal == GoalState::Complete ? 2.f : (world.goal == GoalState::InGoal ? 1.f : 0.f), 0.f,
        0.f};
    for (std::size_t i = 0; i < level.checkpoints.size(); ++i)
    {
        const bool active = world.activeCheckpoint == i;
        scene.markers[2 + i].w = checkpointProgress(world, i);
        scene.markerPaint[2 + i] = {checkpointTint(active), world.visitedCheckpoints[i] ? 1.f : 0.f};
        const auto& pad = level.checkpoints[i];
        const bool inZone = world.chargingCheckpoint == i ||
                            (pad.radius > 0 && world.floorContact && !world.falling &&
                             glm::distance(pad.center, glm::vec2(world.ball.position)) < pad.captureRadius());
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
        scene.materialRegions[i] = {region.center, region.radius, float(region.surface)};
        scene.regionAppearance[i] = glm::convertSRGBToLinear(appearance(region.material));
    }
    return scene;
}
} // namespace

void BoardRenderer::initSky(VkPhysicalDevice physical, VkDevice device)
{
    // One texture for the whole device lifetime. RGB is the galaxy, A is tileable cloud noise.
    sky_.init(physical, device, skyExtent, VK_FORMAT_R8G8B8A8_UNORM, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
              VK_SAMPLER_ADDRESS_MODE_REPEAT);
    const VkPushConstantRange scale{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(float)};
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &scale;
    check(vkCreatePipelineLayout(device, &layout, nullptr, &skyLayout_));
    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                           VK_COLOR_COMPONENT_A_BIT;
    createTrianglePipeline(device, sky_.pass(), skyLayout_, skyExtent, input, blend,
                           shaders::fullscreenVertex, shaders::skyFragment, skyPipeline_);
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

void BoardRenderer::init(VkPhysicalDevice physicalDevice, VkDevice device)
{
    destroy(device);
    std::vector<BoardVertex> geometry;
    auto mesh = [&](Mesh& range, auto generate)
    {
        range.first = static_cast<uint32_t>(geometry.size());
        generate(geometry);
        range.count = static_cast<uint32_t>(geometry.size()) - range.first;
    };
    mesh(ball_, sphere);
    mesh(beacon_,
         [](auto& v)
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
         });
    VkShaderModule shadowShader = VK_NULL_HANDLE;
    try
    {
        const VkDeviceSize bytes = geometry.size() * sizeof(BoardVertex);
        createBuffer(physicalDevice, device, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, vertices_,
                     verticesMemory_);
        void* mapped = nullptr;
        check(vkMapMemory(device, verticesMemory_, 0, bytes, 0, &mapped));
        std::memcpy(mapped, geometry.data(), static_cast<std::size_t>(bytes));
        vkUnmapMemory(device, verticesMemory_);
        createBuffer(physicalDevice, device, sizeof(Scene),
                     VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, scene_, sceneMemory_);

        // Shadow map: depth image, sampled by the main pass with hardware depth comparison.
        const VkFormat format = sampledDepthFormat(physicalDevice);
        VkFormatProperties formatProperties{};
        vkGetPhysicalDeviceFormatProperties(physicalDevice, format, &formatProperties);
        const VkFilter shadowFilter =
            (formatProperties.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)
                ? VK_FILTER_LINEAR
                : VK_FILTER_NEAREST;
        VkImageCreateInfo image{};
        image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        image.imageType = VK_IMAGE_TYPE_2D;
        image.format = format;
        image.extent = {shadowSize, shadowSize, 1};
        image.mipLevels = image.arrayLayers = 1;
        image.samples = VK_SAMPLE_COUNT_1_BIT;
        image.tiling = VK_IMAGE_TILING_OPTIMAL;
        image.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        image.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        check(vkCreateImage(device, &image, nullptr, &shadowImage_));
        VkMemoryRequirements requirements{};
        vkGetImageMemoryRequirements(device, shadowImage_, &requirements);
        allocate(physicalDevice, device, requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, shadowMemory_);
        check(vkBindImageMemory(device, shadowImage_, shadowMemory_, 0));
        VkImageViewCreateInfo imageView{};
        imageView.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        imageView.image = shadowImage_;
        imageView.viewType = VK_IMAGE_VIEW_TYPE_2D;
        imageView.format = format;
        imageView.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        check(vkCreateImageView(device, &imageView, nullptr, &shadowView_));
        VkSamplerCreateInfo sampler{};
        sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        linearShadows_ = shadowFilter == VK_FILTER_LINEAR;
        sampler.magFilter = sampler.minFilter = shadowFilter;
        sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW =
            VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler.compareEnable = VK_TRUE;
        sampler.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        check(vkCreateSampler(device, &sampler, nullptr, &shadowSampler_));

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
        check(vkCreateRenderPass(device, &pass, nullptr, &shadowPass_));
        VkFramebufferCreateInfo framebuffer{};
        framebuffer.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        framebuffer.renderPass = shadowPass_;
        framebuffer.attachmentCount = 1;
        framebuffer.pAttachments = &shadowView_;
        framebuffer.width = framebuffer.height = shadowSize;
        framebuffer.layers = 1;
        check(vkCreateFramebuffer(device, &framebuffer, nullptr, &shadowFramebuffer_));

        turf_.init(physicalDevice, device);
        initSky(physicalDevice, device);
        contacts_.init(physicalDevice, device);
        ballLight_.init(physicalDevice, device, ballLightExtent, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_SAMPLER_ADDRESS_MODE_REPEAT);
        visibilityMask_.init(physicalDevice, device);
        // The floor pattern is bound when the level is uploaded.
        const VkDescriptorSetLayoutBinding bindings[] = {
            {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
             VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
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
        check(vkCreateDescriptorSetLayout(device, &setLayout, nullptr, &descriptorLayout_));
        const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1},
                                              {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 7},
                                              {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2}};
        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = 1;
        poolInfo.poolSizeCount = std::size(sizes);
        poolInfo.pPoolSizes = sizes;
        check(vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool_));
        VkDescriptorSetAllocateInfo setInfo{};
        setInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        setInfo.descriptorPool = descriptorPool_;
        setInfo.descriptorSetCount = 1;
        setInfo.pSetLayouts = &descriptorLayout_;
        check(vkAllocateDescriptorSets(device, &setInfo, &descriptors_));
        const VkDescriptorBufferInfo sceneInfo{scene_, 0, sizeof(Scene)};
        const VkDescriptorImageInfo shadowInfo{shadowSampler_, shadowView_,
                                               VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        const auto sightInfo = visibilityMask_.descriptor();
        const auto skyInfo = sky_.descriptor();
        const auto contactInfo = contacts_.descriptor();
        const auto geometryInfo = contacts_.geometry();
        const auto ballLightInfo = ballLight_.descriptor();
        const auto turfInfo = turf_.descriptor();
        VkWriteDescriptorSet writes[8]{};
        writes[0].sType = writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = writes[1].dstSet = descriptors_;
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = writes[1].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[0].pBufferInfo = &sceneInfo;
        writes[1].dstBinding = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[1].pImageInfo = &shadowInfo;
        writes[2] = writes[1];
        writes[2].dstBinding = 3;
        writes[2].pImageInfo = &sightInfo;
        writes[3] = writes[1];
        writes[3].dstBinding = 4;
        writes[3].pImageInfo = &skyInfo;
        writes[4] = writes[1];
        writes[4].dstBinding = 5;
        writes[4].pImageInfo = &contactInfo;
        writes[5] = writes[1];
        writes[5].dstBinding = 6;
        writes[5].pImageInfo = &geometryInfo;
        writes[6] = writes[1];
        writes[6].dstBinding = 7;
        writes[6].pImageInfo = &ballLightInfo;
        writes[7] = writes[1];
        writes[7].dstBinding = 9;
        writes[7].pImageInfo = &turfInfo;
        vkUpdateDescriptorSets(device, std::size(writes), writes, 0, nullptr);

        const VkPushConstantRange drawRange{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                                            sizeof(Push)};
        VkPipelineLayoutCreateInfo layout{};
        layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layout.setLayoutCount = 1;
        layout.pSetLayouts = &descriptorLayout_;
        layout.pushConstantRangeCount = 1;
        layout.pPushConstantRanges = &drawRange;
        check(vkCreatePipelineLayout(device, &layout, nullptr, &layout_));
        VkPipelineVertexInputStateCreateInfo fullscreen{};
        fullscreen.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        VkPipelineColorBlendAttachmentState rgb{};
        rgb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
        createTrianglePipeline(device, ballLight_.pass(), layout_, ballLightExtent, fullscreen, rgb,
                               shaders::fullscreenVertex, shaders::ballLightFragment, ballLightPipeline_);
        const VkPushConstantRange shadowRange{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4)};
        layout.setLayoutCount = 0;
        layout.pSetLayouts = nullptr;
        layout.pPushConstantRanges = &shadowRange;
        check(vkCreatePipelineLayout(device, &layout, nullptr, &shadowLayout_));

        // Depth-only pipeline for casters; position is the only attribute it reads.
        shadowShader = shader(device, shaders::shadowVertex, sizeof(shaders::shadowVertex));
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
        check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &config, nullptr, &shadowPipeline_));
    }
    catch (...)
    {
        if (shadowShader)
            vkDestroyShaderModule(device, shadowShader, nullptr);
        destroy(device);
        throw;
    }
    vkDestroyShaderModule(device, shadowShader, nullptr);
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
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    try
    {
        const VkDeviceSize vertexBytes = vertices.size() * sizeof(BoardVertex);
        const VkDeviceSize bytes = vertexOffset + vertexBytes;
        createBuffer(physicalDevice, device, bytes,
                     VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, buffer,
                     memory);
        void* mapped = nullptr;
        check(vkMapMemory(device, memory, 0, bytes, 0, &mapped));
        auto* base = static_cast<std::byte*>(mapped);
        std::memcpy(base, samples.data(), sizeof(samples));
        auto* layout = base + sizeof(samples);
        std::memcpy(layout, &garden.transform, sizeof(garden.transform));
        std::memcpy(layout + sizeof(garden.transform), &garden.bounds, sizeof(garden.bounds));
        std::memcpy(base + patternBytes - groupBytes, garden.groups.data(), groupBytes);
        std::memcpy(base + gridOffset, grid.ranges.data(), sizeof(grid.ranges));
        if (diskBytes)
            std::memcpy(base + gridOffset + sizeof(grid.ranges), grid.disks.data(), diskBytes);
        std::memcpy(base + vertexOffset, vertices.data(), vertexBytes);
        vkUnmapMemory(device, memory);
        if (surfaceVertices_)
            check(vkDeviceWaitIdle(device));
        visibilityMask_.setMesh(physicalDevice, device, *mesh);
    }
    catch (...)
    {
        if (buffer)
            vkDestroyBuffer(device, buffer, nullptr);
        if (memory)
            vkFreeMemory(device, memory, nullptr);
        throw;
    }
    if (surfaceVertices_)
        vkDestroyBuffer(device, surfaceVertices_, nullptr);
    if (surfaceMemory_)
        vkFreeMemory(device, surfaceMemory_, nullptr);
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
    surfaceVertices_ = buffer;
    surfaceMemory_ = memory;
    surfaceRanges_ = drawing.ranges;
    contacts_.setMesh(*mesh);
    glow_ = drawing.glow;
    mesh_ = mesh;
}

void BoardRenderer::createPipelines(VkDevice device, VkRenderPass renderPass)
{
    destroyPipelines(device);
    VkShaderModule vertexShader = VK_NULL_HANDLE;
    VkShaderModule fragmentShader = VK_NULL_HANDLE;
    try
    {
        vertexShader = shader(device, shaders::boardVertex, sizeof(shaders::boardVertex));
        fragmentShader = shader(device, shaders::boardFragment, sizeof(shaders::boardFragment));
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
        blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                               VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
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
        check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &config, nullptr, &opaquePipeline_));
        blend.blendEnable = VK_TRUE;
        depth.depthWriteEnable = VK_FALSE;
        raster.cullMode = VK_CULL_MODE_NONE;
        check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &config, nullptr, &overlayPipeline_));
        depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL; // Resolve the thin halo even at 16-bit depth.
        blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        // Add light from the cracks without changing the underlying heat mask.
        blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &config, nullptr, &glowPipeline_));
    }
    catch (...)
    {
        if (vertexShader)
            vkDestroyShaderModule(device, vertexShader, nullptr);
        if (fragmentShader)
            vkDestroyShaderModule(device, fragmentShader, nullptr);
        destroyPipelines(device);
        throw;
    }
    vkDestroyShaderModule(device, vertexShader, nullptr);
    vkDestroyShaderModule(device, fragmentShader, nullptr);
}

void BoardRenderer::destroyPipelines(VkDevice device) noexcept
{
    // A retired swapchain cannot recycle the frame that submitted the upload.
    turf_.releaseCompletedUpload();
    if (opaquePipeline_)
        vkDestroyPipeline(device, opaquePipeline_, nullptr);
    if (overlayPipeline_)
        vkDestroyPipeline(device, overlayPipeline_, nullptr);
    if (glowPipeline_)
        vkDestroyPipeline(device, glowPipeline_, nullptr);
    opaquePipeline_ = overlayPipeline_ = glowPipeline_ = VK_NULL_HANDLE;
}

void BoardRenderer::destroy(VkDevice device) noexcept
{
    destroyPipelines(device);
    vkDestroyPipeline(device, ballLightPipeline_, nullptr);
    ballLightPipeline_ = VK_NULL_HANDLE;
    ballLight_.destroy(device);
    if (shadowPipeline_)
        vkDestroyPipeline(device, shadowPipeline_, nullptr);
    if (shadowLayout_)
        vkDestroyPipelineLayout(device, shadowLayout_, nullptr);
    if (layout_)
        vkDestroyPipelineLayout(device, layout_, nullptr);
    if (descriptorPool_)
        vkDestroyDescriptorPool(device, descriptorPool_, nullptr);
    if (descriptorLayout_)
        vkDestroyDescriptorSetLayout(device, descriptorLayout_, nullptr);
    vkDestroyPipeline(device, skyPipeline_, nullptr);
    vkDestroyPipelineLayout(device, skyLayout_, nullptr);
    sky_.destroy(device);
    turf_.destroy();
    skyPipeline_ = VK_NULL_HANDLE;
    skyLayout_ = VK_NULL_HANDLE;
    skyReady_ = false;
    lightingTargetsReady_ = false;
    contacts_.destroy(device);
    visibilityMask_.destroy(device);
    if (shadowFramebuffer_)
        vkDestroyFramebuffer(device, shadowFramebuffer_, nullptr);
    if (shadowPass_)
        vkDestroyRenderPass(device, shadowPass_, nullptr);
    if (shadowSampler_)
        vkDestroySampler(device, shadowSampler_, nullptr);
    if (shadowView_)
        vkDestroyImageView(device, shadowView_, nullptr);
    if (shadowImage_)
        vkDestroyImage(device, shadowImage_, nullptr);
    if (shadowMemory_)
        vkFreeMemory(device, shadowMemory_, nullptr);
    if (scene_)
        vkDestroyBuffer(device, scene_, nullptr);
    if (sceneMemory_)
        vkFreeMemory(device, sceneMemory_, nullptr);
    if (vertices_)
        vkDestroyBuffer(device, vertices_, nullptr);
    if (verticesMemory_)
        vkFreeMemory(device, verticesMemory_, nullptr);
    shadowPipeline_ = VK_NULL_HANDLE;
    shadowLayout_ = layout_ = VK_NULL_HANDLE;
    descriptorPool_ = VK_NULL_HANDLE;
    descriptors_ = VK_NULL_HANDLE;
    descriptorLayout_ = VK_NULL_HANDLE;
    shadowFramebuffer_ = VK_NULL_HANDLE;
    shadowPass_ = VK_NULL_HANDLE;
    shadowSampler_ = VK_NULL_HANDLE;
    shadowView_ = VK_NULL_HANDLE;
    shadowImage_ = VK_NULL_HANDLE;
    shadowMemory_ = VK_NULL_HANDLE;
    scene_ = VK_NULL_HANDLE;
    sceneMemory_ = VK_NULL_HANDLE;
    vertices_ = VK_NULL_HANDLE;
    verticesMemory_ = VK_NULL_HANDLE;
    if (surfaceVertices_)
        vkDestroyBuffer(device, surfaceVertices_, nullptr);
    if (surfaceMemory_)
        vkFreeMemory(device, surfaceMemory_, nullptr);
    surfaceVertices_ = VK_NULL_HANDLE;
    surfaceMemory_ = VK_NULL_HANDLE;
    surfaceRanges_ = {};
    glow_ = {};
    mesh_.reset();
    prevActiveCheckpoint_.reset();
    prevGoalComplete_ = false;
    pulseStart_.fill(-10.f);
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
    const bool goalComplete = world.goal == GoalState::Complete;
    if (goalComplete && !prevGoalComplete_)
        pulseStart_[1] = view.ambientSeconds;
    if (world.activeCheckpoint && world.activeCheckpoint != prevActiveCheckpoint_ &&
        *world.activeCheckpoint < maxBoardCheckpoints)
        pulseStart_[2 + *world.activeCheckpoint] = view.ambientSeconds;
    prevGoalComplete_ = goalComplete;
    prevActiveCheckpoint_ = world.activeCheckpoint;
    glm::vec4 altarPulse(0.f);
    for (std::size_t i = 0; i < pulseStart_.size(); ++i)
    {
        if (view.ambientSeconds < pulseStart_[i])
            pulseStart_[i] = -10.f;
        altarPulse[static_cast<glm::length_t>(i)] = completionPulse(view.ambientSeconds - pulseStart_[i]);
    }
    const Scene scene = makeScene(extent, level, world, camera, view, *mesh_, visibilityMask_.parameters(),
                                  contacts_.parameters(), linearShadows_, altarPulse);
    board_ = camera.board;
    lightViewProjection_ = scene.lightViewProjection;

    // Replace the uniforms in command order: wait for earlier frames' reads, then publish the new values.
    VkMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(commands,
                         VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    vkCmdUpdateBuffer(commands, scene_, 0, sizeof(Scene), &scene);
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
    vkCmdBindVertexBuffers(commands, 0, 1, &surfaceVertices_, &surfaceVertexOffset_);
    for (const Mesh range : surfaceRanges_)
        if (range.count)
            cast(range, board_);
    vkCmdBindVertexBuffers(commands, 0, 1, &vertices_, &offset);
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
    auto draw = [&](Mesh mesh, glm::vec3 position, glm::vec3 scale, glm::vec4 color, Surface surface,
                    glm::quat orientation = glm::quat(1, 0, 0, 0), float chart = -1)
    {
        const Push push{modelMatrix(board_, position, scale, orientation),
                        glm::convertSRGBToLinear(color),
                        {float(surface), chart, 0, 0}};
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(push), &push);
        vkCmdDraw(commands, mesh.count, 1, mesh.first, 0);
    };

    // Opaque pass: floor, walls and ball write depth.
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, opaquePipeline_);
    if (skyOnly)
    {
        vkCmdBindVertexBuffers(commands, 0, 1, &vertices_, &offset);
        draw({0, 3}, glm::vec3(0), glm::vec3(1), glm::vec4(1), Sky);
        return;
    }
    vkCmdBindVertexBuffers(commands, 0, 1, &surfaceVertices_, &surfaceVertexOffset_);
    for (std::size_t i = 0; i < surfaceRanges_.size(); ++i)
    {
        if (!surfaceRanges_[i].count)
            continue;
        const auto material = baseMaterial(static_cast<BoardSurface>(i));
        const auto shading = material == BoardMaterial::Smooth ? Floor : Lit;
        draw(surfaceRanges_[i], glm::vec3(0), glm::vec3(1), {glm::vec3(appearance(material)), 1}, shading,
             glm::quat(1, 0, 0, 0), float(i));
    }
    vkCmdBindVertexBuffers(commands, 0, 1, &vertices_, &offset);
    if (ballAboveLava(level, world))
        draw(ball_, world.ball.position, glm::vec3(level.ball.radius), {1, 1, 1, 1}, Football,
             world.ball.orientation);
    draw({0, 3}, glm::vec3(0), glm::vec3(1), glm::vec4(1), Sky);
    if (glow_.count)
    {
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, glowPipeline_);
        vkCmdBindVertexBuffers(commands, 0, 1, &surfaceVertices_, &surfaceVertexOffset_);
        draw(glow_, glm::vec3(0), glm::vec3(1), glm::vec4(1), LavaGlow);
        vkCmdBindVertexBuffers(commands, 0, 1, &vertices_, &offset);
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
             {tint, glm::mix(.36f, .60f, progress)}, Flat);
    };
    beacon(level.goal, level.goalRadius, world.goal == GoalState::Outside ? 0.f : 1.f, goalTint(world.goal));
    for (std::size_t i = 0; i < level.checkpoints.size(); ++i)
        if (level.checkpoints[i].radius > 0)
            beacon(level.checkpoints[i].center, level.checkpoints[i].radius, checkpointProgress(world, i),
                   checkpointTint(world.activeCheckpoint == i));
}
} // namespace vt
