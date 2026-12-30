#include "render/renderer.h"
#include "imgui.h"
#include "render/vk/vulkan_helpers.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <chrono>
#include <exception>
#include <span>
#include <stdexcept>
#include <utility>

namespace vt
{
using boardvk::check;
using boardvk::VulkanError;

namespace
{
// Shown as the goal of the startup progress. startPasses() checks it.
constexpr unsigned boardPipelines = 20;

double millisecondsSince(Uint64 started)
{
    return double(SDL_GetTicksNS() - started) / 1.e6;
}
} // namespace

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
        if (!gpu_ && !createDevice(window))
        {
            const std::string reason = SDL_GetError();
            shutdown();
            SDL_SetError("%s", reason.c_str());
            return false;
        }
        if (!passes_ && !pendingPasses_.valid())
            startPasses();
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

bool Renderer::createDevice(SDL_Window* window)
{
    Uint32 count = 0;
    const char* const* extensions = SDL_Vulkan_GetInstanceExtensions(&count);
    if (!extensions)
        throw std::runtime_error(SDL_GetError());
    instance_.emplace(std::span(extensions, count), validationErrors_);
    if (!attachSurface(window))
        return false;
    gpu_.emplace(instance_->get(), surface_->get());
    interfaceDescriptors_ = InterfaceRenderer::makeDescriptors(gpu_->device());
    return true;
}

// Compiling takes seconds on a phone without a driver cache. The worker only creates device objects and never
// touches the queue, so frames of the interface go on meanwhile.
void Renderer::startPasses()
{
    const auto outputFormat = Swapchain::formatFor(*gpu_, surface_->get());
    pipelineCache_.emplace(gpu_->physical(), gpu_->device(), pipelineCachePath_);
    pipelines_.emplace(gpu_->device(), pipelineCache_->get());
    pendingPasses_ = std::async(
        std::launch::async,
        [&gpu = *gpu_, &pipelines = *pipelines_, &cache = *pipelineCache_, outputFormat]
        {
            const auto started = SDL_GetTicksNS();
            auto passes = std::make_unique<Passes>(gpu, pipelines, outputFormat);
            if (pipelines.built() != boardPipelines)
                throw std::logic_error("Update the number of board pipelines");
            SDL_Log("Board passes ready: %u pipelines, %.1f ms", boardPipelines, millisecondsSince(started));
            cache.save();
            return passes;
        });
}

// Rethrows the error of a failed build.
void Renderer::adoptPasses()
{
    if (!pendingPasses_.valid() ||
        pendingPasses_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
    passes_ = pendingPasses_.get();
    saveShadersAt_ = SDL_GetTicksNS() + SDL_NS_PER_SECOND;
    if (swapchain_)
        connectOutput();
}

// The Xclipse driver adds a compiled shader to the cache some time after returning the pipeline, so the
// worker misses the last ones. Without this the phone compiles the floor again at every launch.
void Renderer::saveLateShaders()
{
    if (!saveShadersAt_ || SDL_GetTicksNS() < *saveShadersAt_)
        return;
    saveShadersAt_.reset();
    pipelineCache_->save();
}

ShaderProgress Renderer::shaderProgress() const
{
    return {pipelines_ ? pipelines_->built() : 0, boardPipelines};
}

bool Renderer::beginFrame(SDL_Window* window, std::uint32_t minimumImages)
{
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    if (width <= 0 || height <= 0 || (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED))
        return false;
    adoptPasses();
    saveLateShaders();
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
        if (!rebuild && plan.improves(plan_))
        {
            plan.repeatsOutput = plan.sameOutput(plan_);
            rebuild = true;
        }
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
    if (passes_)
        connectOutput();
    plan_ = plan;
    interfaceRenderer_.emplace(instance_->get(), *gpu_, interfaceDescriptors_, pipelineCache_->get(),
                               *swapchain_, plan.minimumImages);
}

// Gives the scene images of the window size.
void Renderer::connectOutput()
{
    const auto started = SDL_GetTicksNS();
    passes_->scene.setOutput(*gpu_, *pipelines_, swapchain_->extent(), swapchain_->format(),
                             passes_->board.visibilityMask().descriptor());
    SDL_Log("Frame images ready: %.1f ms", millisecondsSince(started));
}

// The device must be idle.
void Renderer::releaseSwapchain() noexcept
{
    interfaceRenderer_.reset();
    timer_.reset();
    if (passes_)
    {
        passes_->board.releaseCompletedUploads();
        passes_->scene.releaseOutput();
    }
    swapchain_.reset();
}

// Notes what the next beginFrame() has to repair and reports the operation outcome.
FrameResult Renderer::surfaceResult(VkResult result)
{
    if (result == VK_NOT_READY || result == VK_TIMEOUT)
        return FrameResult::Unavailable;
    if (result == VK_ERROR_SURFACE_LOST_KHR || result == VK_ERROR_OUT_OF_DATE_KHR)
    {
        surfaceLost_ |= result == VK_ERROR_SURFACE_LOST_KHR;
        rebuild_ = true;
        return FrameResult::RetryAfterRebuild;
    }
    if (result == VK_SUBOPTIMAL_KHR)
        suboptimal_ = true;
    else
        check(result);
    return FrameResult::Presented;
}

FrameResult Renderer::drawInterface()
{
    ImDrawData* interfaceData = interfaceRenderer_->endFrame(swapchain_->extent());
    if (!interfaceData)
        return FrameResult::Unavailable;
    const auto acquired = surfaceResult(swapchain_->acquire());
    if (acquired != FrameResult::Presented)
        return acquired;
    const auto commands = swapchain_->beginCommands();
    {
        const auto pass = swapchain_->beginOutput(commands);
        interfaceRenderer_->draw(commands, *interfaceData);
    }
    swapchain_->submit();
    return surfaceResult(swapchain_->present());
}

FrameResult Renderer::drawFrame(const FrameScene& frame)
{
    const bool capture = !capturePath_.empty();
    ImDrawData* interfaceData = interfaceRenderer_->endFrame(swapchain_->extent());
    if (!interfaceData)
        return FrameResult::Unavailable;
    passes_->board.setMesh(*gpu_, frame.drawing);
    const auto acquired = surfaceResult(swapchain_->acquire());
    if (acquired != FrameResult::Presented)
        return acquired;
    const std::string capturePath = std::exchange(capturePath_, {});
    record(swapchain_->beginCommands(), frame, capture ? nullptr : interfaceData);
    swapchain_->submit();
    if (capture)
    {
        swapchain_->waitForFrame();
        std::exception_ptr saveError;
        try
        {
            capture_.save(capturePath.c_str());
        }
        catch (...)
        {
            saveError = std::current_exception();
        }
        const auto result = surfaceResult(swapchain_->present());
        if (saveError)
            std::rethrow_exception(saveError);
        return result;
    }
    return surfaceResult(swapchain_->present());
}

void Renderer::record(VkCommandBuffer commands, const FrameScene& frame, ImDrawData* interfaceData)
{
    const auto extent = swapchain_->extent();
    const auto camera =
        makeBoardCamera(float(extent.width) / extent.height, *frame.drawing.mesh, frame.world, frame.view);
    const auto timed = std::exchange(timedFrame_, {});
    const auto endStep = [&]
    {
        if (timed)
            timer_->endStep(commands);
    };
    if (timed)
        beginTiming(commands, *timed);
    passes_->board.prepare(commands, extent, frame, camera);
    endStep();
    {
        const auto pass = passes_->scene.begin(commands);
        passes_->board.draw(commands, frame);
    }
    endStep();
    passes_->scene.bloom(commands);
    endStep();

    {
        const auto pass = swapchain_->beginOutput(commands);
        passes_->scene.composite(commands, frame, camera, passes_->board.visibilityMask().mapping());
        if (interfaceData)
            interfaceRenderer_->draw(commands, *interfaceData);
    }
    endStep();
    if (!interfaceData)
        capture_.record(*gpu_, commands, swapchain_->image(), extent, swapchain_->format());
}

void Renderer::beginTiming(VkCommandBuffer commands, std::uint32_t frame)
{
    if (!timer_)
        timer_.emplace(*gpu_, swapchain_->imageCount());
    if (const auto done = timer_->begin(commands, swapchain_->imageIndex(), frame))
    {
        const auto& [prepare, scene, bloom, output] = done->milliseconds;
        gpuTimes_.push_back({done->frame, prepare, scene, bloom, output});
    }
}

void Renderer::timeNextFrame(std::uint32_t number)
{
    timedFrame_ = number;
}

std::vector<GpuTimes> Renderer::takeGpuTimes()
{
    return std::exchange(gpuTimes_, {});
}

void Renderer::setPipelineCachePath(std::string path)
{
    pipelineCachePath_ = std::move(path);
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
    if (pendingPasses_.valid())
    {
        pipelines_->cancel();
        pendingPasses_.wait();
        pendingPasses_ = {};
    }
    passes_.reset();
    pipelines_.reset();
    saveShadersAt_.reset();
    pipelineCache_.reset();
    capture_ = {};
    interfaceDescriptors_ = {};
    gpu_.reset();
    instance_.reset(); // Last, so that leaked objects are still reported.
}
} // namespace vt
