#pragma once

#include "render/vk/color_target.h"
#include "render/vk/graphics_device.h"
#include "render/vk/pipeline.h"

namespace vt
{
// The galaxy in RGB and tileable cloud noise in A. Drawn once for the whole device lifetime.
class SkyTexture
{
  public:
    SkyTexture(const boardvk::GraphicsDevice& gpu, boardvk::PipelineBuilder& pipelines);

    // Draws the texture on the first call.
    void record(VkCommandBuffer commands);
    VkDescriptorImageInfo descriptor() const
    {
        return target_.descriptor();
    }

  private:
    boardvk::ColorTarget target_;
    boardvk::PipelineLayout layout_;
    boardvk::Pipeline pipeline_;
    bool ready_ = false;
};
} // namespace vt
