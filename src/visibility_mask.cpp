#include "visibility_mask.h"
#include "board_mesh.h"
#include "board_shaders.h"
#include "board_vulkan.h"
#include <algorithm>

namespace vt
{
namespace
{
using namespace boardvk;
constexpr uint32_t side = 1024;
constexpr VkImageSubresourceRange colorRange{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
struct MaskPush
{
    glm::vec4 parameters;
    glm::vec2 origin;
};
static_assert(sizeof(MaskPush) == 24 && sizeof(glm::vec2) == 8);

VkFormat maskFormat(VkPhysicalDevice physical)
{
    constexpr auto required =
        VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT |
        VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    // Only distance and age are stored. Both formats keep eight bits per channel.
    for (const VkFormat format : {VK_FORMAT_R8G8_UNORM, VK_FORMAT_R8G8B8A8_UNORM})
    {
        VkFormatProperties properties{};
        vkGetPhysicalDeviceFormatProperties(physical, format, &properties);
        if ((properties.optimalTilingFeatures & required) == required)
            return format;
    }
    throw std::runtime_error("No filterable color attachment for the visibility mask");
}
} // namespace

VkDescriptorImageInfo VisibilityMask::descriptor() const
{
    return {sampler_, view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
}

void VisibilityMask::init(VkPhysicalDevice physical, VkDevice device)
{
    // BoardRenderer owns the cleanup path even if initialization stops midway.
    const VkFormat format = maskFormat(physical);
    VkImageCreateInfo image{};
    image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = format;
    image.extent = {side, side, 1};
    image.mipLevels = image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.tiling = VK_IMAGE_TILING_OPTIMAL;
    image.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    check(vkCreateImage(device, &image, nullptr, &image_));
    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(device, image_, &requirements);
    allocate(physical, device, requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, memory_);
    check(vkBindImageMemory(device, image_, memory_, 0));

    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = image_;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = colorRange;
    check(vkCreateImageView(device, &view, nullptr, &view_));
    VkSamplerCreateInfo sampler{};
    sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW =
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    check(vkCreateSampler(device, &sampler, nullptr, &sampler_));

    VkAttachmentDescription color{};
    color.format = format;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    color.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const VkAttachmentReference attachment{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &attachment;
    // A single queue reuses the texture across frames, including camera-only frames.
    const VkSubpassDependency dependencies[] = {
        {VK_SUBPASS_EXTERNAL, 0,
         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
         VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0},
        {0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
         VK_ACCESS_SHADER_READ_BIT, 0}};
    VkRenderPassCreateInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass.attachmentCount = 1;
    pass.pAttachments = &color;
    pass.subpassCount = 1;
    pass.pSubpasses = &subpass;
    pass.dependencyCount = 2;
    pass.pDependencies = dependencies;
    check(vkCreateRenderPass(device, &pass, nullptr, &pass_));
    VkFramebufferCreateInfo framebuffer{};
    framebuffer.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebuffer.renderPass = pass_;
    framebuffer.attachmentCount = 1;
    framebuffer.pAttachments = &view_;
    framebuffer.width = framebuffer.height = side;
    framebuffer.layers = 1;
    check(vkCreateFramebuffer(device, &framebuffer, nullptr, &framebuffer_));
    createPipeline(device);
}

void VisibilityMask::createPipeline(VkDevice device)
{
    const VkPushConstantRange ranges[] = {{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(MaskPush)},
                                          {VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(MaskPush), sizeof(float)}};
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout.pushConstantRangeCount = std::size(ranges);
    layout.pPushConstantRanges = ranges;
    check(vkCreatePipelineLayout(device, &layout, nullptr, &layout_));

    // Two views of the same ring, one vertex apart. Each instance consumes one edge.
    const VkVertexInputBindingDescription bindings[] = {
        {0, sizeof(glm::vec2), VK_VERTEX_INPUT_RATE_INSTANCE},
        {1, sizeof(glm::vec2), VK_VERTEX_INPUT_RATE_INSTANCE}};
    const VkVertexInputAttributeDescription attributes[] = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0},
                                                            {1, 1, VK_FORMAT_R32G32_SFLOAT, 0}};
    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    input.vertexBindingDescriptionCount = std::size(bindings);
    input.vertexAttributeDescriptionCount = std::size(attributes);
    input.pVertexBindingDescriptions = bindings;
    input.pVertexAttributeDescriptions = attributes;
    VkPipelineInputAssemblyStateCreateInfo assembly{};
    assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    const VkViewport area{0, 0, float(side), float(side), 0, 1};
    const VkRect2D scissor{{0, 0}, {side, side}};
    VkPipelineViewportStateCreateInfo viewport{};
    viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = viewport.scissorCount = 1;
    viewport.pViewports = &area;
    viewport.pScissors = &scissor;
    VkPipelineRasterizationStateCreateInfo raster{};
    raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo samples{};
    samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    // First ADD age to the loaded mask, then MIN the new distance and age into it.
    VkPipelineColorBlendAttachmentState blend{};
    blend.blendEnable = VK_TRUE;
    blend.srcColorBlendFactor = blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.srcAlphaBlendFactor = blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend.colorBlendOp = blend.alphaBlendOp = VK_BLEND_OP_MIN;
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
    VkPipelineColorBlendStateCreateInfo colors{};
    colors.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colors.attachmentCount = 1;
    colors.pAttachments = &blend;

    const auto create = [&](const auto& vertex, const auto& fragment, VkPipeline& pipeline)
    {
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[0].pName = stages[1].pName = "main";
        try
        {
            stages[0].module = shader(device, vertex, sizeof(vertex));
            stages[1].module = shader(device, fragment, sizeof(fragment));
            VkGraphicsPipelineCreateInfo config{};
            config.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
            config.stageCount = 2;
            config.pStages = stages;
            config.pVertexInputState = &input;
            config.pInputAssemblyState = &assembly;
            config.pViewportState = &viewport;
            config.pRasterizationState = &raster;
            config.pMultisampleState = &samples;
            config.pColorBlendState = &colors;
            config.layout = layout_;
            config.renderPass = pass_;
            check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &config, nullptr, &pipeline));
        }
        catch (...)
        {
            for (auto& stage : stages)
                vkDestroyShaderModule(device, stage.module, nullptr);
            throw;
        }
        for (auto& stage : stages)
            vkDestroyShaderModule(device, stage.module, nullptr);
    };
    create(shaders::visibilityVertex, shaders::visibilityFragment, pipeline_);
    input.vertexBindingDescriptionCount = input.vertexAttributeDescriptionCount = 0;
    blend.colorBlendOp = blend.alphaBlendOp = VK_BLEND_OP_ADD;
    create(shaders::fogAgeVertex, shaders::fogAgeFragment, agePipeline_);
}

void VisibilityMask::setMesh(VkPhysicalDevice physical, VkDevice device, const BoardMesh& mesh)
{
    ready_ = false;
    constexpr float limit = 2 * MazeLayout::halfWidth + MazeLayout::fillet;
    parameters_ = {.5f / (mesh.halfSize() + boardWallThickness), MazeLayout::halfWidth, limit};
    // At most two angular events per edge, each with a near and a far vertex.
    const VkDeviceSize bytes = (4ull * (mesh.wallOutline().size() + 4) + 1) * sizeof(glm::vec2);
    if (bytes <= capacity_)
        return;
    vkDestroyBuffer(device, vertices_, nullptr);
    vkFreeMemory(device, verticesMemory_, nullptr);
    vertices_ = VK_NULL_HANDLE;
    verticesMemory_ = VK_NULL_HANDLE;
    capacity_ = 0;
    createBuffer(physical, device, bytes,
                 VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                 VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, vertices_, verticesMemory_);
    capacity_ = bytes;
}

void VisibilityMask::record(VkCommandBuffer commands, const VisibilityFrame& sight)
{
    const auto polygon = sight.polygon;
    const bool sameAttempt = ready_ && sight.clock.sameAttempt(lastClock_);
    // Keep the last valid view and its timestamp through a degenerate frame, but never across restarts.
    if (sameAttempt && polygon.empty())
        return;
    const unsigned elapsed = sight.clock.stepsSince(lastClock_);
    const bool moved = !sameAttempt || sight.origin != lastOrigin_;
    if (!moved && (elapsed == 0 || (sight.clock.instant() && lastClock_.instant())))
        return;
    if (polygon.size_bytes() + sizeof(glm::vec2) > capacity_)
        throw std::logic_error("Visibility polygon does not belong to the active board");
    if (moved && !polygon.empty())
    {
        VkBufferMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.buffer = vertices_;
        barrier.size = VK_WHOLE_SIZE;
        barrier.srcAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                             0, nullptr, 1, &barrier, 0, nullptr);
        // vkCmdUpdateBuffer copies at most 64 KiB per command. Repeat the first point to close the loop.
        constexpr std::size_t chunk = 65536 / sizeof(glm::vec2);
        for (std::size_t i = 0; i < polygon.size(); i += chunk)
            vkCmdUpdateBuffer(commands, vertices_, i * sizeof(glm::vec2),
                              std::min(chunk, polygon.size() - i) * sizeof(glm::vec2), polygon.data() + i);
        vkCmdUpdateBuffer(commands, vertices_, polygon.size_bytes(), sizeof(glm::vec2), polygon.data());
        std::swap(barrier.srcAccessMask, barrier.dstAccessMask);
        vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0,
                             0, nullptr, 1, &barrier, 0, nullptr);
    }
    if (!initialized_)
    {
        // LOAD requires a known layout even when the first draw clears every texel.
        VkImageMemoryBarrier initial{};
        initial.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        initial.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        initial.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        initial.srcQueueFamilyIndex = initial.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        initial.image = image_;
        initial.subresourceRange = colorRange;
        initial.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, nullptr, 0, nullptr, 1,
                             &initial);
        initialized_ = true;
    }
    VkRenderPassBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    begin.renderPass = pass_;
    begin.framebuffer = framebuffer_;
    begin.renderArea.extent = {side, side};
    vkCmdBeginRenderPass(commands, &begin, VK_SUBPASS_CONTENTS_INLINE);
    if (!ready_ || elapsed == FogClock::expired)
    {
        VkClearAttachment clear{};
        clear.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        clear.clearValue.color.float32[0] = clear.clearValue.color.float32[1] = 1.f;
        const VkClearRect rect{begin.renderArea, 0, 1};
        vkCmdClearAttachments(commands, 1, &clear, 1, &rect);
    }
    else
    {
        const float increment = float(elapsed) / FogClock::expired;
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, agePipeline_);
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(MaskPush),
                           sizeof(increment), &increment);
        vkCmdDraw(commands, 3, 1, 0, 0);
    }
    if (!polygon.empty())
    {
        const MaskPush push{parameters_, sight.origin};
        const VkBuffer buffers[] = {vertices_, vertices_};
        const VkDeviceSize offsets[] = {0, sizeof(glm::vec2)};
        vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
        vkCmdBindVertexBuffers(commands, 0, 2, buffers, offsets);
        vkCmdDraw(commands, 9, static_cast<uint32_t>(polygon.size()), 0, 0);
    }
    vkCmdEndRenderPass(commands);
    lastOrigin_ = sight.origin;
    lastClock_ = sight.clock;
    ready_ = !polygon.empty();
}

void VisibilityMask::destroy(VkDevice device) noexcept
{
    vkDestroyPipeline(device, agePipeline_, nullptr);
    vkDestroyPipeline(device, pipeline_, nullptr);
    vkDestroyPipelineLayout(device, layout_, nullptr);
    vkDestroyFramebuffer(device, framebuffer_, nullptr);
    vkDestroyRenderPass(device, pass_, nullptr);
    vkDestroySampler(device, sampler_, nullptr);
    vkDestroyImageView(device, view_, nullptr);
    vkDestroyImage(device, image_, nullptr);
    vkFreeMemory(device, memory_, nullptr);
    vkDestroyBuffer(device, vertices_, nullptr);
    vkFreeMemory(device, verticesMemory_, nullptr);
    agePipeline_ = VK_NULL_HANDLE;
    pipeline_ = VK_NULL_HANDLE;
    layout_ = VK_NULL_HANDLE;
    framebuffer_ = VK_NULL_HANDLE;
    pass_ = VK_NULL_HANDLE;
    sampler_ = VK_NULL_HANDLE;
    view_ = VK_NULL_HANDLE;
    image_ = VK_NULL_HANDLE;
    memory_ = VK_NULL_HANDLE;
    vertices_ = VK_NULL_HANDLE;
    verticesMemory_ = VK_NULL_HANDLE;
    capacity_ = 0;
    initialized_ = false;
    ready_ = false;
}
} // namespace vt
