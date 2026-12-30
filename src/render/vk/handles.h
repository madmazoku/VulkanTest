#pragma once

#include <vulkan/vulkan.h>

namespace vt::boardvk
{
// Owns one object created from a device. The device must outlive it, and submitted commands
// that use the object must have completed before it is released.
template <typename Handle, auto Destroy> class DeviceHandle
{
  public:
    DeviceHandle() = default;
    DeviceHandle(DeviceHandle&& other) noexcept : device_(other.device_), handle_(other.handle_)
    {
        other.handle_ = Handle{};
    }
    DeviceHandle& operator=(DeviceHandle&& other) noexcept
    {
        if (this != &other)
        {
            release();
            device_ = other.device_;
            handle_ = other.handle_;
            other.handle_ = Handle{};
        }
        return *this;
    }
    ~DeviceHandle()
    {
        release();
    }

    // Releases the current object and returns the address where vkCreate* stores the new one.
    Handle* receive(VkDevice device) noexcept
    {
        release();
        device_ = device;
        return &handle_;
    }
    // Vulkan structures often take the address of a handle.
    const Handle& get() const noexcept
    {
        return handle_;
    }
    operator Handle() const noexcept
    {
        return handle_;
    }
    VkDevice device() const noexcept
    {
        return device_;
    }

  private:
    void release() noexcept
    {
        if (handle_)
            Destroy(device_, handle_, nullptr);
        handle_ = Handle{};
    }

    VkDevice device_ = VK_NULL_HANDLE;
    Handle handle_{};
};

using SwapchainHandle = DeviceHandle<VkSwapchainKHR, vkDestroySwapchainKHR>;
using CommandPool = DeviceHandle<VkCommandPool, vkDestroyCommandPool>;
using Fence = DeviceHandle<VkFence, vkDestroyFence>;
using Semaphore = DeviceHandle<VkSemaphore, vkDestroySemaphore>;
using DeviceMemory = DeviceHandle<VkDeviceMemory, vkFreeMemory>;
using BufferHandle = DeviceHandle<VkBuffer, vkDestroyBuffer>;
using ImageHandle = DeviceHandle<VkImage, vkDestroyImage>;
using ImageView = DeviceHandle<VkImageView, vkDestroyImageView>;
using Sampler = DeviceHandle<VkSampler, vkDestroySampler>;
using RenderPass = DeviceHandle<VkRenderPass, vkDestroyRenderPass>;
using Framebuffer = DeviceHandle<VkFramebuffer, vkDestroyFramebuffer>;
using DescriptorSetLayout = DeviceHandle<VkDescriptorSetLayout, vkDestroyDescriptorSetLayout>;
using DescriptorPool = DeviceHandle<VkDescriptorPool, vkDestroyDescriptorPool>;
using QueryPool = DeviceHandle<VkQueryPool, vkDestroyQueryPool>;
using ShaderModule = DeviceHandle<VkShaderModule, vkDestroyShaderModule>;
using PipelineLayout = DeviceHandle<VkPipelineLayout, vkDestroyPipelineLayout>;
using PipelineCache = DeviceHandle<VkPipelineCache, vkDestroyPipelineCache>;
using Pipeline = DeviceHandle<VkPipeline, vkDestroyPipeline>;
} // namespace vt::boardvk
