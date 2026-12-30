#include "render/vk/gpu_timer.h"
#include "render/vk/vulkan_helpers.h"
#include <stdexcept>

namespace vt::boardvk
{
GpuTimer::GpuTimer(const GraphicsDevice& gpu, std::uint32_t slotCount) : frames_(slotCount)
{
    std::uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(gpu.physical(), &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(gpu.physical(), &count, families.data());
    const auto bits = families.at(gpu.queueFamily()).timestampValidBits;
    if (!bits)
        throw std::runtime_error("This GPU does not measure time");
    validBits_ = bits >= 64 ? ~std::uint64_t(0) : (std::uint64_t(1) << bits) - 1;
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(gpu.physical(), &properties);
    millisecondsPerTick_ = double(properties.limits.timestampPeriod) * 1.e-6;

    VkQueryPoolCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    info.queryType = VK_QUERY_TYPE_TIMESTAMP;
    info.queryCount = slotCount * marks;
    check(vkCreateQueryPool(gpu.device(), &info, nullptr, queries_.receive(gpu.device())));
}

std::optional<GpuTimer::Result> GpuTimer::begin(VkCommandBuffer commands, std::uint32_t slot,
                                                std::uint32_t frame)
{
    const auto previous = read(slot);
    nextQuery_ = slot * marks;
    vkCmdResetQueryPool(commands, queries_, nextQuery_, marks);
    vkCmdWriteTimestamp(commands, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, queries_, nextQuery_++);
    frames_[slot] = frame;
    return previous;
}

void GpuTimer::endStep(VkCommandBuffer commands)
{
    vkCmdWriteTimestamp(commands, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, queries_, nextQuery_++);
}

std::optional<GpuTimer::Result> GpuTimer::read(std::uint32_t slot) const
{
    if (!frames_[slot])
        return {};
    std::array<std::uint64_t, marks> ticks{};
    const auto status = vkGetQueryPoolResults(queries_.device(), queries_, slot * marks, marks, sizeof(ticks),
                                              ticks.data(), sizeof(ticks[0]), VK_QUERY_RESULT_64_BIT);
    if (status == VK_NOT_READY)
        return {};
    check(status);
    Result result{.frame = *frames_[slot]};
    for (std::uint32_t i = 0; i < stepCount; ++i)
        result.milliseconds[i] = float(double((ticks[i + 1] - ticks[i]) & validBits_) * millisecondsPerTick_);
    return result;
}
} // namespace vt::boardvk
