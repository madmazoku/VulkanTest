#pragma once

#include "render/vk/resources.h"

namespace vt::boardvk
{
// Data on its way to device-local memory. The next frame copies it, and the data is freed when the
// commands of that frame are recorded again: by then the frame has completed.
class StagedUpload
{
  public:
    StagedUpload() = default; // Nothing to upload.
    StagedUpload(VkPhysicalDevice physical, VkDevice device, VkDeviceSize bytes)
        : data_(physical, device, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)
    {
    }

    MappedMemory map() const
    {
        return data_.map();
    }
    VkBuffer source() const
    {
        return data_;
    }

    // Call in every frame. True when these commands have to record the copy.
    bool startCopy(VkCommandBuffer commands)
    {
        if (!data_)
            return false;
        if (copyCommands_)
        {
            if (commands == copyCommands_)
                releaseCompleted();
            return false;
        }
        copyCommands_ = commands;
        return true;
    }
    // Call before the commands are destroyed, once they have completed. Keeps data not copied yet.
    void releaseCompleted() noexcept
    {
        if (!copyCommands_)
            return;
        data_ = {};
        copyCommands_ = VK_NULL_HANDLE;
    }

  private:
    Buffer data_;
    VkCommandBuffer copyCommands_ = VK_NULL_HANDLE;
};
} // namespace vt::boardvk
