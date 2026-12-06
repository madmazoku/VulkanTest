#include "board_renderer.h"
#include "board_shaders.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <stdexcept>
#include <string>
#include <vector>

namespace vt
{
namespace
{
struct Vertex
{
    glm::vec3 position;
    glm::vec3 normal;
    float opacity = 1;
    glm::vec2 materialPoint{0};
};

// Shared by every draw of the main pass; matches the Scene block of board.vert/board.frag.
struct Scene
{
    glm::mat4 viewProjection;
    glm::mat4 lightViewProjection;
    glm::vec4 lightDirection; // World-space direction towards the light.
    glm::vec4 eye;
    glm::vec4 boardSize;
    glm::vec4 boardUp;     // Board +Z normal in world space.
    glm::vec4 floorFinish; // Smooth and rough rolling resistance, generated-pattern flag.
    std::array<glm::vec4, maxBoardMaterialRegions> materialRegions;
    std::array<glm::vec4, maxBoardMaterialRegions> regionAppearance;
};
static_assert(maxBoardMaterialRegions == 4 && sizeof(Scene) == 336);

// The static floor lattice precedes the vertices in the level buffer. Its descriptor starts at offset zero.
static_assert(FloorPattern::side == 32 && sizeof(FloorPattern::Samples) == 4096);
constexpr VkDeviceSize surfaceVertexOffset = sizeof(FloorPattern::Samples);

struct Push
{
    glm::mat4 model;
    glm::vec4 color;
    glm::vec4 options; // x: shading, y: surface chart, w: angular fill.
};
static_assert(sizeof(Push) == 96 && offsetof(Push, color) == 64);

enum Surface : int
{
    Flat = 0,
    Lit = 1,
    Football = 2,
    Checkerboard = 3
};

constexpr VkVertexInputBindingDescription vertexBinding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
constexpr VkVertexInputAttributeDescription vertexAttributes[] = {
    {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
    {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
    {2, 0, VK_FORMAT_R32_SFLOAT, offsetof(Vertex, opacity)},
    {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, materialPoint)}};

constexpr uint32_t shadowSize = 2048;
constexpr glm::vec3 up{0, 0, 1};

void check(VkResult result)
{
    if (result != VK_SUCCESS)
        throw std::runtime_error("Board renderer Vulkan error " + std::to_string(result));
}

void quad(std::vector<Vertex>& vertices, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 normal)
{
    for (auto p : {a, b, c, a, c, d})
        vertices.push_back({p, normal});
}

void ring(std::vector<Vertex>& vertices, float innerRadius)
{
    constexpr int sides = 64;
    for (int i = 0; i < sides; ++i)
    {
        const float a = glm::two_pi<float>() * float(i) / sides;
        const float b = glm::two_pi<float>() * float(i + 1) / sides;
        const glm::vec3 p{std::cos(a), std::sin(a), 0}, q{std::cos(b), std::sin(b), 0};
        quad(vertices, p * innerRadius, p, q, q * innerRadius, up);
    }
}

void arrowhead(std::vector<Vertex>& vertices, float base, float tip)
{
    const float width = std::copysign(.17f, tip - base);
    vertices.push_back({{base, -width, 0}, up});
    vertices.push_back({{tip, 0, 0}, up});
    vertices.push_back({{base, width, 0}, up});
}

void sphere(std::vector<Vertex>& v)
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

VkShaderModule shader(VkDevice device, const uint32_t* code, std::size_t bytes)
{
    VkShaderModule result = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = bytes;
    info.pCode = code;
    check(vkCreateShaderModule(device, &info, nullptr, &result));
    return result;
}

uint32_t memoryType(VkPhysicalDevice physicalDevice, uint32_t allowed, VkMemoryPropertyFlags required)
{
    VkPhysicalDeviceMemoryProperties types{};
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &types);
    for (uint32_t type = 0; type < types.memoryTypeCount; ++type)
    {
        if ((allowed & (1u << type)) && (types.memoryTypes[type].propertyFlags & required) == required)
            return type;
    }
    throw std::runtime_error("No suitable Vulkan memory type for the board renderer");
}

void allocate(VkPhysicalDevice physicalDevice, VkDevice device, const VkMemoryRequirements& requirements,
              VkMemoryPropertyFlags flags, VkDeviceMemory& memory)
{
    VkMemoryAllocateInfo allocation{};
    allocation.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocation.allocationSize = requirements.size;
    allocation.memoryTypeIndex = memoryType(physicalDevice, requirements.memoryTypeBits, flags);
    check(vkAllocateMemory(device, &allocation, nullptr, &memory));
}

void createBuffer(VkPhysicalDevice physicalDevice, VkDevice device, VkDeviceSize bytes,
                  VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, VkBuffer& buffer,
                  VkDeviceMemory& memory)
{
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = bytes;
    info.usage = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    check(vkCreateBuffer(device, &info, nullptr, &buffer));
    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device, buffer, &requirements);
    allocate(physicalDevice, device, requirements, properties, memory);
    check(vkBindBufferMemory(device, buffer, memory, 0));
}

VkFormat shadowFormat(VkPhysicalDevice physicalDevice)
{
    constexpr auto features =
        VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    VkFormatProperties properties{};
    vkGetPhysicalDeviceFormatProperties(physicalDevice, VK_FORMAT_D32_SFLOAT, &properties);
    // D16 supports both uses on every Vulkan implementation.
    return (properties.optimalTilingFeatures & features) == features ? VK_FORMAT_D32_SFLOAT
                                                                     : VK_FORMAT_D16_UNORM;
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
    case BoardMaterial::Checkerboard:
        return {1, 1, 1, 1}; // Alpha selects checkerboard shading in the material overrides.
    case BoardMaterial::Hole:
        return {.19f, .29f, .32f, 0};
    case BoardMaterial::Grip:
        return {1, 1, 1, 2}; // Rough checkerboard. Both floor finishes share one physical scale.
    case BoardMaterial::Border:
        return {.23f, .38f, .45f, 0};
    }
    return glm::vec4(1);
}

struct Pose
{
    Scene scene;
    glm::mat4 board;
};

Pose makePose(VkExtent2D extent, const LevelDefinition& level, const WorldFrame& world, BoardView view,
              const BoardMesh& mesh)
{
    const float aspect = extent.width && extent.height ? float(extent.width) / float(extent.height) : 1.0f;
    const auto camera = makeBoardCamera(aspect, level, world, view);

    // One orthographic light cascade covers the sphere that bounds the board for any tilt.
    const float radius = glm::length(glm::vec3(level.halfSize + boardWallThickness,
                                               std::max(3.0f, level.wallHeight + 2 * level.ball.radius)));
    const glm::mat4 lightView =
        glm::lookAtRH(camera.lightDirection * radius * 1.5f, glm::vec3(0), camera.lightUp);
    const glm::mat4 lightProjection =
        glm::orthoRH_ZO(-radius, radius, -radius, radius, radius * 0.25f, radius * 2.75f);

    Scene scene{camera.viewProjection,
                lightProjection * lightView,
                glm::vec4(camera.lightDirection, 0),
                glm::vec4(camera.eye, 1),
                glm::vec4(2.0f * level.halfSize, 0, 0),
                glm::vec4(camera.boardUp, 0),
                {level.surfaces[static_cast<std::size_t>(BoardMaterial::Checkerboard)].rollingResistance,
                 level.surfaces[static_cast<std::size_t>(BoardMaterial::Grip)].rollingResistance,
                 level.floorPatternSeed ? 1.f : 0.f, 0.f},
                {},
                {}};
    const auto regions = mesh.materialRegions();
    for (std::size_t i = 0; i < regions.size(); ++i)
    {
        const auto& region = regions[i];
        scene.materialRegions[i] = {region.center, region.radius, float(region.surface)};
        scene.regionAppearance[i] = appearance(region.material);
    }
    return {scene, camera.board};
}
} // namespace

void BoardRenderer::init(VkPhysicalDevice physicalDevice, VkDevice device)
{
    destroy(device);
    std::vector<Vertex> geometry;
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
                 const Vertex bottomP{{p, 0}, up, 1}, bottomQ{{q, 0}, up, 1};
                 const Vertex topP{{p * .50f, 1}, up, 0}, topQ{{q * .50f, 1}, up, 0};
                 for (const auto& vertex : {bottomP, bottomQ, topQ, bottomP, topQ, topP})
                     v.push_back(vertex);
             }
         });
    mesh(ring_, [](auto& v) { ring(v, .91f); });
    mesh(captureRing_, [](auto& v) { ring(v, .76f); });
    mesh(arrow_,
         [](auto& v)
         {
             quad(v, {0, -.065f, 0}, {.28f, -.065f, 0}, {.28f, .065f, 0}, {0, .065f, 0}, up);
             arrowhead(v, .27f, .52f);
         });
    mesh(doubleArrow_,
         [](auto& v)
         {
             quad(v, {0, -.065f, 0}, {.37f, -.065f, 0}, {.37f, .065f, 0}, {0, .065f, 0}, up);
             arrowhead(v, .37f, .57f);
             arrowhead(v, 0, -.20f);
         });
    mesh(disk_,
         [](auto& v)
         {
             constexpr int sides = 48;
             for (int i = 0; i < sides; ++i)
             {
                 const float a = glm::two_pi<float>() * float(i) / sides;
                 const float b = glm::two_pi<float>() * float(i + 1) / sides;
                 v.push_back({{0, 0, 0}, up, 1});
                 v.push_back({{std::cos(a), std::sin(a), 0}, up, 0});
                 v.push_back({{std::cos(b), std::sin(b), 0}, up, 0});
             }
         });

    VkShaderModule shadowShader = VK_NULL_HANDLE;
    try
    {
        const VkDeviceSize bytes = geometry.size() * sizeof(Vertex);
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
        const VkFormat format = shadowFormat(physicalDevice);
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

        // Main pass bindings: set 0 holds the scene uniforms and the shadow map.
        const VkDescriptorSetLayoutBinding bindings[] = {
            {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
             VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo setLayout{};
        setLayout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        setLayout.bindingCount = 3;
        setLayout.pBindings = bindings;
        check(vkCreateDescriptorSetLayout(device, &setLayout, nullptr, &descriptorLayout_));
        const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2},
                                              {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1}};
        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = 1;
        poolInfo.poolSizeCount = 2;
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
        VkWriteDescriptorSet writes[2]{};
        writes[0].sType = writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = writes[1].dstSet = descriptors_;
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = writes[1].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[0].pBufferInfo = &sceneInfo;
        writes[1].dstBinding = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[1].pImageInfo = &shadowInfo;
        vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);

        const VkPushConstantRange drawRange{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                                            sizeof(Push)};
        VkPipelineLayoutCreateInfo layout{};
        layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layout.setLayoutCount = 1;
        layout.pSetLayouts = &descriptorLayout_;
        layout.pushConstantRangeCount = 1;
        layout.pPushConstantRanges = &drawRange;
        check(vkCreatePipelineLayout(device, &layout, nullptr, &layout_));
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
        raster.depthBiasSlopeFactor = 1.1f;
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

void BoardRenderer::setMesh(VkPhysicalDevice physicalDevice, VkDevice device,
                            const std::shared_ptr<const BoardMesh>& mesh)
{
    if (mesh == mesh_)
        return;

    // Expand the indexed CPU mesh once, keeping the face normals and surface coordinates for shading.
    std::vector<Vertex> vertices;
    vertices.reserve(mesh->triangles().size() * 3);
    auto ranges = surfaceRanges_;
    for (std::size_t i = 0; i < ranges.size(); ++i)
    {
        const auto surface = static_cast<BoardSurface>(i);
        const auto first = static_cast<std::uint32_t>(vertices.size());
        for (const auto& triangle : mesh->triangles())
        {
            if (triangle.surface != surface)
                continue;
            for (const auto index : triangle.vertices)
            {
                const auto point = mesh->vertices()[index];
                vertices.push_back({point, triangle.normal, 1, surfaceCoordinates(surface, point)});
            }
        }
        ranges[i] = {first, static_cast<std::uint32_t>(vertices.size()) - first};
    }

    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    try
    {
        const VkDeviceSize vertexBytes = vertices.size() * sizeof(Vertex);
        const VkDeviceSize bytes = surfaceVertexOffset + vertexBytes;
        createBuffer(physicalDevice, device, bytes,
                     VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, buffer,
                     memory);
        void* mapped = nullptr;
        check(vkMapMemory(device, memory, 0, bytes, 0, &mapped));
        std::memcpy(mapped, mesh->floorPattern().samples().data(), surfaceVertexOffset);
        std::memcpy(static_cast<std::byte*>(mapped) + surfaceVertexOffset, vertices.data(), vertexBytes);
        vkUnmapMemory(device, memory);
        if (surfaceVertices_)
            check(vkDeviceWaitIdle(device));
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
    const VkDescriptorBufferInfo patternInfo{buffer, 0, surfaceVertexOffset};
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = descriptors_;
    write.dstBinding = 2;
    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    write.descriptorCount = 1;
    write.pBufferInfo = &patternInfo;
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    surfaceVertices_ = buffer;
    surfaceMemory_ = memory;
    surfaceRanges_ = ranges;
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
        blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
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
    if (opaquePipeline_)
        vkDestroyPipeline(device, opaquePipeline_, nullptr);
    if (overlayPipeline_)
        vkDestroyPipeline(device, overlayPipeline_, nullptr);
    opaquePipeline_ = overlayPipeline_ = VK_NULL_HANDLE;
}

void BoardRenderer::destroy(VkDevice device) noexcept
{
    destroyPipelines(device);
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
    mesh_.reset();
}

void BoardRenderer::prepare(VkCommandBuffer commands, VkExtent2D extent, const LevelDefinition& level,
                            const WorldFrame& world, BoardView view)
{
    if (!extent.width || !extent.height)
        return;
    const Pose pose = makePose(extent, level, world, view, *mesh_);
    board_ = pose.board;
    lightViewProjection_ = pose.scene.lightViewProjection;

    // Replace the uniforms in command order: wait for earlier frames' reads, then publish the new values.
    VkMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(commands,
                         VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    vkCmdUpdateBuffer(commands, scene_, 0, sizeof(Scene), &pose.scene);
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_UNIFORM_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1,
                         &barrier, 0, nullptr, 0, nullptr);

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
    vkCmdBindVertexBuffers(commands, 0, 1, &surfaceVertices_, &surfaceVertexOffset);
    for (const Mesh range : surfaceRanges_)
        if (range.count)
            cast(range, board_);
    vkCmdBindVertexBuffers(commands, 0, 1, &vertices_, &offset);
    if (world.ball.position.z > -level.ball.radius)
        cast(ball_, modelMatrix(board_, world.ball.position, glm::vec3(level.ball.radius)));
    vkCmdEndRenderPass(commands);
}

void BoardRenderer::draw(VkCommandBuffer commands, VkExtent2D extent, const LevelDefinition& level,
                         const WorldFrame& world, BoardView) const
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
                    glm::quat orientation = glm::quat(1, 0, 0, 0), float chart = -1, float fill = 1.0f)
    {
        const Push push{
            modelMatrix(board_, position, scale, orientation), color, {float(surface), chart, 0, fill}};
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(push), &push);
        vkCmdDraw(commands, mesh.count, 1, mesh.first, 0);
    };

    // Opaque pass: floor, walls and ball write depth.
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, opaquePipeline_);
    vkCmdBindVertexBuffers(commands, 0, 1, &surfaceVertices_, &surfaceVertexOffset);
    for (std::size_t i = 0; i < surfaceRanges_.size(); ++i)
    {
        if (!surfaceRanges_[i].count)
            continue;
        const auto material = baseMaterial(static_cast<BoardSurface>(i));
        const auto shading = material == BoardMaterial::Checkerboard ? Checkerboard : Lit;
        draw(surfaceRanges_[i], glm::vec3(0), glm::vec3(1), {glm::vec3(appearance(material)), 1}, shading,
             glm::quat(1, 0, 0, 0), float(i));
    }
    vkCmdBindVertexBuffers(commands, 0, 1, &vertices_, &offset);
    // Once the ball is fully below the floor, fade it into the darkness seen through the opening.
    const float ballRadius = level.ball.radius;
    const float ballOpacity = 1 - glm::smoothstep(ballRadius, 3.5f * ballRadius, -world.ball.position.z);
    if (ballOpacity < 1)
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, overlayPipeline_);
    if (ballOpacity > 0)
        draw(ball_, world.ball.position, glm::vec3(ballRadius), {1, 1, 1, ballOpacity}, Football,
             world.ball.orientation);

    // Markers and beacons are depth-tested overlays. The opaque board can occlude them.
    if (ballOpacity == 1)
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, overlayPipeline_);

    enum class PointKind
    {
        Start,
        Goal,
        Checkpoint
    };
    const auto marker = [&](glm::vec2 position, float radius, PointKind kind, bool active, float progress)
    {
        glm::vec3 tint;
        switch (kind)
        {
        case PointKind::Start:
            tint = {.28f, .86f, 1};
            break;
        case PointKind::Goal:
            tint = progress >= 1 ? glm::vec3(.65f, 1, .45f) : glm::vec3(1, .77f, .29f);
            break;
        case PointKind::Checkpoint:
            tint = {.69f, .51f, 1};
            break;
        }

        const bool checkpoint = kind == PointKind::Checkpoint;
        const float fill = active && checkpoint ? 1.0f : std::clamp(progress, 0.0f, 1.0f);
        if (kind != PointKind::Start)
        {
            // The cap stays below the glass, which clears even a low board by one ball radius.
            const float intensity = checkpoint ? fill : float(active);
            const float height = level.ball.radius * glm::mix(1.8f, 2.45f, intensity);
            draw(beacon_, {position, level.ball.radius * .03f}, {radius * .27f, radius * .27f, height},
                 {tint, glm::mix(.36f, .60f, intensity)}, Flat);
        }
        draw(disk_, {position, .010f}, glm::vec3(radius), {tint, active ? .16f : .09f}, Flat);
        draw(ring_, {position, .016f}, glm::vec3(radius), {tint, active ? .73f : .46f}, Flat);
        if (active && kind == PointKind::Start)
            draw(ring_, {position, .018f}, glm::vec3(radius * .77f), {tint, .74f}, Flat);
        if (kind == PointKind::Goal)
            draw(ring_, {position, .018f}, glm::vec3(radius * .28f), {tint, .55f}, Flat);
        if (fill > 0)
        {
            const float trackRadius = radius * (checkpoint ? .85f : 1.11f);
            const Mesh& track = checkpoint ? captureRing_ : ring_;
            draw(track, {position, .022f}, glm::vec3(trackRadius), {tint, .32f}, Flat);
            draw(track, {position, .025f}, glm::vec3(trackRadius), {glm::mix(tint, glm::vec3(1), .55f), 1},
                 Flat, glm::quat(1, 0, 0, 0), -1, fill);
        }

        for (int i = 0; i < 4; ++i)
        {
            const bool inward = kind == PointKind::Goal;
            const float angle = float(i) * glm::half_pi<float>();
            const glm::vec2 direction{std::cos(angle), std::sin(angle)};
            const auto rotation = glm::angleAxis(angle + (inward ? glm::pi<float>() : 0.0f), up);
            const float distance = inward ? 1.75f : checkpoint ? 1.37f : 1.10f;
            draw(checkpoint ? doubleArrow_ : arrow_, {position + direction * radius * distance, .020f},
                 glm::vec3(radius), {tint, active ? .87f : .58f}, Flat, rotation);
        }
    };

    marker(level.start, level.startRadius, PointKind::Start, !world.activeCheckpoint, 0);
    for (std::size_t i = 0; i < level.checkpoints.size(); ++i)
    {
        const auto& checkpoint = level.checkpoints[i];
        if (checkpoint.radius > 0)
            marker(checkpoint.center, checkpoint.radius, PointKind::Checkpoint, world.activeCheckpoint == i,
                   world.chargingCheckpoint == i ? world.checkpointHold : 0);
    }
    marker(level.goal, level.goalRadius, PointKind::Goal, world.goal != GoalState::Outside, world.goalHold);
}
} // namespace vt
