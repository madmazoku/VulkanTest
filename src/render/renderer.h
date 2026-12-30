#pragma once

#include "render/board_renderer.h"
#include "render/frame_capture.h"
#include "render/gpu_times.h"
#include "render/interface_renderer.h"
#include "render/scene_pass.h"
#include "render/swapchain.h"
#include "render/vk/gpu_timer.h"
#include "render/vk/graphics_device.h"
#include "render/vk/pipeline.h"
#include "render/vk/pipeline_cache.h"
#include <atomic>
#include <cstdint>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct SDL_Window;

namespace vt
{
enum class FrameResult
{
    Presented,
    RetryAfterRebuild,
    Unavailable
};

// How many of the board pipelines are compiled.
struct ShaderProgress
{
    unsigned built = 0, total = 1;
};

// Draws the board and the interface into a window. The interface is available at once, the board only after
// a worker thread has compiled its shaders. Owns the GPU device, which survives the loss
// of the window surface together with the explored area.
class Renderer
{
  public:
    Renderer() = default;
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    // False means a transient surface loss; retry while continuing to process window events.
    // SDL_GetError() then holds the reason.
    [[nodiscard]] bool start(SDL_Window* window);
    // Opens an interface frame. False means that nothing can be drawn now.
    [[nodiscard]] bool beginFrame(SDL_Window* window, std::uint32_t minimumImages = 2);
    // Whether the open frame can show the board. Once true, it stays true until shutdown().
    bool boardReady() const
    {
        return passes_ != nullptr;
    }
    ShaderProgress shaderProgress() const;
    // Finishes the frame without the board. The interface must cover the whole window.
    FrameResult drawInterface();
    // Finishes the frame. Needs boardReady(). Reports whether the frame was presented, requires a surface
    // rebuild, or is unavailable.
    FrameResult drawFrame(const FrameScene& frame);

    // Keep compiled shaders in this file between launches. Call before start().
    void setPipelineCachePath(std::string path);
    // Allow captureNextFrame(). Call before start(): the swapchain must support copying.
    void enableFrameCapture();
    // Save the next drawn frame as a BMP without the interface.
    void captureNextFrame(std::string path);

    // Measure the GPU time of the next drawn frame. The number comes back with the result.
    void timeNextFrame(std::uint32_t number);
    // The measurements completed since the last call. They lag a few frames behind.
    std::vector<GpuTimes> takeGpuTimes();

    // Release the window surface on pause while keeping the device.
    void suspend() noexcept;
    // Release everything. Harmless when nothing was started.
    void shutdown() noexcept;

    bool surfaceLost() const
    {
        return surfaceLost_;
    }
    // Whether the validation layer is active now.
    bool validated() const
    {
        return instance_ && instance_->validated();
    }
    // Counted over the whole session. Includes objects leaked at shutdown().
    unsigned validationErrors() const
    {
        return validationErrors_.load(std::memory_order_relaxed);
    }

  private:
    bool attachSurface(SDL_Window* window);
    bool createDevice(SDL_Window* window);
    void startPasses();
    void adoptPasses();
    void saveLateShaders();
    void connectOutput();
    void createSwapchain(const SwapchainPlan& plan);
    void releaseSwapchain() noexcept;
    FrameResult surfaceResult(VkResult result);
    void beginTiming(VkCommandBuffer commands, std::uint32_t frame);
    void record(VkCommandBuffer commands, const FrameScene& frame, ImDrawData* interfaceData);

    std::atomic<unsigned> validationErrors_{0};
    std::optional<boardvk::Instance> instance_;

    // Until the device is lost or replaced.
    std::optional<boardvk::GraphicsDevice> gpu_;
    boardvk::DescriptorPool interfaceDescriptors_;
    boardvk::FrameCapture capture_;
    std::optional<boardvk::PipelineCacheFile> pipelineCache_;
    std::optional<boardvk::PipelineBuilder> pipelines_;
    struct Passes
    {
        Passes(const boardvk::GraphicsDevice& gpu, boardvk::PipelineBuilder& pipelines, VkFormat outputFormat)
            : scene(gpu, pipelines, outputFormat), board(gpu, pipelines, scene.renderPass())
        {
        }
        ScenePass scene;
        BoardRenderer board;
    };
    std::unique_ptr<Passes> passes_; // Empty while the worker builds them.
    std::future<std::unique_ptr<Passes>> pendingPasses_;
    std::optional<std::uint64_t> saveShadersAt_; // Ticks. Empty when nothing is left to save.

    // Until the window surface is lost.
    std::optional<boardvk::Surface> surface_;
    std::optional<InterfaceContext> interface_;

    // Until the window size changes.
    SwapchainPlan plan_;
    std::optional<Swapchain> swapchain_;
    std::optional<InterfaceRenderer> interfaceRenderer_;
    std::optional<boardvk::GpuTimer> timer_; // Created by the first timed frame.

    bool rebuild_ = false;
    bool suboptimal_ = false;
    bool surfaceLost_ = false;
    std::string pipelineCachePath_; // Empty keeps compiled shaders in memory only.
    bool captureEnabled_ = false;
    std::optional<std::uint32_t> timedFrame_; // The next frame is measured unless empty.
    std::vector<GpuTimes> gpuTimes_;
    std::string capturePath_; // The next frame is saved here unless empty.
};
} // namespace vt
