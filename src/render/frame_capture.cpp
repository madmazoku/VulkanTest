#include "render/frame_capture.h"
#include "render/vk/barriers.h"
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
} // namespace

void FrameCapture::record(const GraphicsDevice& gpu, VkCommandBuffer commands, VkImage image,
                          VkExtent2D extent, VkFormat format)
{
    const VkDeviceSize bytes = bytesPerPixel * extent.width * extent.height;
    if (bytes > pixels_.size())
    {
        // The renderer waits for every capture, so the old buffer is no longer in use.
        pixels_ = {};
        pixels_ = Buffer(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    extent_ = extent;
    format_ = format;

    // All commands also covers the layout transition at the end of the output pass.
    imageBarrier(
        commands, image,
        {VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
         VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT},
        {VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT});

    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {extent.width, extent.height, 1};
    vkCmdCopyImageToBuffer(commands, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, pixels_, 1, &copy);

    imageBarrier(
        commands, image,
        {VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT},
        {VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0});
    memoryBarrier(commands, {VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT},
                  {VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_HOST_READ_BIT});
}

void FrameCapture::save(const char* path) const
{
    const auto format = pixelFormat(format_);
    const auto mapped = pixels_.map();
    auto* surface =
        SDL_CreateSurfaceFrom(static_cast<int>(extent_.width), static_cast<int>(extent_.height), format,
                              mapped.data(), static_cast<int>(bytesPerPixel * extent_.width));
    const bool saved = surface && SDL_SaveBMP(surface, path);
    SDL_DestroySurface(surface);
    if (!saved)
        throw std::runtime_error(std::string("Frame capture failed: ") + SDL_GetError());
}
} // namespace vt::boardvk
