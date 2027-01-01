#ifndef VULKANTEST_BASALT_GLSL
#define VULKANTEST_BASALT_GLSL

#include "masonry.glsl"

// Dark porous rock of hexagonal columns. The grain depends only on board XYZ, so it continues over an edge.
// `core` belongs to the top of a column: 1 in its centre and 0 along its sides. `rise` is the gradient of
// `core` on the board, zero on upright faces.
void basalt(vec3 p, vec3 n, float footprint, float core, vec2 rise,
            inout vec3 color, inout vec3 normal, inout float roughness) {
    const float broadTile = 2.3, fineTile = 1.4; // In metres.
    float texel = footprint * float(textureSize(garden, 0).x);
    // Two nonparallel slants keep the grain from stretching down an upright face.
    vec2 broadPoint = p.xy + vec2(0.73, -1.13) * p.z;
    vec2 finePoint = vec2(p.y, -p.x) + vec2(0.87, 0.61) * p.z;
    vec4 broad = textureLod(garden, vec3(broadPoint / broadTile, stoneGrainLayer),
                            log2(max(texel / broadTile, 0.001))) - 0.5;
    vec4 fine = textureLod(garden, vec3(finePoint / fineTile, stoneGrainLayer),
                           log2(max(texel / fineTile, 0.001))) - 0.5;
    float detail = 1.0 - smoothstep(0.02, 0.08, footprint);
    float pores = smoothstep(0.17, 0.27, fine.b + 0.4 * broad.b) * detail;
    color *= 1.25 + 0.85 * (broad.r + 0.6 * broad.g + 0.5 * fine.r);
    color *= 1.0 - 0.55 * pores;
    vec3 slope = 0.9 * detail * vec3(broad.b + 0.7 * fine.a, broad.a + 0.7 * fine.b, fine.g);
    if (rise != vec2(0.0)) {
        // Every top is rounded towards a dark joint, with a paler worn band beside it.
        const float bevelHeight = 0.026, bevelWidth = 0.2; // In metres and as a share of the way to the centre.
        float worn = smoothstep(0.05, 0.13, core) * (1.0 - smoothstep(0.13, 0.32, core));
        color *= (1.0 + 0.4 * worn) * mix(0.30, 1.0, smoothstep(0.01, 0.10, core));
        slope.xy += bevelHeight * profileSlope(core, 0.0, bevelWidth) * rise;
    }
    slope -= n * dot(n, slope);
    normal = normalize(normal - mat3(draw.model) * slope);
    roughness = min(1.0, roughness + 0.15 * pores);
}

#endif
