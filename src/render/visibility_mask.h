#pragma once

#include "render/vk/color_target.h"
#include "view/visibility.h"
#include <glm/vec4.hpp>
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
    glm::vec4 parameters() const
    {
        return parameters_;
    }

  private:
    void createPipelines(VkDevice device);

    boardvk::ColorTarget target_;
    boardvk::PipelineLayout layout_;
    boardvk::Pipeline pipeline_;
    boardvk::Pipeline agePipeline_;
    boardvk::Buffer vertices_;
    glm::vec4 parameters_{0}; // Inverse XY extent, wall half-width, distance limit.
    glm::vec2 lastOrigin_{0};
    FogClock lastClock_;
    bool initialized_ = false;
    bool ready_ = false;
};
} // namespace vt
