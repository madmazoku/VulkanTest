#include "render/renderer.h"
#include "imgui.h"
#include "render/vk/vulkan_helpers.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <span>
#include <stdexcept>
#include <utility>

namespace vt
{
using boardvk::check;
using boardvk::VulkanError;

Renderer::~Renderer()
{
    shutdown();
}

bool Renderer::start(SDL_Window* window)
{
    if (surface_ || interface_)
        throw std::runtime_error("Renderer is already initialized");
    try
    {
        rebuild_ = false;
        surfaceLost_ = false;
        if (gpu_)
        {
            // A replaced Android surface normally still belongs to the same GPU.
            if (!attachSurface(window))
                return false;
            if (!gpu_->presentsTo(surface_->get()))
                shutdown(); // Re-select a compatible GPU and queue.
        }
        if (!gpu_)
            createDevice(window);
        interface_.emplace(window);
        SDL_Log("Vulkan ready: %s", gpu_->name().c_str());
        return true;
    }
    catch (const VulkanError& error)
    {
        const auto state = swapchainResult(error.result);
        const bool retry = state == SwapchainResult::SurfaceLost || state == SwapchainResult::Retry;
        if (retry && gpu_ && !interface_)
            suspend();
        else
            shutdown();
        if (!retry)
            throw;
        SDL_SetError("%s", error.what());
        return false;
    }
    catch (...)
    {
        shutdown();
        throw;
    }
}

bool Renderer::attachSurface(SDL_Window* window)
{
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (!SDL_Vulkan_CreateSurface(window, instance_->get(), nullptr, &surface))
        return false;
    surface_.emplace(instance_->get(), surface);
    return true;
}

void Renderer::createDevice(SDL_Window* window)
{
    Uint32 count = 0;
    const char* const* extensions = SDL_Vulkan_GetInstanceExtensions(&count);
    if (!extensions)
        throw std::runtime_error(SDL_GetError());
    instance_.emplace(std::span(extensions, count), validationErrors_);
    if (!attachSurface(window))
        throw std::runtime_error(SDL_GetError());
    gpu_.emplace(instance_->get(), surface_->get());
    interfaceDescriptors_ = InterfaceRenderer::makeDescriptors(gpu_->device());
    board_.emplace(gpu_->physical(), gpu_->device());
}

bool Renderer::beginFrame(SDL_Window* window, std::uint32_t minimumImages)
{
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    if (width <= 0 || height <= 0 || (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED))
        return false;
    bool rebuild = rebuild_ || !swapchain_ || !plan_.matchesRequest(width, height, minimumImages);
    SwapchainPlan plan;
    if (rebuild || suboptimal_)
    {
        // Preflight while the old swapchain is still intact.
        VkSurfaceCapabilitiesKHR capabilities{};
        const auto result =
            vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu_->physical(), surface_->get(), &capabilities);
        const auto state = swapchainResult(result);
        if (state == SwapchainResult::SurfaceLost)
        {
            surfaceLost_ = true;
            return false;
        }
        if (state == SwapchainResult::Retry)
            return false;
        check(result);
        plan = planSwapchain(capabilities, width, height, minimumImages);
        if (!plan.drawable())
            return false;
        // A swapchain rotated by the system stays suboptimal. Keep it until its output changes.
        rebuild |= !plan.rotatedBySystem() || !plan.sameOutput(plan_);
        suboptimal_ = false;
    }
    if (rebuild)
    {
        check(vkDeviceWaitIdle(gpu_->device()));
        releaseSwapchain();
        try
        {
            createSwapchain(plan);
            rebuild_ = false;
        }
        catch (const VulkanError& error)
        {
            const auto state = swapchainResult(error.result);
            if (state != SwapchainResult::SurfaceLost && state != SwapchainResult::Retry)
                throw;
            // The surface may disappear after preflight, including inside vkCreateSwapchainKHR.
            releaseSwapchain();
            surfaceLost_ = state == SwapchainResult::SurfaceLost;
            rebuild_ = true;
            return false;
        }
    }
    interfaceRenderer_->newFrame();
    return true;
}

void Renderer::createSwapchain(const SwapchainPlan& plan)
{
    swapchain_.emplace(*gpu_, surface_->get(), plan, captureEnabled_);
    scene_.emplace(gpu_->physical(), gpu_->device(), swapchain_->extent(), swapchain_->outputPass(),
                   swapchain_->format(), board_->visibilityMask().descriptor());
    board_->createPipelines(gpu_->device(), scene_->renderPass());
    plan_ = plan;
    interfaceRenderer_.emplace(instance_->get(), *gpu_, interfaceDescriptors_, *swapchain_,
                               plan.minimumImages);
}

// The device must be idle.
void Renderer::releaseSwapchain() noexcept
{
    interfaceRenderer_.reset();
    if (board_)
        board_->destroyPipelines();
    scene_.reset();
    swapchain_.reset();
}

// Notes what the next beginFrame() has to repair. False means that the frame is lost.
bool Renderer::surfaceUsable(VkResult result)
{
    if (result == VK_NOT_READY || result == VK_TIMEOUT)
        return false;
    if (result == VK_ERROR_SURFACE_LOST_KHR || result == VK_ERROR_OUT_OF_DATE_KHR)
    {
        surfaceLost_ |= result == VK_ERROR_SURFACE_LOST_KHR;
        rebuild_ = true;
        return false;
    }
    if (result == VK_SUBOPTIMAL_KHR)
        suboptimal_ = true;
    else
        check(result);
    return true;
}

bool Renderer::drawFrame(const LevelDefinition& level, const BoardDrawing& drawing, const WorldFrame& world,
                         const BoardView& view, const VisibilityFrame& sight)
{
    const std::string capturePath = std::exchange(capturePath_, {});
    const bool capture = !capturePath.empty();
    ImGui::Render();
    auto& interfaceData = *ImGui::GetDrawData();
    if (interfaceData.DisplaySize.x <= 0 || interfaceData.DisplaySize.y <= 0)
        return false;
    // The Vulkan extent may be clamped/rotated relative to the SDL framebuffer.
    const auto extent = swapchain_->extent();
    interfaceData.FramebufferScale = {float(extent.width) / interfaceData.DisplaySize.x,
                                      float(extent.height) / interfaceData.DisplaySize.y};
    board_->setMesh(gpu_->physical(), gpu_->device(), drawing);
    if (!surfaceUsable(swapchain_->acquire()))
        return false;
    record(swapchain_->beginCommands(), level, drawing, world, view, sight, capture);
    swapchain_->submit();
    if (capture)
    {
        swapchain_->waitForFrame();
        capture_.save(capturePath.c_str());
    }
    return surfaceUsable(swapchain_->present());
}

void Renderer::record(VkCommandBuffer commands, const LevelDefinition& level, const BoardDrawing& drawing,
                      const WorldFrame& world, const BoardView& view, const VisibilityFrame& sight,
                      bool capture)
{
    const auto extent = swapchain_->extent();
    const auto camera = makeBoardCamera(float(extent.width) / extent.height, level, world, view);
    board_->prepare(commands, extent, level, world, camera, view, sight);
    scene_->begin(commands);
    board_->draw(commands, extent, level, world, view.skyOnly);
    vkCmdEndRenderPass(commands);
    scene_->bloom(commands);

    swapchain_->beginOutput(commands);
    scene_->composite(commands, camera, view, drawing.heatSources, world,
                      board_->visibilityMask().parameters());
    if (!capture)
        interfaceRenderer_->draw(commands, *ImGui::GetDrawData());
    vkCmdEndRenderPass(commands);
    if (capture)
        capture_.record(gpu_->physical(), gpu_->device(), commands, swapchain_->image(), extent,
                        swapchain_->format());
}

void Renderer::enableFrameCapture()
{
    captureEnabled_ = true;
}

void Renderer::captureNextFrame(std::string path)
{
    if (!captureEnabled_)
        throw std::logic_error("Frame capture is not enabled");
    capturePath_ = std::move(path);
}

void Renderer::suspend() noexcept
{
    if (gpu_)
        boardvk::logResult(vkDeviceWaitIdle(gpu_->device())); // Cleanup continues even on a lost device.
    releaseSwapchain();
    interface_.reset();
    surface_.reset();
    plan_ = {};
    rebuild_ = suboptimal_ = surfaceLost_ = false;
}

void Renderer::shutdown() noexcept
{
    suspend();
    board_.reset();
    capture_ = {};
    interfaceDescriptors_ = {};
    gpu_.reset();
    instance_.reset(); // Last, so that leaked objects are still reported.
}
} // namespace vt
