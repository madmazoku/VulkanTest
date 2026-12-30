#pragma once

#include "render/contact_map.h"
#include "render/level_buffer.h"
#include "render/shadow_map.h"
#include "render/shape_buffer.h"
#include "render/sky_texture.h"
#include "render/turf_texture.h"
#include "render/visibility_mask.h"
#include "render/vk/color_target.h"
#include "render/vk/graphics_device.h"
#include "render/vk/pipeline.h"
#include "view/altar_pulses.h"
#include "view/frame_scene.h"
#include <array>
#include <memory>
#include <vulkan/vulkan.h>

namespace vt
{
// Draws the board using the selected camera and a fixed world-space light.
// Visibility and shadow passes run before the main render pass, so prepare() must precede it.
class BoardRenderer
{
  public:
    // Device-lifetime resources: geometry, turf, sky, shadow map, visibility mask, scene uniforms and
    // pipelines compatible with the main render pass. Submits nothing, so a worker thread may do it.
    BoardRenderer(const boardvk::GraphicsDevice& gpu, boardvk::PipelineBuilder& pipelines,
                  VkRenderPass scenePass);
    BoardRenderer(const BoardRenderer&) = delete;
    BoardRenderer& operator=(const BoardRenderer&) = delete;

    void setMesh(const boardvk::GraphicsDevice& gpu, const BoardDrawing& drawing);
    // Call after the device goes idle when retiring a swapchain.
    void releaseCompletedUploads() noexcept;
    const VisibilityMask& visibilityMask() const
    {
        return visibilityMask_;
    }
    // Records the visibility mask, scene upload and shadow pass; call outside any render pass.
    void prepare(VkCommandBuffer commands, VkExtent2D extent, const FrameScene& frame,
                 const BoardCamera& camera);
    // Records the lit scene; call inside the main render pass after prepare().
    void draw(VkCommandBuffer commands, const FrameScene& frame) const;

  private:
    void createDescriptors(VkDevice device);
    void createBallLightPipeline(boardvk::PipelineBuilder& pipelines);
    void createScenePipelines(boardvk::PipelineBuilder& pipelines, VkRenderPass scenePass);

    // Steps of prepare().
    void writeScene(VkCommandBuffer commands, const gpu::SceneData& scene);
    void castShadows(VkCommandBuffer commands, const WorldFrame& world, const glm::mat4& worldToLight) const;
    void lightFromBall(VkCommandBuffer commands) const;

    // Steps of draw().
    void bindPart(VkCommandBuffer commands, int part) const;
    void drawSurfaces(VkCommandBuffer commands) const;
    void drawBeacons(VkCommandBuffer commands, const FrameScene& frame) const;
    // How the main shader draws a range of vertices.
    struct Paint
    {
        int mode;           // One of the draw constants of shader_interface.h.
        glm::vec4 color{1}; // sRGB.
        float progress = 0; // Only for drawBeacon.
        int material = 0;   // Only for drawSurface.
    };
    // The vertices must be bound.
    void drawRange(VkCommandBuffer commands, BoardDrawRange range, const glm::mat4& model,
                   const Paint& paint) const;

    boardvk::TurfTexture turf_;
    SkyTexture sky_;
    bool lightingTargetsReady_ = false;
    ContactMap contacts_;
    ShadowMap shadows_;
    boardvk::ColorTarget ballLight_;
    boardvk::Pipeline ballLightPipeline_;
    VisibilityMask visibilityMask_;
    glm::mat4 board_{1};

    boardvk::PipelineLayout layout_;
    std::array<boardvk::Pipeline, gpu::partCount> opaquePipelines_; // By the part constants.
    boardvk::Pipeline overlayPipeline_;
    boardvk::Pipeline glowPipeline_;
    boardvk::DescriptorSetLayout descriptorLayout_;
    boardvk::DescriptorPool descriptorPool_;
    VkDescriptorSet descriptors_ = VK_NULL_HANDLE;
    boardvk::Buffer scene_;
    ShapeBuffer shapes_;
    LevelBuffer level_;
    std::shared_ptr<const BoardMesh> mesh_; // The one in level_.
    AltarPulses altarPulses_;
    AltarVisuals altarVisuals_;
};
} // namespace vt
