#pragma once

#include "render/vk/graphics_device.h"
#include "render/vk/staged_upload.h"
#include "view/board_drawing.h"
#include <array>
#include <cstddef>
#include <span>

namespace vt
{
// Everything about one level in video memory: the vertices and the tables that the shaders read.
class LevelBuffer
{
  public:
    LevelBuffer() = default;
    LevelBuffer(const boardvk::GraphicsDevice& gpu, const BoardDrawing& drawing);

    // The set must not be in use by submitted commands.
    void bindTables(VkDevice device, VkDescriptorSet set) const;
    // Call in every frame before the first use.
    void upload(VkCommandBuffer commands);
    // Call before the commands of the retired frames are destroyed.
    void releaseCompletedUpload() noexcept
    {
        upload_.releaseCompleted();
    }

    void bindVertices(VkCommandBuffer commands) const;
    BoardDrawRange range(BoardSurface surface) const
    {
        return surfaces_[static_cast<std::size_t>(surface)];
    }
    std::span<const BoardDrawRange> surfaces() const
    {
        return surfaces_;
    }
    std::span<const SurfaceBatch> batches() const
    {
        return batches_;
    }
    BoardDrawRange glow() const
    {
        return glow_;
    }

  private:
    struct Block
    {
        VkDeviceSize offset = 0, bytes = 0;
    };

    boardvk::Buffer buffer_;
    boardvk::StagedUpload upload_;
    Block materialMap_, materialLooks_, garden_, lavaLights_, vertices_;
    std::array<BoardDrawRange, static_cast<std::size_t>(BoardSurface::Count)> surfaces_{};
    std::vector<SurfaceBatch> batches_;
    BoardDrawRange glow_{};
};
} // namespace vt
