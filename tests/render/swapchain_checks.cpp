#include "render/swapchain_plan.h"
#include "render_checks.h"
#include <limits>

namespace vt::checks
{
void swapchainChecks()
{
    constexpr VkSurfaceFormatKHR native{VK_FORMAT_R8G8B8A8_SRGB, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    constexpr VkSurfaceFormatKHR raw{VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
    constexpr VkSurfaceFormatKHR both[]{native, raw};
    constexpr VkSurfaceFormatKHR automatic[]{{VK_FORMAT_UNDEFINED, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR}};
    expect(selectSurfaceFormat(both).format == raw.format && !encodesSrgb(raw.format),
           "UNORM presentation expects shader encoding even in nonlinear sRGB space");
    expect(encodesSrgb(selectSurfaceFormat(std::span(both).first(1)).format) &&
               encodesSrgb(VK_FORMAT_B8G8R8A8_SRGB) && encodesSrgb(VK_FORMAT_A8B8G8R8_SRGB_PACK32),
           "Native sRGB presentation must not double encode the scene");
    expectEqual(selectSurfaceFormat(automatic).format, raw.format,
                "Undefined format uses an explicit UNORM view");
    VkSurfaceCapabilitiesKHR caps{};
    caps.minImageCount = 2;
    caps.minImageExtent = {1, 1};
    caps.maxImageExtent = {4096, 4096};
    const auto dynamic = std::numeric_limits<uint32_t>::max();
    caps.currentExtent = {dynamic, dynamic};
    auto plan = planSwapchain(caps, 800, 600);
    expect(plan.drawable() && plan.extent.width == 800 && plan.extent.height == 600,
           "dynamic extent uses requested pixels");
    plan = planSwapchain(caps, 10000, 8000);
    expect(plan.extent.width == 4096 && plan.extent.height == 4096 && plan.matchesRequest(10000, 8000, 2),
           "clamped extent still matches the original request");
    caps.currentExtent = {600, 800};
    caps.currentTransform = VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR;
    SwapchainPlan installed;
    int rebuilds = 0;
    for (int i = 0; i < 30; ++i)
    {
        if (!installed.matchesRequest(800, 600, 2))
        {
            installed = planSwapchain(caps, 800, 600);
            ++rebuilds;
        }
    }
    expect(rebuilds == 1 && installed.extent.width == 600 && installed.extent.height == 800,
           "rotated fixed extent does not cause a rebuild every frame");
    expect(installed.transform == VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR && !installed.rotatedBySystem(),
           "a surface without identity support keeps its own transform");
    caps.supportedTransforms = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR;
    installed = planSwapchain(caps, 600, 800);
    expect(installed.transform == VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR && installed.rotatedBySystem(),
           "the system rotates an upright picture on a turned screen");
    expect(planSwapchain(caps, 600, 800).sameOutput(installed),
           "a suboptimal rotated swapchain is kept while its output is unchanged");
    caps.currentExtent = {800, 600};
    expect(!planSwapchain(caps, 800, 600).sameOutput(installed), "a turned window needs a new swapchain");
    caps.currentTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    expect(!planSwapchain(caps, 800, 600).rotatedBySystem(), "an upright screen needs no system rotation");
    // Every frame of this driver is suboptimal, whatever swapchain it gets.
    installed = planSwapchain(caps, 800, 600);
    rebuilds = 0;
    for (int i = 0; i < 30; ++i)
        if (auto next = planSwapchain(caps, 800, 600); next.improves(installed))
        {
            next.repeatsOutput = next.sameOutput(installed);
            installed = next;
            ++rebuilds;
        }
    expectEqual(rebuilds, 1, "an equal swapchain is tried only once when the surface stays suboptimal");
    caps.currentExtent = {640, 480};
    expect(planSwapchain(caps, 640, 480).improves(installed), "a new output replaces a suboptimal swapchain");
    caps.currentExtent = {0, 0};
    expect(!planSwapchain(caps, 800, 600).drawable(), "zero Vulkan extent defers despite nonzero SDL size");
    caps.currentExtent = {dynamic, dynamic};
    caps.minImageExtent = caps.maxImageExtent = {0, 0};
    expect(!planSwapchain(caps, 800, 600).drawable(), "zero maximum extent defers before clamping");
    caps.minImageExtent = {1, 1};
    caps.maxImageExtent = {4096, 4096};
    expect(!planSwapchain(caps, 0, 600).drawable(), "zero SDL size defers");
    caps.maxImageCount = 3;
    plan = planSwapchain(caps, 800, 600, 4);
    expect(plan.minimumImages == 3 && plan.matchesRequest(800, 600, 4),
           "capped image count does not change the requested minimum");
    expect(!plan.matchesRequest(800, 600, 2), "changing requested image count schedules a rebuild");
    caps.maxImageCount = 0;
    expectEqual(planSwapchain(caps, 800, 600, 4).minimumImages, 4,
                "unlimited surface accepts a larger image count");
    caps.minImageCount = caps.maxImageCount = 1;
    bool unsupported = false;
    try
    {
        planSwapchain(caps, 800, 600);
    }
    catch (const std::runtime_error&)
    {
        unsupported = true;
    }
    expect(unsupported, "single-image-only surface fails clearly instead of triggering an ImGui assert");
    expectEqual(swapchainResult(VK_ERROR_SURFACE_LOST_KHR), SwapchainResult::SurfaceLost,
                "surface loss from queries or creation requests full surface recovery");
    expectEqual(swapchainResult(VK_ERROR_OUT_OF_DATE_KHR), SwapchainResult::Retry,
                "size race during creation requests retry");
    expectEqual(swapchainResult(VK_ERROR_DEVICE_LOST), SwapchainResult::Failure,
                "device loss is not mistaken for a transient surface error");
}
} // namespace vt::checks
