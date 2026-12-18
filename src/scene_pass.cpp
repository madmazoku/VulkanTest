#include "scene_pass.h"
#include "board_shaders.h"
#include "board_vulkan.h"
#include "swapchain_plan.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace vt
{
namespace
{
using namespace boardvk;
// sRGB storage keeps dark sky gradients at 8 bits. Blending and texture reads
// operate in linear RGB. Alpha carries visibility and is never gamma corrected.
VkFormat sceneColorFormat(VkPhysicalDevice physical)
{
    constexpr auto required = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT |
                              VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT |
                              VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    for (auto format : {VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R16G16B16A16_SFLOAT})
    {
        VkFormatProperties caps{};
        vkGetPhysicalDeviceFormatProperties(physical, format, &caps);
        if ((caps.optimalTilingFeatures & required) == required)
            return format;
    }
    throw std::runtime_error("No blendable sRGB or floating-point Vulkan scene format");
}

struct HeatPush
{
    glm::mat4 clipToBoard;
    glm::vec4 sight;
    glm::vec4 pit;    // Center of the mouth, radius. Zero radius copies the unmodified scene.
    glm::vec4 column; // Rise vector, radius increase.
    float seconds;
    float pixels;
    float flash;
    float lavaZ;
};
static_assert(offsetof(HeatPush, seconds) == 112 && sizeof(HeatPush) <= 128);

VkRect2D scissorFor(glm::vec4 bounds, VkExtent2D extent)
{
    const glm::vec2 size(extent.width, extent.height);
    const glm::ivec2 lo(glm::floor((glm::vec2(bounds) + 1.f) * .5f * size));
    const glm::ivec2 hi(glm::ceil((glm::vec2(bounds.z, bounds.w) + 1.f) * .5f * size));
    return {{lo.x, lo.y}, {uint32_t(hi.x - lo.x), uint32_t(hi.y - lo.y)}};
}

} // namespace

void ScenePass::createTarget(VkPhysicalDevice physical, VkDevice device, Target& target, VkFormat format,
                             VkImageUsageFlags usage, VkImageAspectFlags aspect)
{
    VkImageCreateInfo image{};
    image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = format;
    image.extent = {extent_.width, extent_.height, 1};
    image.mipLevels = image.arrayLayers = 1;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.tiling = VK_IMAGE_TILING_OPTIMAL;
    image.usage = usage;
    check(vkCreateImage(device, &image, nullptr, &target.image));
    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(device, target.image, &requirements);
    allocate(physical, device, requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, target.memory);
    check(vkBindImageMemory(device, target.image, target.memory, 0));
    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = target.image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format;
    view.subresourceRange = {aspect, 0, 1, 0, 1};
    check(vkCreateImageView(device, &view, nullptr, &target.view));
}

void ScenePass::init(VkPhysicalDevice physical, VkDevice device, VkExtent2D extent, VkRenderPass output,
                     VkFormat outputFormat, VkDescriptorImageInfo sight)
{
    extent_ = extent;
    const auto colorFormat = sceneColorFormat(physical);
    const auto depth = sampledDepthFormat(physical);
    createTarget(physical, device, color_, colorFormat,
                 VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createTarget(physical, device, depth_, depth,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                 VK_IMAGE_ASPECT_DEPTH_BIT);

    VkAttachmentDescription attachments[2]{};
    for (auto& attachment : attachments)
    {
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    }
    attachments[0].format = colorFormat;
    attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    attachments[1].format = depth;
    attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

    const VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkAttachmentReference depthRef{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    subpass.pDepthStencilAttachment = &depthRef;
    // One graphics queue reuses both images. Finish previous sampling and depth writes
    // before clearing, then make both images readable by the distortion pass.
    constexpr VkPipelineStageFlags writes = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                            VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    constexpr VkAccessFlags attachmentWrites =
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    const VkSubpassDependency dependencies[] = {
        {VK_SUBPASS_EXTERNAL, 0, writes | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, writes,
         attachmentWrites | VK_ACCESS_SHADER_READ_BIT,
         attachmentWrites | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
         0},
        {0, VK_SUBPASS_EXTERNAL, writes, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, attachmentWrites,
         VK_ACCESS_SHADER_READ_BIT, 0}};
    VkRenderPassCreateInfo pass{};
    pass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    pass.attachmentCount = std::size(attachments);
    pass.pAttachments = attachments;
    pass.subpassCount = 1;
    pass.pSubpasses = &subpass;
    pass.dependencyCount = std::size(dependencies);
    pass.pDependencies = dependencies;
    check(vkCreateRenderPass(device, &pass, nullptr, &pass_));
    const VkImageView views[] = {color_.view, depth_.view};
    VkFramebufferCreateInfo framebuffer{};
    framebuffer.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebuffer.renderPass = pass_;
    framebuffer.attachmentCount = std::size(views);
    framebuffer.pAttachments = views;
    framebuffer.width = extent.width;
    framebuffer.height = extent.height;
    framebuffer.layers = 1;
    check(vkCreateFramebuffer(device, &framebuffer, nullptr, &framebuffer_));
    createPipeline(device, output, outputFormat, sight);
}

void ScenePass::createPipeline(VkDevice device, VkRenderPass output, VkFormat outputFormat,
                               VkDescriptorImageInfo sight)
{
    VkSamplerCreateInfo sampler{};
    sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW =
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    check(vkCreateSampler(device, &sampler, nullptr, &sampler_));
    const VkDescriptorImageInfo images[] = {
        {sampler_, color_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {sampler_, depth_.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL},
        sight};
    constexpr uint32_t count = std::size(images);
    constexpr auto type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    VkDescriptorSetLayoutBinding bindings[count]{};
    for (uint32_t i = 0; i < count; ++i)
        bindings[i] = {i, type, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo setLayout{};
    setLayout.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    setLayout.bindingCount = count;
    setLayout.pBindings = bindings;
    check(vkCreateDescriptorSetLayout(device, &setLayout, nullptr, &setLayout_));
    const VkDescriptorPoolSize size{type, count};
    VkDescriptorPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool.maxSets = pool.poolSizeCount = 1;
    pool.pPoolSizes = &size;
    check(vkCreateDescriptorPool(device, &pool, nullptr, &pool_));
    VkDescriptorSetAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    alloc.descriptorPool = pool_;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &setLayout_;
    check(vkAllocateDescriptorSets(device, &alloc, &set_));
    VkWriteDescriptorSet writes[count]{};
    for (uint32_t i = 0; i < count; ++i)
    {
        writes[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[i].dstSet = set_;
        writes[i].dstBinding = i;
        writes[i].descriptorCount = 1;
        writes[i].descriptorType = type;
        writes[i].pImageInfo = &images[i];
    }
    vkUpdateDescriptorSets(device, count, writes, 0, nullptr);

    const VkPushConstantRange range{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(HeatPush)};
    VkPipelineLayoutCreateInfo layout{};
    layout.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout.setLayoutCount = 1;
    layout.pSetLayouts = &setLayout_;
    layout.pushConstantRangeCount = 1;
    layout.pPushConstantRanges = &range;
    check(vkCreatePipelineLayout(device, &layout, nullptr, &layout_));
    VkPipelineVertexInputStateCreateInfo input{};
    input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineColorBlendAttachmentState blend{};
    blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT |
                           VK_COLOR_COMPONENT_A_BIT;
    const VkBool32 hardwareSrgb = encodesSrgb(outputFormat);
    const VkSpecializationMapEntry entry{0, 0, sizeof(hardwareSrgb)};
    const VkSpecializationInfo constants{1, &entry, sizeof(hardwareSrgb), &hardwareSrgb};
    createTrianglePipeline(device, output, layout_, extent_, input, blend, shaders::fullscreenVertex,
                           shaders::heatHazeFragment, pipeline_, true, &constants);
}

void ScenePass::begin(VkCommandBuffer commands) const
{
    VkClearValue clear[2]{};
    clear[1].depthStencil = {1.f, 0};
    VkRenderPassBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    begin.renderPass = pass_;
    begin.framebuffer = framebuffer_;
    begin.renderArea.extent = extent_;
    begin.clearValueCount = std::size(clear);
    begin.pClearValues = clear;
    vkCmdBeginRenderPass(commands, &begin, VK_SUBPASS_CONTENTS_INLINE);
}

void ScenePass::composite(VkCommandBuffer commands, const BoardCamera& camera, const BoardView& view,
                          std::span<const HeatSource> sources, const WorldFrame& world, glm::vec4 sight) const
{
    vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &set_, 0, nullptr);
    HeatPush push{};
    const auto draw = [&](VkRect2D rect)
    {
        vkCmdSetScissor(commands, 0, 1, &rect);
        vkCmdPushConstants(commands, layout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDraw(commands, 3, 1, 0, 0);
    };
    draw({{0, 0}, extent_});
    if (!view.heatHaze || sources.empty())
        return;

    // Only shade the projected rectangle of each pit. No per-pixel loop over the maze.
    const auto boardToClip = camera.viewProjection * camera.board;
    const auto column = makeHeatColumn(world.tiltRadians);
    push.clipToBoard = glm::inverse(glm::dmat4(boardToClip));
    push.sight = sight;
    push.column = {column.rise, column.spread};
    push.seconds = view.ambientSeconds;
    push.lavaZ = lavaHeight;
    push.pixels = .0035f * std::min(extent_.width, extent_.height) * view.zoom;
    for (const auto& source : sources)
    {
        const auto bounds = heatBounds(boardToClip, source.mouth, source.radius, column);
        const auto rect = scissorFor(bounds, extent_);
        if (!rect.extent.width || !rect.extent.height)
            continue;
        push.pit = {source.mouth, source.radius};
        push.flash = glm::distance(glm::vec2(world.fallOrigin), glm::vec2(source.mouth)) <= source.radius
                         ? world.lavaFlash
                         : 0.f;
        draw(rect);
    }
}

void ScenePass::destroy(VkDevice device) noexcept
{
    vkDestroyPipeline(device, pipeline_, nullptr);
    vkDestroyPipelineLayout(device, layout_, nullptr);
    vkDestroyDescriptorPool(device, pool_, nullptr);
    vkDestroyDescriptorSetLayout(device, setLayout_, nullptr);
    vkDestroySampler(device, sampler_, nullptr);
    vkDestroyFramebuffer(device, framebuffer_, nullptr);
    vkDestroyRenderPass(device, pass_, nullptr);
    for (auto* target : {&color_, &depth_})
    {
        vkDestroyImageView(device, target->view, nullptr);
        vkDestroyImage(device, target->image, nullptr);
        vkFreeMemory(device, target->memory, nullptr);
        *target = {};
    }
    pipeline_ = VK_NULL_HANDLE;
    layout_ = VK_NULL_HANDLE;
    pool_ = VK_NULL_HANDLE;
    setLayout_ = VK_NULL_HANDLE;
    set_ = VK_NULL_HANDLE;
    sampler_ = VK_NULL_HANDLE;
    framebuffer_ = VK_NULL_HANDLE;
    pass_ = VK_NULL_HANDLE;
}
} // namespace vt
