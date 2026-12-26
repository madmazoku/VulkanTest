#pragma once

#include "render/vk/color_target.h"
#include "view/visual_geometry.h"

namespace vt
{
// Camera-independent wall coverage and nearby floor elevation. Rebuilt only for a new level mesh.
class ContactMap
{
  public:
    ContactMap(VkPhysicalDevice physical, VkDevice device);
    void setMesh(const BoardMesh& mesh);
    void record(VkCommandBuffer commands, VkBuffer vertices, VkDeviceSize offset,
                std::span<const BoardDrawRange> ranges);

    VkDescriptorImageInfo descriptor() const
    {
        return images_[2].descriptor();
    }
    VkDescriptorImageInfo geometry() const
    {
        return images_[0].descriptor();
    }
    glm::vec2 parameters() const
    {
        return parameters_;
    }

  private:
    boardvk::ColorTarget images_[3]; // Raw height and wall footprint, horizontal blur, final blur.
    boardvk::DescriptorSetLayout setLayout_;
    boardvk::DescriptorPool pool_;
    VkDescriptorSet sets_[2]{};
    boardvk::PipelineLayout layout_;
    boardvk::Pipeline project_;
    boardvk::Pipeline blur_;
    glm::vec2 parameters_{0}; // Inverse span (UV per board unit) and wall height (board units).
    bool ready_ = false;
};
} // namespace vt
