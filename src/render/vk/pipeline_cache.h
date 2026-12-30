#pragma once

#include "render/vk/handles.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace vt::boardvk
{
// Compiled shaders are only good for the same GPU, driver and shader code.
struct PipelineCacheKey
{
    std::uint32_t vendor = 0, device = 0, driver = 0;
    std::array<std::uint8_t, VK_UUID_SIZE> uuid{};
    std::uint64_t shaders = 0;
};

PipelineCacheKey pipelineCacheKey(VkPhysicalDevice physical);

// Drivers may crash on damaged data, so the file starts with the key, the size and a checksum.
std::vector<std::byte> sealPipelineCache(const PipelineCacheKey& key, std::span<const std::byte> data);
// The sealed data, or nothing if the file is damaged or has another key.
std::span<const std::byte> openPipelineCache(const PipelineCacheKey& key, std::span<const std::byte> file);

// A pipeline cache that survives a restart of the game. Without a path it lives in memory only.
// Trouble with the file is logged and costs nothing but time.
class PipelineCacheFile
{
  public:
    PipelineCacheFile(VkPhysicalDevice physical, VkDevice device, std::string path);
    VkPipelineCache get() const
    {
        return cache_;
    }
    // Writes the file if there is something new.
    void save() const;

  private:
    std::string path_;
    PipelineCacheKey key_;
    PipelineCache cache_;
    std::size_t savedSize_ = 0;
};
} // namespace vt::boardvk
