#pragma once

#include "render/vk/graphics_device.h"
#include "render/vk/handles.h"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace vt::boardvk
{
// Measures the steps of a frame with timestamps. The results arrive when the frame slot is used again, so
// measuring never makes the CPU wait for the GPU.
class GpuTimer
{
  public:
    static constexpr std::uint32_t stepCount = 4;
    struct Result
    {
        std::uint32_t frame = 0;
        std::array<float, stepCount> milliseconds{};
    };

    // Throws if the queue cannot measure time.
    GpuTimer(const GraphicsDevice& gpu, std::uint32_t slotCount);

    // Call outside any render pass, once the previous frame of the slot has completed. Returns its times.
    std::optional<Result> begin(VkCommandBuffer commands, std::uint32_t slot, std::uint32_t frame);
    // Ends the next step. Call stepCount times per frame.
    void endStep(VkCommandBuffer commands);

  private:
    static constexpr std::uint32_t marks = stepCount + 1;
    std::optional<Result> read(std::uint32_t slot) const;

    QueryPool queries_;
    double millisecondsPerTick_ = 0;
    std::uint64_t validBits_ = 0;                      // A mask.
    std::vector<std::optional<std::uint32_t>> frames_; // Measured in each slot.
    std::uint32_t nextQuery_ = 0;
};
} // namespace vt::boardvk
