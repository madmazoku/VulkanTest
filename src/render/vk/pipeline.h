#pragma once

#include "render/vk/handles.h"
#include <atomic>
#include <cstdint>
#include <optional>
#include <span>

namespace vt::boardvk
{
inline constexpr VkColorComponentFlags rgbChannels =
    VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
inline constexpr VkColorComponentFlags allChannels = rgbChannels | VK_COLOR_COMPONENT_A_BIT;

// The new color replaces the old one.
VkPipelineColorBlendAttachmentState replaceColor(VkColorComponentFlags channels = allChannels);
// Combines the unscaled new and old colors, for example by addition.
VkPipelineColorBlendAttachmentState combineColor(VkBlendOp operation,
                                                 VkColorComponentFlags channels = allChannels);

struct DepthTest
{
    VkCompareOp compare = VK_COMPARE_OP_LESS;
    bool write = true;
};

struct DepthBias
{
    float constant = 0;
    float slope = 0;
};

// Triangle lists in the first subpass, one sample per pixel. The defaults suit a triangle that covers
// the target. Viewport and scissor are always dynamic, see ScopedRenderPass.
struct PipelineDesc
{
    const char* name = ""; // For the log.
    std::span<const std::uint32_t> vertexShader;
    std::span<const std::uint32_t> fragmentShader{}; // Empty when the pass writes only depth.
    const VkSpecializationInfo* fragmentConstants = nullptr;
    // Empty when the vertex shader needs only the vertex index.
    std::span<const VkVertexInputBindingDescription> vertexBuffers{};
    std::span<const VkVertexInputAttributeDescription> vertexAttributes{};
    VkCullModeFlags cull = VK_CULL_MODE_NONE; // Front faces are counter-clockwise on the screen.
    std::optional<DepthTest> depth{};
    std::optional<DepthBias> depthBias{};
    VkPipelineColorBlendAttachmentState blend = replaceColor();
};

// Compiles the shaders of one device and measures it. Drivers may spend seconds on one pipeline, so the
// work can run on a worker thread while another thread follows the count or cancels the rest.
class PipelineBuilder
{
  public:
    // The cache must outlive the builder.
    PipelineBuilder(VkDevice device, VkPipelineCache cache) : device_(device), cache_(cache) {}

    // Throws std::runtime_error after cancel().
    Pipeline make(VkRenderPass pass, VkPipelineLayout layout, const PipelineDesc& desc);
    unsigned built() const
    {
        return built_.load(std::memory_order_relaxed);
    }
    // The pipeline being compiled is still finished: Vulkan cannot interrupt it.
    void cancel()
    {
        cancelled_.store(true, std::memory_order_relaxed);
    }

  private:
    VkDevice device_;
    VkPipelineCache cache_;
    std::atomic<unsigned> built_{0};
    std::atomic<bool> cancelled_{false};
};
} // namespace vt::boardvk
