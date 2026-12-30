#include "render/vk/pipeline_cache.h"
#include "board_shaders.h"
#include "render/vk/vulkan_helpers.h"
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_log.h>
#include <SDL3/SDL_stdinc.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <type_traits>
#include <utility>

namespace vt::boardvk
{
namespace
{
constexpr std::size_t headerSize = sizeof(std::uint32_t) * 4 + VK_UUID_SIZE + sizeof(std::uint64_t) * 3;

// Writes into a fixed header buffer so GCC 14 does not warn on vector growth in -O3 builds.
struct HeaderWriter
{
    std::array<std::byte, headerSize> bytes{};
    std::size_t offset = 0;

    template <typename Value> void write(const Value& value)
    {
        static_assert(std::has_unique_object_representations_v<Value>);
        std::memcpy(bytes.data() + offset, &value, sizeof(value));
        offset += sizeof(value);
    }
};

// FNV-1a
std::uint64_t checksum(std::span<const std::byte> data)
{
    std::uint64_t hash = 0xcbf29ce484222325u;
    for (const auto byte : data)
        hash = (hash ^ std::to_integer<std::uint64_t>(byte)) * 0x100000001b3u;
    return hash;
}

std::array<std::byte, headerSize> seal(const PipelineCacheKey& key, std::span<const std::byte> data)
{
    constexpr std::uint32_t format = 0x31435056; // "VPC1"
    HeaderWriter writer;
    writer.write(format);
    writer.write(key.vendor);
    writer.write(key.device);
    writer.write(key.driver);
    writer.write(key.uuid);
    writer.write(key.shaders);
    writer.write(std::uint64_t(data.size()));
    writer.write(checksum(data));
    return writer.bytes;
}

std::vector<std::byte> readFile(const std::string& path)
{
    std::size_t size = 0;
    const std::unique_ptr<void, decltype(&SDL_free)> data(SDL_LoadFile(path.c_str(), &size), SDL_free);
    if (!data)
        return {}; // Normal for the first launch.
    const auto* bytes = static_cast<const std::byte*>(data.get());
    return {bytes, bytes + size};
}

VkResult create(VkDevice device, std::span<const std::byte> data, PipelineCache& cache)
{
    VkPipelineCacheCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    info.initialDataSize = data.size();
    info.pInitialData = data.data();
    return vkCreatePipelineCache(device, &info, nullptr, cache.receive(device));
}
} // namespace

PipelineCacheKey pipelineCacheKey(VkPhysicalDevice physical)
{
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physical, &properties);
    PipelineCacheKey key{.vendor = properties.vendorID,
                         .device = properties.deviceID,
                         .driver = properties.driverVersion,
                         .shaders = shaders::fingerprint};
    std::copy(std::begin(properties.pipelineCacheUUID), std::end(properties.pipelineCacheUUID),
              key.uuid.begin());
    return key;
}

std::vector<std::byte> sealPipelineCache(const PipelineCacheKey& key, std::span<const std::byte> data)
{
    const auto header = seal(key, data);
    std::vector<std::byte> file(header.size() + data.size());
    std::memcpy(file.data(), header.data(), header.size());
    if (!data.empty())
        std::memcpy(file.data() + header.size(), data.data(), data.size());
    return file;
}

std::span<const std::byte> openPipelineCache(const PipelineCacheKey& key, std::span<const std::byte> file)
{
    if (file.size() < headerSize)
        return {};
    const auto data = file.subspan(headerSize);
    return std::ranges::equal(seal(key, data), file.first(headerSize)) ? data : std::span<const std::byte>{};
}

PipelineCacheFile::PipelineCacheFile(VkPhysicalDevice physical, VkDevice device, std::string path)
    : path_(std::move(path)), key_(pipelineCacheKey(physical))
{
    const auto file = path_.empty() ? std::vector<std::byte>{} : readFile(path_);
    const auto data = openPipelineCache(key_, file);
    if (!data.empty() && create(device, data, cache_) == VK_SUCCESS)
        savedSize_ = data.size();
    else
        check(create(device, {}, cache_));
    if (!path_.empty())
        SDL_Log("Pipeline cache: %zu bytes loaded", savedSize_);
}

void PipelineCacheFile::save()
{
    if (path_.empty())
        return;
    const auto device = cache_.device();
    std::size_t size = 0;
    if (vkGetPipelineCacheData(device, cache_, &size, nullptr) != VK_SUCCESS || size <= savedSize_)
        return; // The cache only grows.
    std::vector<std::byte> data(size);
    if (vkGetPipelineCacheData(device, cache_, &size, data.data()) != VK_SUCCESS)
        return;
    data.resize(size);
    const auto file = sealPipelineCache(key_, data);
    // Replace the old file at once, so that a killed game never leaves half of it.
    const auto temporary = path_ + ".tmp";
    if (SDL_SaveFile(temporary.c_str(), file.data(), file.size()) &&
        SDL_RenamePath(temporary.c_str(), path_.c_str()))
    {
        savedSize_ = size;
        SDL_Log("Pipeline cache: %zu bytes saved", size);
    }
    else
        SDL_LogWarn(SDL_LOG_CATEGORY_RENDER, "Pipeline cache not saved: %s", SDL_GetError());
}
} // namespace vt::boardvk
