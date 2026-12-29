#pragma once

#include <vulkan/vulkan.h>

namespace vt::boardvk
{
// The commands on one side of a barrier and what they do with memory.
struct Access
{
    VkPipelineStageFlags stages;
    VkAccessFlags access;
};

inline void memoryBarrier(VkCommandBuffer commands, Access before, Access after)
{
    VkMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.srcAccessMask = before.access;
    barrier.dstAccessMask = after.access;
    vkCmdPipelineBarrier(commands, before.stages, after.stages, 0, 1, &barrier, 0, nullptr, 0, nullptr);
}

struct ImageAccess
{
    VkImageLayout layout;
    VkPipelineStageFlags stages;
    VkAccessFlags access;
};

// Also moves the image from one layout to the other.
inline void imageBarrier(VkCommandBuffer commands, VkImage image, ImageAccess before, ImageAccess after,
                         VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1})
{
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = before.access;
    barrier.dstAccessMask = after.access;
    barrier.oldLayout = before.layout;
    barrier.newLayout = after.layout;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = range;
    vkCmdPipelineBarrier(commands, before.stages, after.stages, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}
} // namespace vt::boardvk
