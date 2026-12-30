#pragma once

#include "render/level_buffer.h"
#include "render/vk/color_target.h"
#include "render/vk/pipeline.h"

namespace vt
{
// Camera-independent wall coverage and nearby floor elevation. Rebuilt only for a new level mesh.
class ContactMap
{
  public:
    ContactMap(const boardvk::GraphicsDevice& gpu, boardvk::PipelineBuilder& pipelines);
    void setMesh(const BoardMesh& mesh);
    void record(VkCommandBuffer commands, const LevelBuffer& level);

    VkDescriptorImageInfo descriptor() const
    {
        return images_[2].descriptor();
    }
    VkDescriptorImageInfo geometry() const
    {
        return images_[0].descriptor();
    }
    // Texture coordinates per metre.
    float scale() const
    {
        return scale_;
    }

  private:
    boardvk::ColorTarget images_[3]; // Raw height and wall footprint, horizontal blur, final blur.
    boardvk::DescriptorSetLayout setLayout_;
    boardvk::DescriptorPool pool_;
    VkDescriptorSet sets_[2]{};
    boardvk::PipelineLayout layout_;
    boardvk::Pipeline project_;
    boardvk::Pipeline blur_;
    float scale_ = 0;
    float wallHeight_ = 0;
    bool ready_ = false;
};
} // namespace vt
