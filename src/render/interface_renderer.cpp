#include "render/interface_renderer.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_vulkan.h"
#include "render/vk/vulkan_helpers.h"
#include <SDL3/SDL_log.h>
#include <array>
#include <glm/common.hpp> // color_space.hpp needs glm::mix.
#include <glm/gtc/color_space.hpp>
#include <stdexcept>

namespace vt
{
namespace
{
// ImGui emits display-referred vertex colors, including custom HUD tints.
void linearizeColors(ImDrawData& data)
{
    static const auto linear = []
    {
        std::array<unsigned, 256> table{};
        for (unsigned i = 0; i < table.size(); ++i)
            table[i] = unsigned(255.f * glm::convertSRGBToLinear(glm::vec3(float(i) / 255.f)).x + .5f);
        return table;
    }();
    for (auto* list : data.CmdLists)
        for (auto& vertex : list->VtxBuffer)
        {
            const auto c = vertex.col;
            vertex.col = (c & IM_COL32_A_MASK) | (linear[(c >> IM_COL32_R_SHIFT) & 255] << IM_COL32_R_SHIFT) |
                         (linear[(c >> IM_COL32_G_SHIFT) & 255] << IM_COL32_G_SHIFT) |
                         (linear[(c >> IM_COL32_B_SHIFT) & 255] << IM_COL32_B_SHIFT);
        }
}
} // namespace

InterfaceContext::InterfaceContext(SDL_Window* window)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    if (!ImGui_ImplSDL3_InitForVulkan(window))
    {
        ImGui::DestroyContext();
        throw std::runtime_error("ImGui SDL init failed");
    }
}

InterfaceContext::~InterfaceContext()
{
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
}

boardvk::DescriptorPool InterfaceRenderer::makeDescriptors(VkDevice device)
{
    const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                    IMGUI_IMPL_VULKAN_MINIMUM_IMAGE_SAMPLER_POOL_SIZE};
    VkDescriptorPoolCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    info.maxSets = size.descriptorCount;
    info.poolSizeCount = 1;
    info.pPoolSizes = &size;
    boardvk::DescriptorPool pool;
    boardvk::check(vkCreateDescriptorPool(device, &info, nullptr, pool.receive(device)));
    return pool;
}

InterfaceRenderer::InterfaceRenderer(VkInstance instance, const boardvk::GraphicsDevice& gpu,
                                     VkDescriptorPool descriptors, VkPipelineCache cache,
                                     const Swapchain& swapchain, std::uint32_t minimumImages)
    : linearOutput_(encodesSrgb(swapchain.format()))
{
    ImGui::GetIO().UserData = this; // For checkResult.
    ImGui_ImplVulkan_InitInfo info{};
    info.ApiVersion = VK_API_VERSION_1_0;
    info.Instance = instance;
    info.PhysicalDevice = gpu.physical();
    info.Device = gpu.device();
    info.QueueFamily = gpu.queueFamily();
    info.Queue = gpu.queue();
    info.DescriptorPool = descriptors;
    info.PipelineCache = cache;
    info.RenderPass = swapchain.outputPass();
    info.MinImageCount = minimumImages;
    info.ImageCount = swapchain.imageCount();
    info.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    info.CheckVkResultFn = checkResult;
    try
    {
        if (!ImGui_ImplVulkan_Init(&info))
            throw std::runtime_error("ImGui Vulkan init failed");
    }
    catch (...)
    {
        close();
        throw;
    }
    SDL_Log("ImGui Vulkan backend ready: images=%u", info.ImageCount);
}

InterfaceRenderer::~InterfaceRenderer()
{
    close();
}

// ImGui also reports errors from its shutdown, which must not throw.
void InterfaceRenderer::checkResult(VkResult result)
{
    const auto* self = static_cast<const InterfaceRenderer*>(ImGui::GetIO().UserData);
    if (self && self->closing_)
        boardvk::logResult(result);
    else
        boardvk::check(result);
}

void InterfaceRenderer::close() noexcept
{
    closing_ = true;
    if (ImGui::GetIO().BackendRendererUserData)
        ImGui_ImplVulkan_Shutdown();
    ImGui::GetIO().UserData = nullptr;
}

void InterfaceRenderer::newFrame()
{
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

ImDrawData* InterfaceRenderer::endFrame(VkExtent2D extent) const
{
    ImGui::Render();
    auto* data = ImGui::GetDrawData();
    if (!data || data->DisplaySize.x <= 0 || data->DisplaySize.y <= 0)
        return nullptr;
    // The Vulkan extent may be clamped/rotated relative to the SDL framebuffer.
    data->FramebufferScale = {float(extent.width) / data->DisplaySize.x,
                              float(extent.height) / data->DisplaySize.y};
    return data;
}

void InterfaceRenderer::draw(VkCommandBuffer commands, ImDrawData& data) const
{
    if (linearOutput_)
        linearizeColors(data);
    ImGui_ImplVulkan_RenderDrawData(&data, commands);
}
} // namespace vt
