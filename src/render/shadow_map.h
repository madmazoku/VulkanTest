#pragma once

#include "render/vk/graphics_device.h"
#include "render/vk/pipeline.h"
#include "render/vk/render_pass.h"
#include "render/vk/resources.h"
#include "view/board_vertex.h"
#include <glm/mat4x4.hpp>

namespace vt
{
// Depth of the casters seen from the light, sampled with hardware depth comparison.
// Call per frame: begin(), cast() for each bound caster, then end the render pass.
class ShadowMap
{
  public:
    ShadowMap(const boardvk::GraphicsDevice& gpu, boardvk::PipelineBuilder& pipelines);

    [[nodiscard]] boardvk::ScopedRenderPass begin(VkCommandBuffer commands) const;
    void cast(VkCommandBuffer commands, BoardDrawRange range, const glm::mat4& modelToLight) const;
    VkDescriptorImageInfo descriptor() const
    {
        return {sampler_, image_.view(), VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    }
    // Whether the GPU filters the comparisons.
    bool linear() const
    {
        return linear_;
    }

  private:
    void createPass(VkDevice device, VkFormat format);
    void createPipeline(VkDevice device, boardvk::PipelineBuilder& pipelines);

    boardvk::Image image_;
    boardvk::Sampler sampler_;
    boardvk::RenderPass pass_;
    boardvk::Framebuffer framebuffer_;
    boardvk::PipelineLayout layout_;
    boardvk::Pipeline pipeline_;
    bool linear_ = false;
};
} // namespace vt
