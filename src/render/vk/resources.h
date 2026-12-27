#pragma once

#include "render/vk/handles.h"
#include <cstddef>
#include <span>
#include <utility>

namespace vt::boardvk
{
// Host-visible memory mapped until the end of the scope.
class MappedMemory
{
  public:
    MappedMemory(VkDevice device, VkDeviceMemory memory);
    ~MappedMemory();
    MappedMemory(const MappedMemory&) = delete;
    MappedMemory& operator=(const MappedMemory&) = delete;

    std::byte* data() const
    {
        return data_;
    }

  private:
    VkDevice device_;
    VkDeviceMemory memory_;
    std::byte* data_ = nullptr;
};

// A buffer with its own memory.
class Buffer
{
  public:
    Buffer() = default;
    Buffer(VkPhysicalDevice physical, VkDevice device, VkDeviceSize bytes, VkBufferUsageFlags usage,
           VkMemoryPropertyFlags properties);
    Buffer(Buffer&& other) noexcept
        : memory_(std::move(other.memory_)), buffer_(std::move(other.buffer_)),
          size_(std::exchange(other.size_, 0))
    {
    }
    Buffer& operator=(Buffer&& other) noexcept
    {
        if (this != &other)
        {
            Buffer moved(std::move(other));
            std::swap(memory_, moved.memory_);
            std::swap(buffer_, moved.buffer_);
            std::swap(size_, moved.size_);
        }
        return *this;
    }

    // Requires host-visible memory.
    MappedMemory map() const;
    const VkBuffer& get() const
    {
        return buffer_.get();
    }
    operator VkBuffer() const
    {
        return buffer_;
    }
    VkDeviceSize size() const
    {
        return size_;
    }

  private:
    DeviceMemory memory_;
    BufferHandle buffer_;
    VkDeviceSize size_ = 0;
};

// A device-local image with its own memory and a view of all its levels and layers.
class Image
{
  public:
    Image() = default;
    Image(VkPhysicalDevice physical, VkDevice device, const VkImageCreateInfo& info,
          VkImageAspectFlags aspect, VkImageViewType viewType = VK_IMAGE_VIEW_TYPE_2D);
    Image(Image&&) noexcept = default;
    Image& operator=(Image&& other) noexcept
    {
        if (this != &other)
        {
            Image moved(std::move(other));
            std::swap(memory_, moved.memory_);
            std::swap(image_, moved.image_);
            std::swap(view_, moved.view_);
        }
        return *this;
    }

    VkImageView view() const
    {
        return view_;
    }
    operator VkImage() const
    {
        return image_;
    }

  private:
    DeviceMemory memory_;
    ImageHandle image_;
    ImageView view_;
};

// One level, one layer, one sample.
VkImageCreateInfo imageInfo(VkExtent2D extent, VkFormat format, VkImageUsageFlags usage);
// The same filter and addressing in all directions, without mip levels.
VkSamplerCreateInfo samplerInfo(VkFilter filter, VkSamplerAddressMode address);
Sampler makeSampler(VkDevice device, const VkSamplerCreateInfo& info);
Framebuffer makeFramebuffer(VkDevice device, VkRenderPass pass, std::span<const VkImageView> attachments,
                            VkExtent2D extent);
// Pass VK_NULL_HANDLE when the shaders read no descriptors.
PipelineLayout makePipelineLayout(VkDevice device, VkDescriptorSetLayout descriptors,
                                  std::span<const VkPushConstantRange> constants);
} // namespace vt::boardvk
