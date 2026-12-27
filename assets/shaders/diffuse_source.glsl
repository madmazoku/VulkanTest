// Evaluate only incoming light at a secondary point. Never read the receiver's
// bounce here: this is a single diffuse reflection, with no temporal feedback.
layout(set = 0, binding = shadowMapBinding) uniform sampler2DShadow shadowMap;
layout(set = 0, binding = contactMapBinding) uniform sampler2D contactMap;

// Shared by the main and sphere-radiance passes. Layout in src/shared/shader_interface.h.
layout(std430, set = 0, binding = lavaLightsBinding) readonly buffer LavaLights {
    uvec2 ranges[lavaLightSide * lavaLightSide];
    LavaLightDisk disks[];
} pits;

uvec2 pitRange(vec2 point) {
    ivec2 tile = clamp(ivec2(float(lavaLightSide) * (point / scene.boardSize + 0.5)),
                       ivec2(0), ivec2(lavaLightSide - 1));
    return pits.ranges[tile.y * lavaLightSide + tile.x];
}

// The shaft restricts the room's solid angle as the receiver descends.
// Use the same aperture and terrain-relative elevation as the lava lights.
float shaftOcclusion(vec3 p) {
    uvec2 range = pitRange(p.xy);
    for (uint i = 0; i < range.y; ++i) {
        LavaLightDisk pit = pits.disks[range.x + i];
        if (distance(p.xy, pit.center) <= pit.radius + 0.001) {
            float radius = pit.radius * scene.throatScale;
            float depth = max(0.0, pit.throatZ - p.z);
            return 0.82 * smoothstep(0.0, 1.5 * radius, depth);
        }
    }
    return 0.0;
}

float combineOcclusion(float a, float b) {
    return 1.0 - (1.0 - a) * (1.0 - b);
}

vec2 boardUV(vec2 p) {
    return p * scene.contactScale + 0.5;
}

float groundHeight(vec4 field) {
    return scene.wallHeight * (field.g - field.b) / max(field.a, 0.01);
}

float ballContact(vec3 p, vec3 n, vec4 field) {
    float height = abs(p.z - groundHeight(field)) / scene.ballRadius;
    float foot = 1.0 - smoothstep(0.2, 1.65, height);
    float rim = smoothstep(0.0, scene.ballRadius, scene.wallHeight - p.z);
    float ground = field.a * max(-n.z, 0.0) * foot;
    float blocked = min(0.75, 0.85 * field.r * rim + 0.65 * ground);
    return combineOcclusion(blocked, shaftOcclusion(p));
}

vec3 diffuseSource(vec3 p, vec3 n, vec3 albedo, float blocked) {
    mat3 board = transpose(mat3(scene.worldToBoard));
    vec3 normal = board * n;
    vec3 light = scene.lightDirection;
    float nl = max(0.0, dot(normal, light));
    float direct = 0.0;
    if (nl > 0.0) {
        // Secondary patches use one comparison, with the same normal bias as the direct pass.
        vec3 point = board * p + normal * (0.32 * scene.shadowTexelSize);
        vec3 clip = (scene.lightViewProjection * vec4(point, 1.0)).xyz;
        // A shadow map fits the visible receivers. Fade the direct term at its
        // edge instead of clamping a distant patch to an unrelated shadow.
        float edge = max(abs(clip.x), abs(clip.y));
        float covered = 1.0 - smoothstep(0.94, 1.0, edge);
        direct = sunIrradiance * nl * covered *
                 textureLod(shadowMap, vec3(clip.xy * 0.5 + 0.5, clip.z), 0.0);
    }
    return (1.0 - dielectricF0) * albedo * (roomFill(normal, light) * (1.0 - blocked) + direct);
}
