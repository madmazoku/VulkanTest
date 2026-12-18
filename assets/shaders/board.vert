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
    vec4 floorFinish; // Rolling resistance of smooth/rough floor, pattern enabled, reserved.
    vec4 materialRegions[4]; // Center xy, radius z, surface chart w.
    vec4 regionAppearance[4]; // RGB tint, w selects plain (0), smooth (1) or rough (2) checkerboard.
    vec4 markers[4];
    vec4 markerPaint[4]; // Tint RGB and highlight.
    vec4 cup; // Material radius and rolling resistance.
    vec4 lava;
    vec4 skyOffset;
    vec4 skyMotion; // Galaxy spin XY, cloud drift, meteor intensity.
    vec4 meteor; // Head XY, unit travel direction ZW.
    vec4 sight;
    vec4 shadow; // World units per texel, receiver slope scale, linear filtering, reserved.
    vec3 roomUp;
    float skyBrightness;
    vec4 ball; // Board-space center and radius.
    vec4 contact; // Inverse map span, wall height, reserved.
    mat4 worldToBoard;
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
    if (draw.options.x == 5.0) {
        // Clockwise in framebuffer coordinates after the projection's Vulkan Y flip.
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
    localPosition = draw.options.x == 2.0 ? (scene.worldToBoard * world).xyz : position;
    localDirection = normal;
    worldPosition = world.xyz;
    worldNormal = normalize(transpose(inverse(mat3(draw.model))) * normal);
    vertexOpacity = opacity;
    materialPoint = materialCoordinates;
}
