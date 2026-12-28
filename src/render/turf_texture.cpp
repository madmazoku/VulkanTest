#include "render/turf_texture.h"
#include "render/vk/barriers.h"
#include "shared/shader_interface.h"
#include "turf_data.h"
#include <array>
#include <cstring>

namespace vt::boardvk
{
namespace
{
constexpr VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, turf::levels, 0, turf::layers};
static_assert(turf::side == (1u << (turf::levels - 1)));
static_assert(turf::layers == static_cast<unsigned>(gpu::gardenLayerCount));
static_assert(sizeof(turf::pixels) == turf::layers * 4 * (4 * turf::side * turf::side - 1) / 3);
} // namespace

TurfTexture::TurfTexture(const GraphicsDevice& gpu) : upload_(gpu, sizeof(turf::pixels))
{
    auto image = imageInfo({turf::side, turf::side}, VK_FORMAT_R8G8B8A8_UNORM,
                           VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    image.mipLevels = turf::levels;
    image.arrayLayers = turf::layers;
    image_ = Image(gpu, image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_VIEW_TYPE_2D_ARRAY);

    auto sampler = samplerInfo(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT);
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler.maxLod = float(turf::levels - 1);
    sampler_ = makeSampler(gpu.device(), sampler);

    std::memcpy(upload_.map().data(), turf::pixels, sizeof(turf::pixels));
}

void TurfTexture::prepare(VkCommandBuffer commands)
{
    if (!upload_.startCopy(commands))
        return;
    constexpr ImageAccess unused{VK_IMAGE_LAYOUT_UNDEFINED, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0};
    constexpr ImageAccess written{VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                  VK_ACCESS_TRANSFER_WRITE_BIT};
    constexpr ImageAccess sampled{VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                  VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT};
    imageBarrier(commands, image_, unused, written, range);

    std::array<VkBufferImageCopy, turf::levels> copies{};
    VkDeviceSize offset = 0;
    for (unsigned i = 0; i < turf::levels; ++i)
    {
        const unsigned side = turf::side >> i;
        copies[i].bufferOffset = offset;
        copies[i].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, turf::layers};
        copies[i].imageExtent = {side, side, 1};
        offset += turf::layers * 4 * side * side;
    }
    vkCmdCopyBufferToImage(commands, upload_.source(), image_, written.layout, turf::levels, copies.data());
    imageBarrier(commands, image_, written, sampled, range);
}
} // namespace vt::boardvk
