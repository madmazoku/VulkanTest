#pragma once

#include "play/world_frame.h"
#include <glm/mat4x4.hpp>

namespace vt
{
class BoardMesh;
enum class CameraMode
{
    TiltBoard,
    BehindGlass
};
enum class CameraChoice
{
    Auto,
    TiltBoard,
    BehindGlass
};
enum class DisplayLocation
{
    Unknown,
    BuiltIn,
    External
};

// Display palette in sRGB. Color, roughness and metallic are in [0,1].
struct BallAppearance
{
    glm::vec3 color{.98f, .96f, .89f};
    float roughness = .42f;
    float metallic = 0;
    bool panels = true;
};

struct BoardView
{
    CameraMode mode = CameraMode::TiltBoard;
    float zoom = 1;
    glm::vec2 viewingTilt{0}; // Calibrated device angles in radians. Positive = right/far edge down.
    float ambientSeconds = 0; // Render time for emissive surfaces, independent of simulation pause.
    // Off for the sky preview and for fixed exposures in the renderer checks.
    bool heatHaze = true;
    float skyBrightness = 1.f; // Overall gain for all sky layers, including the meteor.
    bool skyOnly = false;      // Standalone background preview.
    BallAppearance ballAppearance{};
    bool wireframe = false;
};

struct BoardCamera
{
    glm::mat4 board{1};
    glm::mat4 viewProjection{1};
    glm::vec3 eye{0};
    glm::vec2 skyOffset{0}; // Background texture coordinates in viewport-height units.
    // Room directions expressed in the shader's world space.
    glm::vec3 lightDirection{0, 0, 1};
    glm::vec3 lightUp{0, 1, 0}; // Shadow map orientation.
    glm::vec3 roomUp{0, 0, 1};  // Vertical axis of the ambient light.
};

inline constexpr unsigned shadowSize = 2048;

// Positions are in viewport heights relative to screen center, Y down.
struct SkyMotion
{
    glm::vec2 spin; // Cosine and sine of the galaxy rotation.
    float drift;
    float meteorLight;
    glm::vec2 meteorHead;
    glm::vec2 meteorDirection;
};
SkyMotion makeSkyMotion(float seconds, float aspect);

struct ShadowProjection
{
    glm::mat4 viewProjection;
    float texelSize;  // Metres per shadow texel.
    float slopeScale; // Converts a projected normal XY into depth change per texel before division by N.L.
};

ShadowProjection makeShadowProjection(const BoardCamera& camera, const LevelLayout& layout,
                                      const TerrainSettings& terrain, const WorldFrame& world);
ShadowProjection makeShadowProjection(const BoardCamera& camera, const BoardMesh& mesh,
                                      const WorldFrame& world);

// Hot air rises against gravity in board space, independently of the viewing angle.
struct HeatColumn
{
    glm::vec3 rise;
    float spread;
};
HeatColumn makeHeatColumn(glm::vec2 tiltRadians);
// Conservative NDC bounds of the shaft and the expanding air above its mouth.
glm::vec4 heatBounds(const glm::mat4& boardToClip, glm::vec3 mouth, float radius, HeatColumn column);

// Board-space altitude of the virtual screen plane.
float boardGlassHeight(const LevelLayout& layout, const TerrainSettings& terrain);
float boardGlassHeight(const BoardMesh& mesh);
inline constexpr float minBoardZoom = .65f, maxBoardZoom = 1.9f;
float defaultBoardZoom(float width, float height);
CameraMode resolveCamera(CameraChoice choice, bool builtInMotion, DisplayLocation display);
BoardCamera makeBoardCamera(float aspect, const LevelLayout& layout, const TerrainSettings& terrain,
                            const WorldFrame& world, BoardView view);
BoardCamera makeBoardCamera(float aspect, const BoardMesh& mesh, const WorldFrame& world, BoardView view);
} // namespace vt
