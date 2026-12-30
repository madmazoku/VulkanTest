#include "render/vk/pipeline_cache.h"
#include "render_checks.h"
#include <algorithm>

namespace vt::checks
{
using namespace boardvk;

void pipelineCacheChecks()
{
    const std::vector<std::byte> data{std::byte{1}, std::byte{0}, std::byte{255}, std::byte{7}};
    const PipelineCacheKey key{.vendor = 1, .device = 2, .driver = 3, .uuid = {4, 5}, .shaders = 6};
    const auto file = sealPipelineCache(key, data);
    expect(std::ranges::equal(openPipelineCache(key, file), data), "A sealed cache opens with its key");

    auto other = key;
    other.driver = 4;
    expect(openPipelineCache(other, file).empty(), "Another driver compiles the shaders again");
    other = key;
    other.uuid[15] = 1;
    expect(openPipelineCache(other, file).empty(), "Another cache format is not passed to the driver");
    other = key;
    other.shaders = 7;
    expect(openPipelineCache(other, file).empty(), "Changed shaders do not pile up in the file");

    bool rejected = true;
    for (std::size_t size = 0; size < file.size(); ++size)
        rejected &= openPipelineCache(key, std::span(file).first(size)).empty();
    expect(rejected, "A cut file is rejected at any length");
    rejected = true;
    for (std::size_t i = 0; i < file.size(); ++i)
    {
        auto damaged = file;
        damaged[i] ^= std::byte{16};
        rejected &= openPipelineCache(key, damaged).empty();
    }
    expect(rejected, "A damaged byte is noticed anywhere in the file");
}
} // namespace vt::checks
