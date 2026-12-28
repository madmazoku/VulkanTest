#version 450
#extension GL_GOOGLE_include_directive : require
#include "../../src/shared/shader_interface.h"

layout(location = 0) out vec4 pixel;
layout(set = 0, binding = sourceBinding) uniform sampler2D source;
layout(push_constant) uniform ParamsBlock { BloomData params; };

vec3 safeSample(vec2 uv) {
    // Clamp extreme emission spikes so peak flare glyphs stay legible inside their bloom halo.
    return min(max(textureLod(source, uv, 0.0).rgb, vec3(0.0)), vec3(4.5));
}

void main() {
    float threshold = params.tuning.x, knee = params.tuning.y;
    vec2 uv = gl_FragCoord.xy * params.dstInvSize;
    vec2 o = threshold > 0.0 ? params.srcTexel * 2.0 : params.srcTexel;
    // 5-tap Dual-Kawase downsample (center + 4 diagonal bilinear taps = 16-texel footprint).
    vec3 color = 0.5 * safeSample(uv);
    color += 0.125 * safeSample(uv + vec2(-o.x, -o.y));
    color += 0.125 * safeSample(uv + vec2( o.x, -o.y));
    color += 0.125 * safeSample(uv + vec2(-o.x,  o.y));
    color += 0.125 * safeSample(uv + vec2( o.x,  o.y));

    if (threshold > 0.0) {
        // Use max channel so saturated blue Start runes bloom equally with gold and lava.
        float peak = max(color.r, max(color.g, color.b));
        float soft = clamp(peak - threshold + knee, 0.0, 2.0 * knee);
        soft = (soft * soft) / (4.0 * knee + 1e-5);
        float weight = max(soft, peak - threshold) / max(peak, 1e-5);
        color *= weight;
    }
    pixel = vec4(color, 1.0);
}
