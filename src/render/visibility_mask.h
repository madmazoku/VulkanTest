#pragma once

#include "render/vk/color_target.h"
#include "shared/shader_interface.h"
#include "view/visibility.h"
#include <vulkan/vulkan.h>

namespace vt
{
// One board-space texture. R stores current distance and G stores logarithmic age.
class VisibilityMask
{
  public:
    VisibilityMask(VkPhysicalDevice physical, VkDevice device);
    // Only called when the previous level is no longer in flight.
    void setMesh(VkPhysicalDevice physical, VkDevice device, const BoardMesh& mesh);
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
    void createPipelines(VkDevice device);

    boardvk::ColorTarget target_;
    boardvk::PipelineLayout layout_;
    boardvk::Pipeline pipeline_;
    boardvk::Pipeline agePipeline_;
    boardvk::Buffer vertices_;
    gpu::SightMapping mapping_{};
    glm::vec2 lastOrigin_{0};
    FogClock lastClock_;
    bool initialized_ = false;
    bool ready_ = false;
};
} // namespace vt
