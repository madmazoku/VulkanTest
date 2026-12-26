#pragma once

#include "render/vk/color_target.h"
#include "view/visual_geometry.h"

namespace vt
{
// Camera-independent wall coverage and nearby floor elevation. Rebuilt only for a new level mesh.
class ContactMap
{
  public:
    void init(VkPhysicalDevice physical, VkDevice device);
    void destroy(VkDevice device) noexcept;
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
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkDescriptorSet sets_[2]{};
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline project_ = VK_NULL_HANDLE;
    VkPipeline blur_ = VK_NULL_HANDLE;
    glm::vec2 parameters_{0}; // Inverse span (UV per board unit) and wall height (board units).
    bool ready_ = false;
};
} // namespace vt
