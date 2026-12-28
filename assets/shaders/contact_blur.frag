#version 450
#extension GL_GOOGLE_include_directive : require
#include "../../src/shared/shader_interface.h"

layout(set = 0, binding = sourceBinding) uniform sampler2D source;
layout(push_constant) uniform Blur { vec2 axis; } blur;
layout(location = 0) out vec4 filtered;

void main() {
    vec2 texel = 1.0 / vec2(textureSize(source, 0));
    vec2 uv = gl_FragCoord.xy * texel;
    // Symmetric Gaussian, sigma = 4 texels. Linear sampling combines adjacent taps.
    vec4 sum = textureLod(source, uv, 0.0);
    float total = 1.0;
    for (int i = 1; i < 12; i += 2) {
        vec2 x = vec2(i, i + 1);
        vec2 w = exp(-x * x / 32.0);
        float weight = w.x + w.y;
        vec2 d = blur.axis * texel * (float(i) + w.y / weight);
        sum += weight * (textureLod(source, uv - d, 0.0) + textureLod(source, uv + d, 0.0));
        total += 2.0 * weight;
    }
    filtered = sum / total;
}
