#pragma once

#include "render/vk/color_target.h"
#include "render/vk/graphics_device.h"
#include "render/vk/pipeline.h"
#include "shared/shader_interface.h"
#include "view/visibility.h"
#include <span>
#include <vulkan/vulkan.h>

namespace vt
{
// One board-space texture. R stores current distance and G stores logarithmic age.
class VisibilityMask
{
  public:
    VisibilityMask(const boardvk::GraphicsDevice& gpu, boardvk::PipelineBuilder& pipelines);
    // Only called when the previous level is no longer in flight.
    void setMesh(const boardvk::GraphicsDevice& gpu, const BoardMesh& mesh);
    void record(VkCommandBuffer commands, const VisibilityFrame& sight);
    VkDescriptorImageInfo descriptor() const
    {
        return target_.descriptor();
    }
    const gpu::SightMapping& mapping() const
    {
        return mapping_;
    }

  private:
    void createPipelines(VkDevice device, boardvk::PipelineBuilder& pipelines);
    void uploadPolygon(VkCommandBuffer commands, std::span<const glm::vec2> polygon, VkDeviceSize offset);
    // Inside the pass of the target:
    void forgetAll(VkCommandBuffer commands) const;
    void age(VkCommandBuffer commands, unsigned steps) const;
    void reveal(VkCommandBuffer commands, const VisibilityFrame& sight) const;

    boardvk::ColorTarget target_;
    boardvk::PipelineLayout layout_;
    boardvk::Pipeline pipeline_;
    boardvk::Pipeline agePipeline_;
    boardvk::Buffer vertices_; // The view and, in the second half, the view through the stones.
    gpu::SightMapping mapping_{};
    glm::vec2 lastOrigin_{0};
    FogClock lastClock_;
    bool initialized_ = false;
    bool ready_ = false;
};
} // namespace vt
