#pragma once

#include "render/vk/graphics_device.h"
#include "render/vk/resources.h"
#include "view/visual_geometry.h"

namespace vt
{
// Shapes of unit size that every level draws: the ball and the light beam over an altar.
class ShapeBuffer
{
  public:
    explicit ShapeBuffer(const boardvk::GraphicsDevice& gpu);

    void bindVertices(VkCommandBuffer commands) const;
    BoardDrawRange ball() const
    {
        return ball_;
    }
    BoardDrawRange beacon() const
    {
        return beacon_;
    }

  private:
    boardvk::Buffer vertices_;
    BoardDrawRange ball_, beacon_;
};
} // namespace vt
