#version 450

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in float opacity;
layout(location = 3) in vec2 materialCoordinates;

layout(set = 0, binding = 0) uniform Scene {
    mat4 viewProjection;
    mat4 lightViewProjection;
    vec4 lightDirection; // World-space direction towards the light.
    vec4 eye;
    vec4 boardSize;
    vec4 boardUp;
    vec4 floorFinish; // Rolling resistance of smooth/rough floor, pattern enabled, reserved.
    vec4 materialRegions[4]; // Center xy, radius z, surface chart w.
    vec4 regionAppearance[4]; // RGB tint, w selects plain (0), smooth (1) or rough (2) checkerboard.
    vec4 markers[4];
    vec4 markerState;
    vec4 lava;
} scene;

layout(push_constant) uniform Draw {
    mat4 model;
    vec4 color;
    vec4 options;
} draw;

layout(location = 0) out vec3 localPosition;
layout(location = 1) out vec3 localDirection;
layout(location = 2) out vec3 worldPosition;
layout(location = 3) out vec3 worldNormal;
layout(location = 4) out float vertexOpacity;
layout(location = 5) out vec2 materialPoint;

void main() {
    vec4 world = draw.model * vec4(position, 1.0);
    gl_Position = scene.viewProjection * world;
    localPosition = position;
    localDirection = normal;
    worldPosition = world.xyz;
    worldNormal = normalize(transpose(inverse(mat3(draw.model))) * normal);
    vertexOpacity = opacity;
    materialPoint = materialCoordinates;
}
