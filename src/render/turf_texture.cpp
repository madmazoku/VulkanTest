#include "render/turf_texture.h"
#include "render/vk/vulkan_helpers.h"
#include "turf_data.h"
#include <array>
#include <cstring>

namespace vt::boardvk
{
namespace
{
constexpr VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, turf::levels, 0, turf::layers};
static_assert(turf::side == (1u << (turf::levels - 1)));
static_assert(sizeof(turf::pixels) == turf::layers * 4 * (4 * turf::side * turf::side - 1) / 3);
} // namespace

void TurfTexture::init(VkPhysicalDevice physical, VkDevice device)
{
    device_ = device;
    VkImageCreateInfo image{};
    image.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image.imageType = VK_IMAGE_TYPE_2D;
    image.format = VK_FORMAT_R8G8B8A8_UNORM;
    image.extent = {turf::side, turf::side, 1};
    image.mipLevels = turf::levels;
    image.arrayLayers = turf::layers;
    image.samples = VK_SAMPLE_COUNT_1_BIT;
    image.tiling = VK_IMAGE_TILING_OPTIMAL;
    image.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    check(vkCreateImage(device, &image, nullptr, &image_));
    VkMemoryRequirements requirements{};
    vkGetImageMemoryRequirements(device, image_, &requirements);
    allocate(physical, device, requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, memory_);
    check(vkBindImageMemory(device, image_, memory_, 0));

    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = image_;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    view.format = image.format;
    view.subresourceRange = range;
    check(vkCreateImageView(device, &view, nullptr, &view_));
    VkSamplerCreateInfo sampler{};
    sampler.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.maxLod = float(turf::levels - 1);
    check(vkCreateSampler(device, &sampler, nullptr, &sampler_));

    createBuffer(physical, device, sizeof(turf::pixels), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, staging_,
                 stagingMemory_);
    void* mapped = nullptr;
    check(vkMapMemory(device, stagingMemory_, 0, sizeof(turf::pixels), 0, &mapped));
    std::memcpy(mapped, turf::pixels, sizeof(turf::pixels));
    vkUnmapMemory(device, stagingMemory_);
}

void TurfTexture::prepare(VkCommandBuffer commands)
{
    if (!staging_)
        return;
    if (uploadFrame_)
    {
        // FrameRender waits on this frame's fence before recycling its command buffer.
        if (commands == uploadFrame_)
            releaseCompletedUpload();
        return;
    }
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image_;
    barrier.subresourceRange = range;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
                         nullptr, 0, nullptr, 1, &barrier);

    std::array<VkBufferImageCopy, turf::levels> copies{};
    VkDeviceSize offset = 0;
    for (unsigned i = 0; i < turf::levels; ++i)
    {
        const unsigned side = turf::side >> i;
        copies[i].bufferOffset = offset;
        copies[i].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, turf::layers};
        copies[i].imageExtent = {side, side, 1};
        offset += turf::layers * 4 * side * side;
    }
    vkCmdCopyBufferToImage(commands, staging_, image_, barrier.newLayout, turf::levels, copies.data());
    barrier.oldLayout = barrier.newLayout;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0,
                         0, nullptr, 0, nullptr, 1, &barrier);
    uploadFrame_ = commands;
}

void TurfTexture::releaseCompletedUpload() noexcept
{
    if (!uploadFrame_)
        return;
    vkDestroyBuffer(device_, staging_, nullptr);
    vkFreeMemory(device_, stagingMemory_, nullptr);
    staging_ = VK_NULL_HANDLE;
    stagingMemory_ = VK_NULL_HANDLE;
    uploadFrame_ = VK_NULL_HANDLE;
}

void TurfTexture::destroy() noexcept
{
    if (!device_)
        return;
    vkDestroyBuffer(device_, staging_, nullptr);
    vkFreeMemory(device_, stagingMemory_, nullptr);
    vkDestroySampler(device_, sampler_, nullptr);
    vkDestroyImageView(device_, view_, nullptr);
    vkDestroyImage(device_, image_, nullptr);
    vkFreeMemory(device_, memory_, nullptr);
    device_ = VK_NULL_HANDLE;
    staging_ = VK_NULL_HANDLE;
    stagingMemory_ = VK_NULL_HANDLE;
    uploadFrame_ = VK_NULL_HANDLE;
    sampler_ = VK_NULL_HANDLE;
    view_ = VK_NULL_HANDLE;
    image_ = VK_NULL_HANDLE;
    memory_ = VK_NULL_HANDLE;
}
} // namespace vt::boardvk
