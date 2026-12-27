// Vulkan bootstrap adapted from Dear ImGui example_sdl3_vulkan (MIT; third_party/imgui/LICENSE.txt).
#include "render/swapchain.h"
#include "render/vk/resources.h"
#include "render/vk/vulkan_helpers.h"
#include <SDL3/SDL_log.h>
#include <cstdint>
#include <stdexcept>

namespace vt
{
namespace
{
using namespace boardvk;

VkSurfaceFormatKHR surfaceFormat(VkPhysicalDevice physical, VkSurfaceKHR surface)
{
    std::uint32_t count = 0;
    check(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &count, nullptr));
    std::vector<VkSurfaceFormatKHR> formats(count);
    check(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &count, formats.data()));
    return selectSurfaceFormat(formats);
}

VkCompositeAlphaFlagBitsKHR compositeAlpha(const VkSurfaceCapabilitiesKHR& capabilities)
{
    for (const auto candidate :
         {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
          VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR})
        if (capabilities.supportedCompositeAlpha & candidate)
            return candidate;
    return VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
}

Semaphore makeSemaphore(VkDevice device)
{
    VkSemaphoreCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    Semaphore semaphore;
    check(vkCreateSemaphore(device, &info, nullptr, semaphore.receive(device)));
    return semaphore;
}
} // namespace

Swapchain::Swapchain(const GraphicsDevice& gpu, VkSurfaceKHR surface, const SwapchainPlan& plan,
                     bool copyable)
    : device_(gpu.device()), queue_(gpu.queue()), extent_(plan.extent),
      format_(surfaceFormat(gpu.physical(), surface))
{
    createSwapchain(surface, plan, copyable);
    createOutputPass();

    std::uint32_t count = 0;
    check(vkGetSwapchainImagesKHR(device_, swapchain_, &count, nullptr));
    std::vector<VkImage> images(count);
    check(vkGetSwapchainImagesKHR(device_, swapchain_, &count, images.data()));
    for (const auto image : images)
        frames_.push_back(createFrame(image, gpu.queueFamily()));
    for (std::size_t i = 0; i <= images.size(); ++i)
        acquired_.push_back(makeSemaphore(device_));

    SDL_Log("Swapchain ready: request=%dx%d extent=%ux%u images=%u transform=%#x (screen %#x)",
            plan.requestedWidth, plan.requestedHeight, extent_.width, extent_.height, count,
            static_cast<unsigned>(plan.transform), static_cast<unsigned>(plan.capabilities.currentTransform));
}

void Swapchain::createSwapchain(VkSurfaceKHR surface, const SwapchainPlan& plan, bool copyable)
{
    VkSwapchainCreateInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    info.surface = surface;
    info.minImageCount = plan.minimumImages;
    info.imageFormat = format_.format;
    info.imageColorSpace = format_.colorSpace;
    info.imageExtent = extent_;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (copyable)
    {
        if (!(plan.capabilities.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT))
            throw std::runtime_error("This surface cannot be captured");
        info.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    }
    info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.preTransform = plan.transform;
    info.compositeAlpha = compositeAlpha(plan.capabilities);
    info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    info.clipped = VK_TRUE;
    check(vkCreateSwapchainKHR(device_, &info, nullptr, swapchain_.receive(device_)));
}

// The output pass composites a full-screen triangle and then draws ImGui.
void Swapchain::createOutputPass()
{
    VkAttachmentDescription attachment{};
    attachment.format = format_.format;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    const VkAttachmentReference reference{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &reference;
    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = 1;
    info.pAttachments = &attachment;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = 1;
    info.pDependencies = &dependency;
    check(vkCreateRenderPass(device_, &info, nullptr, outputPass_.receive(device_)));
}

Swapchain::Frame Swapchain::createFrame(VkImage image, std::uint32_t queueFamily) const
{
    Frame frame;
    frame.image = image;
    VkImageViewCreateInfo view{};
    view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view.image = image;
    view.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view.format = format_.format;
    view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    check(vkCreateImageView(device_, &view, nullptr, frame.view.receive(device_)));
    const VkImageView views[] = {frame.view};
    frame.framebuffer = makeFramebuffer(device_, outputPass_, views, extent_);

    VkCommandPoolCreateInfo pool{};
    pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool.queueFamilyIndex = queueFamily;
    check(vkCreateCommandPool(device_, &pool, nullptr, frame.pool.receive(device_)));
    VkCommandBufferAllocateInfo commands{};
    commands.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    commands.commandPool = frame.pool;
    commands.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    commands.commandBufferCount = 1;
    check(vkAllocateCommandBuffers(device_, &commands, &frame.commands));

    VkFenceCreateInfo fence{};
    fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    check(vkCreateFence(device_, &fence, nullptr, frame.completed.receive(device_)));
    frame.rendered = makeSemaphore(device_);
    return frame;
}

VkResult Swapchain::acquire()
{
    return vkAcquireNextImageKHR(device_, swapchain_, UINT64_MAX, acquired_[nextAcquired_], VK_NULL_HANDLE,
                                 &frame_);
}

VkCommandBuffer Swapchain::beginCommands()
{
    const auto& frame = frames_[frame_];
    waitForFrame();
    check(vkResetFences(device_, 1, &frame.completed.get()));
    check(vkResetCommandPool(device_, frame.pool, 0));
    VkCommandBufferBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    check(vkBeginCommandBuffer(frame.commands, &info));
    return frame.commands;
}

boardvk::ScopedRenderPass Swapchain::beginOutput(VkCommandBuffer commands) const
{
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = outputPass_;
    info.framebuffer = frames_[frame_].framebuffer;
    info.renderArea.extent = extent_;
    return boardvk::ScopedRenderPass(commands, info);
}

void Swapchain::submit()
{
    const auto& frame = frames_[frame_];
    check(vkEndCommandBuffer(frame.commands));
    constexpr VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    info.waitSemaphoreCount = 1;
    info.pWaitSemaphores = &acquired_[nextAcquired_].get();
    info.pWaitDstStageMask = &waitStage;
    info.commandBufferCount = 1;
    info.pCommandBuffers = &frame.commands;
    info.signalSemaphoreCount = 1;
    info.pSignalSemaphores = &frame.rendered.get();
    check(vkQueueSubmit(queue_, 1, &info, frame.completed));
}

void Swapchain::waitForFrame() const
{
    check(vkWaitForFences(device_, 1, &frames_[frame_].completed.get(), VK_TRUE, UINT64_MAX));
}

VkResult Swapchain::present()
{
    VkPresentInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    info.waitSemaphoreCount = 1;
    info.pWaitSemaphores = &frames_[frame_].rendered.get();
    info.swapchainCount = 1;
    info.pSwapchains = &swapchain_.get();
    info.pImageIndices = &frame_;
    const auto result = vkQueuePresentKHR(queue_, &info);
    if (result >= 0)
        nextAcquired_ = (nextAcquired_ + 1) % acquired_.size();
    return result;
}
} // namespace vt
