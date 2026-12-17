#version 450

layout(location = 0) out vec4 pixel;
layout(set = 0, binding = 0) uniform sampler2D scene;
layout(push_constant) uniform Heat {
    mat3 clipToFloor;
    float seconds;
    float pixels;
} heat;

// Two scales of moving air, evaluated in board units on the plane of the pit mouth.
vec2 refraction(vec2 p, float t) {
    vec2 eddies = sin(vec2(8.2 * p.x + 3.5 * p.y, 6.7 * p.y - 4.4 * p.x) + vec2(2.0, -2.6) * t);
    vec2 broad = sin(vec2(13.0 * p.y, 11.0 * p.x) + 1.8 * eddies + vec2(-4.6, 3.4) * t);
    vec2 fine = sin(vec2(26.0 * p.y + 9.0 * p.x, 24.0 * p.x - 13.0 * p.y)
                    + 1.5 * broad.yx + vec2(-7.4, 6.2) * t);
    return 0.70 * broad + 0.30 * fine;
}

// Reject each tap outside the hot part of the shaft before bilinear interpolation.
// A displaced sample must never pull the ball, a wall or the hidden sky into the pit.
vec3 samplePit(ivec2 p, ivec2 size, vec3 original) {
    vec4 tap = texelFetch(scene, clamp(p, ivec2(0), size - 1), 0);
    return mix(original, tap.rgb, smoothstep(0.0, 0.35, tap.a));
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec4 base = texelFetch(scene, p, 0);
    pixel = vec4(base.rgb, 1.0);
    if (base.a == 0.0 || heat.pixels == 0.0) return;

    ivec2 size = textureSize(scene, 0);
    vec2 clip = 2.0 * gl_FragCoord.xy / vec2(size) - 1.0;
    vec3 plane = heat.clipToFloor * vec3(clip, 1.0);
    vec2 shift = refraction(plane.xy / plane.z, heat.seconds) * (heat.pixels * base.a);
    ivec2 q = p + ivec2(floor(shift));
    vec2 f = fract(shift);
    vec3 a = mix(samplePit(q, size, base.rgb), samplePit(q + ivec2(1, 0), size, base.rgb), f.x);
    vec3 b = mix(samplePit(q + ivec2(0, 1), size, base.rgb), samplePit(q + ivec2(1), size, base.rgb), f.x);
    pixel.rgb = mix(a, b, f.y);
}
