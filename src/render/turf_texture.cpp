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

TurfTexture::TurfTexture(VkPhysicalDevice physical, VkDevice device)
    : staging_(physical, device, sizeof(turf::pixels), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)
{
    auto image = imageInfo({turf::side, turf::side}, VK_FORMAT_R8G8B8A8_UNORM,
                           VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    image.mipLevels = turf::levels;
    image.arrayLayers = turf::layers;
    image_ = Image(physical, device, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_VIEW_TYPE_2D_ARRAY);

    auto sampler = samplerInfo(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT);
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler.maxLod = float(turf::levels - 1);
    sampler_ = makeSampler(device, sampler);

    std::memcpy(staging_.map().data(), turf::pixels, sizeof(turf::pixels));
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
    staging_ = {};
    uploadFrame_ = VK_NULL_HANDLE;
}
} // namespace vt::boardvk
