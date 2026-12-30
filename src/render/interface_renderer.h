#pragma once

#include "render/swapchain.h"
#include <cstdint>
#include <vulkan/vulkan.h>

struct ImDrawData;
struct SDL_Window;

namespace vt
{
// The ImGui context with its SDL input. Lives as long as the window surface.
class InterfaceContext
{
  public:
    explicit InterfaceContext(SDL_Window* window);
    ~InterfaceContext();
    InterfaceContext(const InterfaceContext&) = delete;
    InterfaceContext& operator=(const InterfaceContext&) = delete;
};

// Draws the interface into the output pass. Needs an InterfaceContext and lives as long as the swapchain.
class InterfaceRenderer
{
  public:
    InterfaceRenderer(VkInstance instance, const boardvk::GraphicsDevice& gpu, VkDescriptorPool descriptors,
                      VkPipelineCache cache, const Swapchain& swapchain, std::uint32_t minimumImages);
    ~InterfaceRenderer();
    InterfaceRenderer(const InterfaceRenderer&) = delete;
    InterfaceRenderer& operator=(const InterfaceRenderer&) = delete;

    static boardvk::DescriptorPool makeDescriptors(VkDevice device);
    // Starts an interface frame, including its window input.
    void newFrame();
    // Finishes the interface frame and matches FramebufferScale to the swapchain extent.
    // Returns nullptr if the display has no positive size yet.
    ImDrawData* endFrame(VkExtent2D extent) const;
    // Changes the vertex colors when the output needs linear ones, so draw the data only once.
    void draw(VkCommandBuffer commands, ImDrawData& data) const;

  private:
    static void checkResult(VkResult result);
    void close() noexcept;

    bool linearOutput_;
    bool closing_ = false;
};
} // namespace vt
