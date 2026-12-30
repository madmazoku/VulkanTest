#pragma once

#include "render/swapchain_plan.h"
#include "render/vk/graphics_device.h"
#include "render/vk/handles.h"
#include "render/vk/render_pass.h"
#include <cstddef>
#include <vector>

namespace vt
{
// The window images, the pass that draws into them and the commands of each frame.
// Call per frame, in order: acquire(), beginCommands(), beginOutput(), submit(), present().
class Swapchain
{
  public:
    // Copyable images are needed only for frame capture.
    Swapchain(const boardvk::GraphicsDevice& gpu, VkSurfaceKHR surface, const SwapchainPlan& plan,
              bool copyable);

    // The format of every swapchain for this surface.
    static VkFormat formatFor(const boardvk::GraphicsDevice& gpu, VkSurfaceKHR surface);
    // Compatible with outputPass() of a swapchain in this format.
    static boardvk::RenderPass makeOutputPass(VkDevice device, VkFormat format);

    VkExtent2D extent() const
    {
        return extent_;
    }
    VkFormat format() const
    {
        return format_.format;
    }
    VkRenderPass outputPass() const
    {
        return outputPass_;
    }
    std::uint32_t imageCount() const
    {
        return static_cast<std::uint32_t>(frames_.size());
    }
    // The number of the image acquired last.
    std::uint32_t imageIndex() const
    {
        return frame_;
    }
    // The image acquired last.
    VkImage image() const
    {
        return frames_[frame_].image;
    }

    // Results of acquire() and present() also report a lost or outdated surface. Check them before going on.
    [[nodiscard]] VkResult acquire();
    // Waits until the previous use of the acquired image has completed.
    VkCommandBuffer beginCommands();
    [[nodiscard]] boardvk::ScopedRenderPass beginOutput(VkCommandBuffer commands) const;
    void submit();
    void waitForFrame() const;
    [[nodiscard]] VkResult present();

  private:
    struct Frame
    {
        VkImage image = VK_NULL_HANDLE; // Owned by the swapchain.
        boardvk::ImageView view;
        boardvk::Framebuffer framebuffer;
        boardvk::CommandPool pool;
        VkCommandBuffer commands = VK_NULL_HANDLE;
        boardvk::Fence completed;
        boardvk::Semaphore rendered; // Presentation waits for the image, not for a CPU frame slot.
    };

    void createSwapchain(VkSurfaceKHR surface, const SwapchainPlan& plan, bool copyable);
    Frame createFrame(VkImage image, std::uint32_t queueFamily) const;

    VkDevice device_;
    VkQueue queue_;
    VkExtent2D extent_;
    VkSurfaceFormatKHR format_;
    boardvk::SwapchainHandle swapchain_;
    boardvk::RenderPass outputPass_;
    std::vector<Frame> frames_;
    std::vector<boardvk::Semaphore> acquired_; // One more than images: the next image is not known yet.
    std::uint32_t frame_ = 0;
    std::size_t nextAcquired_ = 0;
};
} // namespace vt
