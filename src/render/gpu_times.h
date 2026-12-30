#pragma once

#include <cstdint>

namespace vt
{
// GPU time of one frame by the steps of Renderer::record(), in milliseconds.
struct GpuTimes
{
    std::uint32_t frame = 0; // As given to Renderer::timeNextFrame().
    float prepare = 0;       // Uploads, the visibility mask, shadows and the light from the ball.
    float scene = 0;         // The board, the ball, the sky, the glow and the beacons.
    float bloom = 0;
    float output = 0; // Composition with the heat haze and the interface.

    float total() const
    {
        return prepare + scene + bloom + output;
    }
};
} // namespace vt
