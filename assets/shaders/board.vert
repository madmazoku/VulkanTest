#version 450
#extension GL_GOOGLE_include_directive : require
#include "board_scene.glsl"

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in float opacity;
layout(location = 3) in vec2 materialCoordinates;

layout(location = 0) out vec3 localPosition;
layout(location = 1) out vec3 localDirection;
layout(location = 2) out vec3 worldPosition;
layout(location = 3) out vec3 worldNormal;
layout(location = 4) out float vertexOpacity;
layout(location = 5) out vec2 materialPoint;
layout(location = 6) noperspective out vec2 triangleCoord;

void main() {
    // Each draw is a non-indexed triangle list. A cyclic shift of the
    // three corners leaves the distance to the nearest edge unchanged.
    int corner = gl_VertexIndex % 3;
    triangleCoord = vec2(corner == 0, corner == 1);
    int mode = draw.mode;
    if (mode == drawSky) {
        // Counter-clockwise in Vulkan screen space (+Y down), bypassing projection.
        vec2 corners[3] = vec2[3](vec2(-1,-1), vec2(-1,3), vec2(3,-1));
        vec2 p = corners[gl_VertexIndex];
        // Leave several quantization steps below cleared depth even in a D16 attachment.
        gl_Position = vec4(p, 0.9999, 1.0);
        materialPoint = vec2(0);
        worldPosition = localPosition = vec3(0);
        worldNormal = localDirection = vec3(0,0,1);
        vertexOpacity = 1.0;
        return;
    }
    vec4 world = draw.model * vec4(position, 1.0);
    gl_Position = scene.viewProjection * world;
    // The ball samples the same board-space contact field as the static geometry.
    // Its pattern still rotates with the mesh through localDirection.
    localPosition = mode == drawFootball ? (scene.worldToBoard * world).xyz : position;
    localDirection = normal;
    worldPosition = world.xyz;
    mat3 modelBasis = mat3(draw.model);
    // Only drawBeacon scales axes unevenly; other draws are rigid or uniformly scaled.
    worldNormal = normalize((mode == drawBeacon ? transpose(inverse(modelBasis)) : modelBasis) * normal);
    vertexOpacity = opacity;
    materialPoint = materialCoordinates;
}
