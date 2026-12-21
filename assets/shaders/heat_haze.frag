#version 450
#extension GL_GOOGLE_include_directive : require
#include "color_space.glsl"

layout(constant_id = 0) const bool hardwareSrgb = false;

// Apply the output transfer once, after all mixing and refraction.
vec4 presentColor(vec3 linear) {
    return vec4(hardwareSrgb ? linear : displayRgb(linear), 1.0);
}

layout(location = 0) out vec4 pixel;
layout(set = 0, binding = 0) uniform sampler2D scene;
layout(set = 0, binding = 1) uniform sampler2D sceneDepth;
layout(set = 0, binding = 2) uniform sampler2D sightMask;
layout(set = 0, binding = 3) uniform sampler2D bloomTex;
const float bloomStrength = 0.45;
layout(push_constant) uniform Heat {
    mat4 clipToBoard;
    vec4 sight;
    vec4 pit;    // Mouth in board coordinates, radius.
    vec4 column; // Rise against gravity, radial spread.
    float seconds;
    float pixels;
    float flash;
    float lavaZ;
} heat;

float directAt(vec2 p) {
    float field = textureLod(sightMask, p * heat.sight.xy + 0.5, 0.0).r;
    return 1.0 - smoothstep(heat.sight.z, heat.sight.w, field * heat.sight.w);
}

vec3 boardPoint(vec2 clip, float depth) {
    vec4 h = heat.clipToBoard * vec4(clip, depth, 1.0);
    return h.xyz / h.w;
}

// Two scales of moving air. A time delay with height carries each ripple upwards.
vec2 refraction(vec2 p, float t) {
    vec2 eddies = sin(vec2(8.2 * p.x + 3.5 * p.y, 6.7 * p.y - 4.4 * p.x) + vec2(2.0, -2.6) * t);
    vec2 broad = sin(vec2(13.0 * p.y, 11.0 * p.x) + 1.8 * eddies + vec2(-4.6, 3.4) * t);
    vec2 fine = sin(vec2(26.0 * p.y + 9.0 * p.x, 24.0 * p.x - 13.0 * p.y)
                    + 1.5 * broad.yx + vec2(-7.4, 6.2) * t);
    return 0.70 * broad + 0.30 * fine;
}

// Integrate only the segment between the first opaque surface and the camera.
// Backtrack each sample to the mouth so a hidden pit cannot heat a visible tile.
vec2 convection(vec3 hit, vec3 nearPoint, vec2 raySlope) {
    float bottom = max(0.0, (hit.z - heat.pit.z) / heat.column.z);
    float top = min(1.0, (nearPoint.z - heat.pit.z) / heat.column.z);
    if (bottom >= top) return vec2(0);

    const int samples = 5;
    float stepSize = (top - bottom) / float(samples);
    vec2 sum = vec2(0);
    for (int i = 0; i < samples; ++i) {
        float h = bottom + (float(i) + 0.5) * stepSize;
        vec3 center = heat.pit.xyz + h * heat.column.xyz;
        vec2 point = hit.xy + (center.z - hit.z) * raySlope;
        vec2 radial = (point - center.xy) / (heat.pit.w + h * heat.column.w);
        float r = length(radial);
        if (r >= 1.0) continue;

        vec2 source = heat.pit.xy + radial * heat.pit.w;
        float t = heat.seconds - 0.85 * h;
        // Eddies widen more slowly than the column. Keep some contrast at
        // mid-height where a ray just outside the rim first enters hot air.
        vec2 eddy = mix(source, point - h * heat.column.xy, 0.5);
        float pulse = sin(dot(eddy, vec2(5.2, 3.4)) - 4.0 * t);
        float strength = directAt(source) * (1.0 - smoothstep(0.8, 1.0, r));
        sum += refraction(eddy, t) * (strength * (1.0 - h * h) * (1.0 + 0.32 * pulse));
    }
    return sum * stepSize * 2.25;
}

// Reject foreground and unseen taps before interpolating. The solid rim itself
// can shimmer where air passes in front of it.
vec3 sampleScene(ivec2 p, ivec2 size, vec3 original) {
    p = clamp(p, ivec2(0), size - 1);
    vec4 tap = texelFetch(scene, p, 0);
    if (tap.a == 0.0) return original;
    float depth = texelFetch(sceneDepth, p, 0).r;
    vec2 clip = 2.0 * (vec2(p) + 0.5) / vec2(size) - 1.0;
    vec3 hit = boardPoint(clip, depth);
    if (hit.z >= heat.pit.z + heat.column.z) return original;
    return mix(original, tap.rgb, tap.a);
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 base = texelFetch(scene, p, 0);
    ivec2 size = textureSize(scene, 0);
    if (heat.pit.w == 0.0) {
        vec3 glow = texture(bloomTex, gl_FragCoord.xy / vec2(size)).rgb;
        pixel = presentColor(compressHighlight(base.rgb + bloomStrength * glow));
        return;
    }

    if (base.a == 0.0) discard;
    vec2 clip = 2.0 * gl_FragCoord.xy / vec2(size) - 1.0;
    float depth = texelFetch(sceneDepth, p, 0).r;
    vec3 hit = boardPoint(clip, depth);
    vec3 nearPoint = boardPoint(clip, 0.0);
    if (hit.z >= heat.pit.z + heat.column.z || hit.z >= nearPoint.z) discard;

    vec2 raySlope = (nearPoint.xy - hit.xy) / (nearPoint.z - hit.z);
    vec2 shift = convection(hit, nearPoint, raySlope);
    // The hot air below the rim ends at the first visible surface. As the
    // ball falls, more of the shaft lies between its surface and the camera.
    if (hit.z < heat.pit.z && distance(hit.xy, heat.pit.xy) <= heat.pit.w) {
        float path = smoothstep(0.0, heat.pit.z - heat.lavaZ, heat.pit.z - hit.z);
        vec2 mouth = hit.xy + raySlope * (heat.pit.z - hit.z);
        shift += refraction(mouth, heat.seconds) * (path * 0.56);
    }
    // Limit the steady shimmer first. The impact briefly doubles even the
    // strongest eddies, peaking just after the light reaches the rim.
    const float peak = 0.60;
    shift *= inversesqrt(1.0 + dot(shift, shift) / (peak * peak));
    float burst = smoothstep(0.0, 0.75, heat.flash) * (1.0 - smoothstep(0.78, 1.0, heat.flash));
    shift *= heat.pixels * base.a * (1.0 + burst);
    if (dot(shift, shift) < 0.000001) discard;
    ivec2 q = p + ivec2(floor(shift));
    vec2 f = fract(shift);
    vec3 a = mix(sampleScene(q, size, base.rgb), sampleScene(q + ivec2(1, 0), size, base.rgb), f.x);
    vec3 b = mix(sampleScene(q + ivec2(0, 1), size, base.rgb), sampleScene(q + ivec2(1), size, base.rgb), f.x);
    vec2 bloomUv = clamp((vec2(q) + f + 0.5) / vec2(size), 0.0, 1.0);
    vec3 glow = texture(bloomTex, bloomUv).rgb;
    pixel = presentColor(compressHighlight(mix(a, b, f.y) + bloomStrength * glow));
}
