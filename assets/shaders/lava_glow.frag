#version 450
#extension GL_GOOGLE_include_directive : require
#include "board_scene.glsl"
#include "board_inputs.glsl"
#include "lava_glow.glsl"
#include "fog.glsl"

vec4 crackLight(vec2 xy, vec2 uv, float aa) {
    float heat = lavaHeat(xy);
    float flash = impactGlow(xy);
    // Push hot molten cracks into HDR so thin lines survive the quarter-resolution bloom.
    vec3 ember = mix(vec3(0.14, 0.003, 0.001), vec3(2.8, 0.36, 0.02), heat);
    if (uv.y < 0.0) {
        float d = abs(uv.x);
        float core = 1.0 - smoothstep(0.08, 0.16 + aa, d);
        float halo = exp2(-4.0 * d) * (1.0 - smoothstep(0.65, 1.0, d));
        return vec4(ember * core + vec3(0.20, 0.006, 0.002) * halo * halo * (0.12 + 0.88 * heat)
                    + vec3(0.45, 0.16, 0.017) * halo * flash, 1.0);
    }
    float height = mix(0.40, 1.0, heat);
    float fade = 1.0 - smoothstep(0.0, height, uv.y);
    float opacity = fade * fade * (0.14 + 0.66 * heat + 0.22 * flash);
    return vec4(ember + vec3(0.2, 0.12, 0.03) * flash, opacity * opacity);
}

// Cracks of the lava and the haze above them, in the additive pass.
void main() {
    vec2 sight = sightAt(localPosition.xy);
    // The fog boundary can cross a quad. Take derivatives before any fragment exits.
    float aa = clamp(fwidth(materialPoint.x), 0.02, 0.5);
    if (sight.x + sight.y <= 0.0) {
        pixel = vec4(0.0);
        return;
    }
    vec4 glow = crackLight(localPosition.xy, materialPoint, aa);
    pixel = vec4(seenColor(glow.rgb, sight), glow.a);
}
