#include "render/frame_capture.h"
#include "render/vk/vulkan_helpers.h"
#include <SDL3/SDL.h>
#include <stdexcept>
#include <string>

namespace vt::boardvk
{
namespace
{
constexpr VkDeviceSize bytesPerPixel = 4;

SDL_PixelFormat pixelFormat(VkFormat format)
{
    switch (format)
    {
    case VK_FORMAT_B8G8R8A8_UNORM:
    case VK_FORMAT_B8G8R8A8_SRGB:
        return SDL_PIXELFORMAT_XRGB8888;
    case VK_FORMAT_R8G8B8A8_UNORM:
    case VK_FORMAT_R8G8B8A8_SRGB:
    case VK_FORMAT_A8B8G8R8_SRGB_PACK32:
        return SDL_PIXELFORMAT_XBGR8888;
    default:
        throw std::runtime_error("Frame capture needs an 8-bit surface format");
    }
}

VkImageMemoryBarrier imageBarrier(VkImage image, VkImageLayout from, VkImageLayout to)
{
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = from;
    barrier.newLayout = to;
    barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    return barrier;
}
} // namespace

void FrameCapture::record(VkPhysicalDevice physical, VkDevice device, VkCommandBuffer commands, VkImage image,
                          VkExtent2D extent, VkFormat format)
{
    const VkDeviceSize bytes = bytesPerPixel * extent.width * extent.height;
    if (bytes > capacity_)
    {
        // The renderer waits for every capture, so the old buffer is no longer in use.
        destroy(device);
        createBuffer(physical, device, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, pixels_,
                     memory_);
        capacity_ = bytes;
    }
    extent_ = extent;
    format_ = format;

    auto toSource =
        imageBarrier(image, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    toSource.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    toSource.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    // All commands also covers the layout transition at the end of the output pass.
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
                         nullptr, 0, nullptr, 1, &toSource);

    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {extent.width, extent.height, 1};
    vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, pixels_, 1, &copy);

    auto toPresent =
        imageBarrier(image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    toPresent.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0,
                         nullptr, 0, nullptr, 1, &toPresent);

    VkMemoryBarrier toHost{};
    toHost.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    toHost.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &toHost,
                         0, nullptr, 0, nullptr);
}

void FrameCapture::save(VkDevice device, const char* path) const
{
    const auto format = pixelFormat(format_);
    void* mapped = nullptr;
    check(vkMapMemory(device, memory_, 0, VK_WHOLE_SIZE, 0, &mapped));
    auto* surface = SDL_CreateSurfaceFrom(static_cast<int>(extent_.width), static_cast<int>(extent_.height),
                                          format, mapped, static_cast<int>(bytesPerPixel * extent_.width));
    const bool saved = surface && SDL_SaveBMP(surface, path);
    SDL_DestroySurface(surface);
    vkUnmapMemory(device, memory_);
    if (!saved)
        throw std::runtime_error(std::string("Frame capture failed: ") + SDL_GetError());
}

void FrameCapture::destroy(VkDevice device) noexcept
{
    vkDestroyBuffer(device, pixels_, nullptr);
    vkFreeMemory(device, memory_, nullptr);
    pixels_ = VK_NULL_HANDLE;
    memory_ = VK_NULL_HANDLE;
    capacity_ = 0;
}
} // namespace vt::boardvk
