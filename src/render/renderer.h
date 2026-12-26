#pragma once

#include "render/board_renderer.h"
#include "render/frame_capture.h"
#include "render/interface_renderer.h"
#include "render/scene_pass.h"
#include "render/swapchain.h"
#include "render/vk/graphics_device.h"
#include <atomic>
#include <cstdint>
#include <optional>
#include <string>

struct SDL_Window;

namespace vt
{
// Draws the board and the interface into a window. Owns the GPU device, which survives the loss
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
    // True when the swapchain accepted the present request, including VK_SUBOPTIMAL_KHR.
    bool drawFrame(const LevelDefinition& level, const BoardDrawing& drawing, const WorldFrame& world,
                   const BoardView& view, const VisibilityFrame& sight);

    // Allow captureNextFrame(). Call before start(): the swapchain must support copying.
    void enableFrameCapture();
    // Save the next drawn frame as a BMP without the interface.
    void captureNextFrame(std::string path);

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
    void createDevice(SDL_Window* window);
    void createSwapchain(const SwapchainPlan& plan);
    void releaseSwapchain() noexcept;
    bool surfaceUsable(VkResult result);
    void record(VkCommandBuffer commands, const LevelDefinition& level, const BoardDrawing& drawing,
                const WorldFrame& world, const BoardView& view, const VisibilityFrame& sight, bool capture);

    std::atomic<unsigned> validationErrors_{0};
    std::optional<boardvk::Instance> instance_;

    // Until the device is lost or replaced.
    std::optional<boardvk::GraphicsDevice> gpu_;
    boardvk::DescriptorPool interfaceDescriptors_;
    boardvk::FrameCapture capture_;
    std::optional<BoardRenderer> board_;

    // Until the window surface is lost.
    std::optional<boardvk::Surface> surface_;
    std::optional<InterfaceContext> interface_;

    // Until the window size changes.
    SwapchainPlan plan_;
    std::optional<Swapchain> swapchain_;
    std::optional<ScenePass> scene_;
    std::optional<InterfaceRenderer> interfaceRenderer_;

    bool rebuild_ = false;
    bool suboptimal_ = false;
    bool surfaceLost_ = false;
    bool captureEnabled_ = false;
    std::string capturePath_; // The next frame is saved here unless empty.
};
} // namespace vt
