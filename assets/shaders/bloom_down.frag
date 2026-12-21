#version 450

layout(location = 0) out vec4 pixel;
layout(set = 0, binding = 0) uniform sampler2D source;
layout(push_constant) uniform Params {
    vec2 srcTexel;
    vec2 dstInvSize;
    float threshold;
    float knee;
} params;

vec3 safeSample(vec2 uv) {
    // Clamp extreme emission spikes so peak flare glyphs stay legible inside their bloom halo.
    return min(max(texture(source, uv).rgb, vec3(0.0)), vec3(4.5));
}

void main() {
    vec2 uv = gl_FragCoord.xy * params.dstInvSize;
    vec2 o = params.threshold > 0.0 ? params.srcTexel * 2.0 : params.srcTexel;
    // 5-tap Dual-Kawase downsample (center + 4 diagonal bilinear taps = 16-texel footprint).
    vec3 color = 0.5 * safeSample(uv);
    color += 0.125 * safeSample(uv + vec2(-o.x, -o.y));
    color += 0.125 * safeSample(uv + vec2( o.x, -o.y));
    color += 0.125 * safeSample(uv + vec2(-o.x,  o.y));
    color += 0.125 * safeSample(uv + vec2( o.x,  o.y));

    if (params.threshold > 0.0) {
        // Use max channel so saturated blue Start runes bloom equally with gold and lava.
        float peak = max(color.r, max(color.g, color.b));
        float soft = clamp(peak - params.threshold + params.knee, 0.0, 2.0 * params.knee);
        soft = (soft * soft) / (4.0 * params.knee + 1e-5);
        float weight = max(soft, peak - params.threshold) / max(peak, 1e-5);
        color *= weight;
    }
    pixel = vec4(color, 1.0);
}
