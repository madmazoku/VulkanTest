// Vulkan bootstrap adapted from Dear ImGui example_sdl3_vulkan (MIT; third_party/imgui/LICENSE.txt).
#include "render/renderer.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_vulkan.h"
#include "render/board_renderer.h"
#include "render/frame_capture.h"
#include "render/scene_pass.h"
#include "render/swapchain_plan.h"
#include "render/vk/graphics_device.h"
#include "render/vk/vulkan_helpers.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <array>
#include <atomic>
#include <cstring>
#include <glm/gtc/color_space.hpp>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
namespace
{
using vt::boardvk::VulkanError;

// CleanupVulkan releases the device objects in the reverse order.
std::atomic<unsigned> g_ValidationErrors{0}; // Counted over the whole session.
std::optional<vt::boardvk::Instance> g_Instance;
std::optional<vt::boardvk::GraphicsDevice> g_Gpu;
vt::boardvk::DescriptorPool g_InterfaceDescriptors;
bool g_CleaningUp = false;

ImGui_ImplVulkanH_Window g_MainWindowData;
vt::SwapchainPlan g_SwapchainPlan;
bool g_SwapChainRebuild = false;
bool g_SwapChainSuboptimal = false;
bool g_SurfaceLost = false;
std::optional<vt::BoardRenderer> g_BoardRenderer; // Lives as long as the device.
std::optional<vt::ScenePass> g_Scene;             // Lives as long as the swapchain.
vt::boardvk::FrameCapture g_FrameCapture;
bool g_CaptureEnabled = false;
std::string g_CapturePath; // The next frame is saved here unless empty.

// ImGui reports here too, including from its shutdown, which must not throw.
void check_vk_result(VkResult err)
{
    if (g_CleaningUp)
        vt::boardvk::logResult(err);
    else
        vt::boardvk::check(err);
}

vt::boardvk::DescriptorPool makeInterfaceDescriptors(VkDevice device)
{
    const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                    IMGUI_IMPL_VULKAN_MINIMUM_IMAGE_SAMPLER_POOL_SIZE};
    VkDescriptorPoolCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    info.maxSets = size.descriptorCount;
    info.poolSizeCount = 1;
    info.pPoolSizes = &size;
    vt::boardvk::DescriptorPool pool;
    check_vk_result(vkCreateDescriptorPool(device, &info, nullptr, pool.receive(device)));
    return pool;
}

void SetupVulkan(SDL_Window* window)
{
    Uint32 count = 0;
    const char* const* extensions = SDL_Vulkan_GetInstanceExtensions(&count);
    if (!extensions)
        throw std::runtime_error(SDL_GetError());
    g_Instance.emplace(std::span(extensions, count), g_ValidationErrors);
    if (!SDL_Vulkan_CreateSurface(window, g_Instance->get(), nullptr, &g_MainWindowData.Surface))
        throw std::runtime_error(SDL_GetError());
    g_Gpu.emplace(g_Instance->get(), g_MainWindowData.Surface);
    g_InterfaceDescriptors = makeInterfaceDescriptors(g_Gpu->device());
}

// Own the swapchain allocations so every VkResult is checked even before ImGui is initialized.
void SetupVulkanWindow(ImGui_ImplVulkanH_Window* wd, const vt::SwapchainPlan& plan)
{
    const auto surface = wd->Surface;
    const auto& caps = plan.capabilities;
    const auto extent = plan.extent;
    uint32_t formatCount = 0;
    check_vk_result(vkGetPhysicalDeviceSurfaceFormatsKHR(g_Gpu->physical(), surface, &formatCount, nullptr));
    ImVector<VkSurfaceFormatKHR> formats;
    formats.resize(formatCount);
    check_vk_result(
        vkGetPhysicalDeviceSurfaceFormatsKHR(g_Gpu->physical(), surface, &formatCount, formats.Data));
    wd->SurfaceFormat = vt::selectSurfaceFormat({formats.Data, formatCount});
    VkCompositeAlphaFlagBitsKHR alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    for (auto candidate : {VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
                           VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR})
        if (caps.supportedCompositeAlpha & candidate)
        {
            alpha = candidate;
            break;
        }
    VkSwapchainCreateInfoKHR swapchain{};
    swapchain.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    swapchain.surface = surface;
    swapchain.minImageCount = plan.minimumImages;
    swapchain.imageFormat = wd->SurfaceFormat.format;
    swapchain.imageColorSpace = wd->SurfaceFormat.colorSpace;
    swapchain.imageExtent = extent;
    swapchain.imageArrayLayers = 1;
    swapchain.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (g_CaptureEnabled)
    {
        if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT))
            throw std::runtime_error("This surface cannot be captured");
        swapchain.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    }
    swapchain.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    swapchain.preTransform = plan.transform;
    swapchain.compositeAlpha = alpha;
    swapchain.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    swapchain.clipped = VK_TRUE;
    check_vk_result(vkCreateSwapchainKHR(g_Gpu->device(), &swapchain, nullptr, &wd->Swapchain));
    wd->Width = static_cast<int>(extent.width);
    wd->Height = static_cast<int>(extent.height);
    check_vk_result(vkGetSwapchainImagesKHR(g_Gpu->device(), wd->Swapchain, &wd->ImageCount, nullptr));
    ImVector<VkImage> images;
    images.resize(wd->ImageCount);
    check_vk_result(vkGetSwapchainImagesKHR(g_Gpu->device(), wd->Swapchain, &wd->ImageCount, images.Data));
    wd->SemaphoreCount = wd->ImageCount + 1;
    wd->Frames.resize(wd->ImageCount);
    std::memset(wd->Frames.Data, 0, wd->Frames.size_in_bytes());
    wd->FrameSemaphores.resize(wd->SemaphoreCount);
    std::memset(wd->FrameSemaphores.Data, 0, wd->FrameSemaphores.size_in_bytes());

    // The output pass composites a full-screen triangle and then draws ImGui.
    VkAttachmentDescription attachment{};
    attachment.format = wd->SurfaceFormat.format;
    attachment.samples = VK_SAMPLE_COUNT_1_BIT;
    attachment.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    attachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    VkAttachmentReference reference{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &reference;
    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    VkRenderPassCreateInfo renderPass{};
    renderPass.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPass.attachmentCount = 1;
    renderPass.pAttachments = &attachment;
    renderPass.subpassCount = 1;
    renderPass.pSubpasses = &subpass;
    renderPass.dependencyCount = 1;
    renderPass.pDependencies = &dependency;
    check_vk_result(vkCreateRenderPass(g_Gpu->device(), &renderPass, nullptr, &wd->RenderPass));
    g_Scene.emplace(g_Gpu->physical(), g_Gpu->device(), extent, wd->RenderPass, wd->SurfaceFormat.format,
                    g_BoardRenderer->visibilityMask().descriptor());
    for (uint32_t i = 0; i < wd->ImageCount; ++i)
    {
        auto& frame = wd->Frames[i];
        frame.Backbuffer = images[i];
        VkImageViewCreateInfo view{};
        view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view.image = images[i];
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = wd->SurfaceFormat.format;
        view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        view.subresourceRange.levelCount = view.subresourceRange.layerCount = 1;
        check_vk_result(vkCreateImageView(g_Gpu->device(), &view, nullptr, &frame.BackbufferView));
        VkFramebufferCreateInfo framebuffer{};
        framebuffer.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        framebuffer.renderPass = wd->RenderPass;
        framebuffer.attachmentCount = 1;
        framebuffer.pAttachments = &frame.BackbufferView;
        framebuffer.width = extent.width;
        framebuffer.height = extent.height;
        framebuffer.layers = 1;
        check_vk_result(vkCreateFramebuffer(g_Gpu->device(), &framebuffer, nullptr, &frame.Framebuffer));
        VkCommandPoolCreateInfo pool{};
        pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pool.queueFamilyIndex = g_Gpu->queueFamily();
        check_vk_result(vkCreateCommandPool(g_Gpu->device(), &pool, nullptr, &frame.CommandPool));
        VkCommandBufferAllocateInfo commands{};
        commands.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        commands.commandPool = frame.CommandPool;
        commands.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        commands.commandBufferCount = 1;
        check_vk_result(vkAllocateCommandBuffers(g_Gpu->device(), &commands, &frame.CommandBuffer));
        VkFenceCreateInfo fence{};
        fence.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fence.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        check_vk_result(vkCreateFence(g_Gpu->device(), &fence, nullptr, &frame.Fence));
    }
    for (auto& semaphores : wd->FrameSemaphores)
    {
        VkSemaphoreCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        check_vk_result(
            vkCreateSemaphore(g_Gpu->device(), &info, nullptr, &semaphores.ImageAcquiredSemaphore));
        check_vk_result(
            vkCreateSemaphore(g_Gpu->device(), &info, nullptr, &semaphores.RenderCompleteSemaphore));
    }
    g_BoardRenderer->createPipelines(g_Gpu->device(), g_Scene->renderPass());
    wd->FrameIndex = wd->SemaphoreIndex = 0;
    SDL_Log("Swapchain ready: request=%dx%d extent=%ux%u images=%u transform=%#x (screen %#x)",
            plan.requestedWidth, plan.requestedHeight, extent.width, extent.height, wd->ImageCount,
            static_cast<unsigned>(plan.transform), static_cast<unsigned>(caps.currentTransform));
}

// Destroy only actually created objects, including a partially initialized swapchain.
void CleanupVulkanWindow(bool destroySurface = true) noexcept
{
    auto& wd = g_MainWindowData;
    if (g_Gpu)
    {
        for (auto& frame : wd.Frames)
        {
            if (frame.Framebuffer)
                vkDestroyFramebuffer(g_Gpu->device(), frame.Framebuffer, nullptr);
            if (frame.BackbufferView)
                vkDestroyImageView(g_Gpu->device(), frame.BackbufferView, nullptr);
            if (frame.Fence)
                vkDestroyFence(g_Gpu->device(), frame.Fence, nullptr);
            if (frame.CommandPool)
                vkDestroyCommandPool(g_Gpu->device(), frame.CommandPool, nullptr);
        }
        for (auto& semaphores : wd.FrameSemaphores)
        {
            if (semaphores.ImageAcquiredSemaphore)
                vkDestroySemaphore(g_Gpu->device(), semaphores.ImageAcquiredSemaphore, nullptr);
            if (semaphores.RenderCompleteSemaphore)
                vkDestroySemaphore(g_Gpu->device(), semaphores.RenderCompleteSemaphore, nullptr);
        }
        if (g_BoardRenderer)
            g_BoardRenderer->destroyPipelines();
        g_Scene.reset();
        if (wd.Pipeline)
            vkDestroyPipeline(g_Gpu->device(), wd.Pipeline, nullptr);
        if (wd.RenderPass)
            vkDestroyRenderPass(g_Gpu->device(), wd.RenderPass, nullptr);
        if (wd.Swapchain)
            vkDestroySwapchainKHR(g_Gpu->device(), wd.Swapchain, nullptr);
    }
    wd.Frames.clear();
    wd.FrameSemaphores.clear();
    wd.Pipeline = VK_NULL_HANDLE;
    wd.RenderPass = VK_NULL_HANDLE;
    wd.Swapchain = VK_NULL_HANDLE;
    wd.FrameIndex = wd.SemaphoreIndex = wd.ImageCount = wd.SemaphoreCount = 0;
    if (destroySurface && g_Instance && wd.Surface)
    {
        vkDestroySurfaceKHR(g_Instance->get(), wd.Surface, nullptr);
        wd.Surface = VK_NULL_HANDLE;
    }
}

void CleanupVulkan() noexcept
{
    g_BoardRenderer.reset();
    g_FrameCapture = {};
    g_InterfaceDescriptors = {};
    g_Gpu.reset();
    g_Instance.reset(); // Last, so that objects leaked by the renderer are still reported.
}

// ImGui emits display-referred vertex colors, including custom HUD tints.
// Its draw lists are consumed once, after acquisition and before the next NewFrame.
void LinearizeUiColors(ImDrawData& data)
{
    static const auto linear = []
    {
        std::array<unsigned, 256> table{};
        for (unsigned i = 0; i < table.size(); ++i)
            table[i] = unsigned(255.f * glm::convertSRGBToLinear(glm::vec3(float(i) / 255.f)).x + .5f);
        return table;
    }();
    for (auto* list : data.CmdLists)
        for (auto& vertex : list->VtxBuffer)
        {
            const auto c = vertex.col;
            vertex.col = (c & IM_COL32_A_MASK) | (linear[(c >> IM_COL32_R_SHIFT) & 255] << IM_COL32_R_SHIFT) |
                         (linear[(c >> IM_COL32_G_SHIFT) & 255] << IM_COL32_G_SHIFT) |
                         (linear[(c >> IM_COL32_B_SHIFT) & 255] << IM_COL32_B_SHIFT);
        }
}

bool FrameRender(ImGui_ImplVulkanH_Window* wd, ImDrawData* draw_data, const vt::LevelDefinition& level,
                 const vt::BoardDrawing& drawing, const vt::WorldFrame& world, vt::BoardView view,
                 const vt::VisibilityFrame& sight, bool capture)
{
    VkSemaphore image_acquired_semaphore = wd->FrameSemaphores[wd->SemaphoreIndex].ImageAcquiredSemaphore;
    VkResult err = vkAcquireNextImageKHR(g_Gpu->device(), wd->Swapchain, UINT64_MAX, image_acquired_semaphore,
                                         VK_NULL_HANDLE, &wd->FrameIndex);
    if (err == VK_NOT_READY || err == VK_TIMEOUT)
        return false;
    if (err == VK_ERROR_SURFACE_LOST_KHR)
    {
        g_SurfaceLost = true;
        g_SwapChainRebuild = true;
        return false;
    }
    g_SwapChainSuboptimal |= err == VK_SUBOPTIMAL_KHR;
    if (err == VK_ERROR_OUT_OF_DATE_KHR)
    {
        g_SwapChainRebuild = true;
        return false;
    }
    if (err != VK_SUBOPTIMAL_KHR)
        check_vk_result(err);

    // Presentation completion is tied to the acquired image, not the CPU frame slot.
    VkSemaphore render_complete_semaphore = wd->FrameSemaphores[wd->FrameIndex].RenderCompleteSemaphore;
    ImGui_ImplVulkanH_Frame* fd = &wd->Frames[wd->FrameIndex];
    {
        err = vkWaitForFences(g_Gpu->device(), 1, &fd->Fence, VK_TRUE,
                              UINT64_MAX); // wait indefinitely instead of periodically checking
        check_vk_result(err);

        err = vkResetFences(g_Gpu->device(), 1, &fd->Fence);
        check_vk_result(err);
    }
    {
        err = vkResetCommandPool(g_Gpu->device(), fd->CommandPool, 0);
        check_vk_result(err);
        VkCommandBufferBeginInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        info.flags |= VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        err = vkBeginCommandBuffer(fd->CommandBuffer, &info);
        check_vk_result(err);
    }
    const VkExtent2D extent{static_cast<uint32_t>(wd->Width), static_cast<uint32_t>(wd->Height)};
    const auto camera = vt::makeBoardCamera(float(extent.width) / extent.height, level, world, view);
    const auto commands = fd->CommandBuffer;
    g_BoardRenderer->prepare(commands, extent, level, world, camera, view, sight);
    g_Scene->begin(commands);
    g_BoardRenderer->draw(commands, extent, level, world, view.skyOnly);
    vkCmdEndRenderPass(commands);
    g_Scene->bloom(commands);

    VkRenderPassBeginInfo output{};
    output.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    output.renderPass = wd->RenderPass;
    output.framebuffer = fd->Framebuffer;
    output.renderArea.extent = extent;
    vkCmdBeginRenderPass(commands, &output, VK_SUBPASS_CONTENTS_INLINE);
    g_Scene->composite(commands, camera, view, drawing.heatSources, world,
                       g_BoardRenderer->visibilityMask().parameters());
    if (!capture)
    {
        if (vt::encodesSrgb(wd->SurfaceFormat.format))
            LinearizeUiColors(*draw_data);
        ImGui_ImplVulkan_RenderDrawData(draw_data, fd->CommandBuffer);
    }

    // Submit command buffer
    vkCmdEndRenderPass(fd->CommandBuffer);
    if (capture)
        g_FrameCapture.record(g_Gpu->physical(), g_Gpu->device(), commands, fd->Backbuffer, extent,
                              wd->SurfaceFormat.format);
    {
        VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSubmitInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        info.waitSemaphoreCount = 1;
        info.pWaitSemaphores = &image_acquired_semaphore;
        info.pWaitDstStageMask = &wait_stage;
        info.commandBufferCount = 1;
        info.pCommandBuffers = &fd->CommandBuffer;
        info.signalSemaphoreCount = 1;
        info.pSignalSemaphores = &render_complete_semaphore;

        err = vkEndCommandBuffer(fd->CommandBuffer);
        check_vk_result(err);
        err = vkQueueSubmit(g_Gpu->queue(), 1, &info, fd->Fence);
        check_vk_result(err);
    }
    return true;
}

bool FramePresent(ImGui_ImplVulkanH_Window* wd)
{
    VkSemaphore render_complete_semaphore = wd->FrameSemaphores[wd->FrameIndex].RenderCompleteSemaphore;
    VkPresentInfoKHR info = {};
    info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    info.waitSemaphoreCount = 1;
    info.pWaitSemaphores = &render_complete_semaphore;
    info.swapchainCount = 1;
    info.pSwapchains = &wd->Swapchain;
    info.pImageIndices = &wd->FrameIndex;
    VkResult err = vkQueuePresentKHR(g_Gpu->queue(), &info);
    if (err == VK_ERROR_SURFACE_LOST_KHR)
    {
        g_SurfaceLost = true;
        g_SwapChainRebuild = true;
        return false;
    }
    g_SwapChainSuboptimal |= err == VK_SUBOPTIMAL_KHR;
    if (err == VK_ERROR_OUT_OF_DATE_KHR)
    {
        g_SwapChainRebuild = true;
        return false;
    }
    if (err != VK_SUBOPTIMAL_KHR)
        check_vk_result(err);
    wd->SemaphoreIndex =
        (wd->SemaphoreIndex + 1) % wd->SemaphoreCount; // Now we can use the next set of semaphores
    return true;
}

void SaveCapturedFrame(const ImGui_ImplVulkanH_Window& wd, const std::string& path)
{
    check_vk_result(
        vkWaitForFences(g_Gpu->device(), 1, &wd.Frames[wd.FrameIndex].Fence, VK_TRUE, UINT64_MAX));
    g_FrameCapture.save(path.c_str());
}

void InitVulkanBackend()
{
    ImGui_ImplVulkan_InitInfo info{};
    info.ApiVersion = VK_API_VERSION_1_0;
    info.Instance = g_Instance->get();
    info.PhysicalDevice = g_Gpu->physical();
    info.Device = g_Gpu->device();
    info.QueueFamily = g_Gpu->queueFamily();
    info.Queue = g_Gpu->queue();
    info.DescriptorPool = g_InterfaceDescriptors;
    info.RenderPass = g_MainWindowData.RenderPass;
    info.MinImageCount = g_SwapchainPlan.minimumImages;
    info.ImageCount = g_MainWindowData.ImageCount;
    info.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    info.CheckVkResultFn = check_vk_result;
    if (!ImGui_ImplVulkan_Init(&info))
        throw std::runtime_error("ImGui Vulkan init failed");
    SDL_Log("ImGui Vulkan backend ready: images=%u", info.ImageCount);
}

} // namespace
namespace vt
{
bool initRenderer(SDL_Window* window)
{
    if (g_MainWindowData.Surface || ImGui::GetCurrentContext())
        throw std::runtime_error("Renderer is already initialized");
    try
    {
        g_SwapChainRebuild = false;
        g_SurfaceLost = false;
        if (g_Gpu)
        {
            // A replaced Android surface normally still belongs to the same GPU.
            VkSurfaceKHR surface = VK_NULL_HANDLE;
            if (!SDL_Vulkan_CreateSurface(window, g_Instance->get(), nullptr, &surface))
                return false;
            g_MainWindowData.Surface = surface;
            if (!g_Gpu->presentsTo(surface))
                shutdownRenderer(); // Re-select a compatible GPU and queue.
        }
        if (!g_Gpu)
        {
            SetupVulkan(window);
            g_BoardRenderer.emplace(g_Gpu->physical(), g_Gpu->device());
        }
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::StyleColorsDark();
        if (!ImGui_ImplSDL3_InitForVulkan(window))
            throw std::runtime_error("ImGui SDL init failed");
        SDL_Log("Vulkan ready: %s", g_Gpu->name().c_str());
        return true;
    }
    catch (const VulkanError& error)
    {
        const bool retry = swapchainResult(error.result) == SwapchainResult::SurfaceLost ||
                           swapchainResult(error.result) == SwapchainResult::Retry;
        if (retry && g_Gpu && !ImGui::GetCurrentContext())
        {
            suspendRenderer();
            SDL_SetError("%s", error.what());
            return false;
        }
        shutdownRenderer();
        if (retry)
        {
            SDL_SetError("%s", error.what());
            return false;
        }
        throw;
    }
    catch (...)
    {
        shutdownRenderer();
        throw;
    }
}
bool beginRendererFrame(SDL_Window* window, uint32_t minimumImages)
{
    int width, height;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    if (width <= 0 || height <= 0 || (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED))
        return false;
    bool rebuild = g_SwapChainRebuild || !g_MainWindowData.Swapchain ||
                   !g_SwapchainPlan.matchesRequest(width, height, minimumImages);
    SwapchainPlan plan;
    if (rebuild || g_SwapChainSuboptimal)
    {
        // Preflight while the old swapchain/backend are still intact.
        VkSurfaceCapabilitiesKHR caps{};
        const auto result =
            vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g_Gpu->physical(), g_MainWindowData.Surface, &caps);
        const auto state = swapchainResult(result);
        if (state == SwapchainResult::SurfaceLost)
        {
            g_SurfaceLost = true;
            return false;
        }
        if (state == SwapchainResult::Retry)
            return false;
        check_vk_result(result);
        plan = planSwapchain(caps, width, height, minimumImages);
        if (!plan.drawable())
            return false;
        // A swapchain rotated by the system stays suboptimal. Keep it until its output changes.
        rebuild |= !plan.rotatedBySystem() || !plan.sameOutput(g_SwapchainPlan);
        g_SwapChainSuboptimal = false;
    }
    if (rebuild)
    {
        check_vk_result(vkDeviceWaitIdle(g_Gpu->device()));
        if (ImGui::GetIO().BackendRendererUserData)
            ImGui_ImplVulkan_Shutdown();
        CleanupVulkanWindow(false);
        try
        {
            SetupVulkanWindow(&g_MainWindowData, plan);
            g_SwapchainPlan = plan;
            InitVulkanBackend();
            g_SwapChainRebuild = false;
        }
        catch (const VulkanError& error)
        {
            const auto recovery = swapchainResult(error.result);
            if (recovery != SwapchainResult::SurfaceLost && recovery != SwapchainResult::Retry)
                throw;
            // The surface may disappear after preflight, including inside vkCreateSwapchainKHR.
            if (ImGui::GetIO().BackendRendererUserData)
                ImGui_ImplVulkan_Shutdown();
            CleanupVulkanWindow(false);
            g_SurfaceLost = recovery == SwapchainResult::SurfaceLost;
            g_SwapChainRebuild = true;
            return false;
        }
    }
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    return true;
}
bool renderFrame(const LevelDefinition& level, const BoardDrawing& drawing, const WorldFrame& world,
                 BoardView view, const VisibilityFrame& sight)
{
    const std::string capturePath = std::exchange(g_CapturePath, {});
    const bool capture = !capturePath.empty();
    ImGui::Render();
    auto* drawData = ImGui::GetDrawData();
    if (drawData->DisplaySize.x <= 0 || drawData->DisplaySize.y <= 0)
        return false;
    // The Vulkan extent may be clamped/rotated relative to the SDL framebuffer.
    drawData->FramebufferScale = {g_MainWindowData.Width / drawData->DisplaySize.x,
                                  g_MainWindowData.Height / drawData->DisplaySize.y};
    g_BoardRenderer->setMesh(g_Gpu->physical(), g_Gpu->device(), drawing);
    if (!FrameRender(&g_MainWindowData, drawData, level, drawing, world, view, sight, capture))
        return false;
    if (capture)
        SaveCapturedFrame(g_MainWindowData, capturePath);
    return FramePresent(&g_MainWindowData);
}
void enableFrameCapture()
{
    g_CaptureEnabled = true;
}
void captureNextFrame(std::string path)
{
    if (!g_CaptureEnabled)
        throw std::logic_error("Frame capture is not enabled");
    g_CapturePath = std::move(path);
}
void suspendRenderer() noexcept
{
    g_CleaningUp = true;
    if (g_Gpu)
        check_vk_result(vkDeviceWaitIdle(g_Gpu->device())); // Log device loss; cleanup must continue.
    if (ImGui::GetCurrentContext())
    {
        if (ImGui::GetIO().BackendRendererUserData)
            ImGui_ImplVulkan_Shutdown();
        if (ImGui::GetIO().BackendPlatformUserData)
            ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
    }
    CleanupVulkanWindow();
    g_SwapChainRebuild = g_SwapChainSuboptimal = g_SurfaceLost = false;
    g_SwapchainPlan = {};
    g_CleaningUp = false;
}
void shutdownRenderer() noexcept
{
    suspendRenderer();
    CleanupVulkan();
}
unsigned validationErrors()
{
    return g_ValidationErrors.load(std::memory_order_relaxed);
}
bool rendererSurfaceLost()
{
    return g_SurfaceLost;
}
bool validationEnabled()
{
    return g_Instance && g_Instance->validated();
}
} // namespace vt
