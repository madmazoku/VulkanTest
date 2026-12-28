#version 450
#extension GL_GOOGLE_include_directive : require
#include "../../src/shared/shader_interface.h"

layout(location = 0) out vec4 pixel;
layout(set = 0, binding = sourceBinding) uniform sampler2D source;
layout(push_constant) uniform ParamsBlock { BloomData params; };

void main() {
    vec2 uv = gl_FragCoord.xy * params.dstInvSize;
    vec2 o = params.srcTexel * params.tuning.x;
    // 9-tap tent filter (1-2-1 / 2-4-2 / 1-2-1), blended additively onto the next larger mip.
    vec3 sum = textureLod(source, uv + vec2(-o.x, -o.y), 0.0).rgb;
    sum += 2.0 * textureLod(source, uv + vec2( 0.0, -o.y), 0.0).rgb;
    sum += textureLod(source, uv + vec2( o.x, -o.y), 0.0).rgb;
    sum += 2.0 * textureLod(source, uv + vec2(-o.x,  0.0), 0.0).rgb;
    sum += 4.0 * textureLod(source, uv, 0.0).rgb;
    sum += 2.0 * textureLod(source, uv + vec2( o.x,  0.0), 0.0).rgb;
    sum += textureLod(source, uv + vec2(-o.x,  o.y), 0.0).rgb;
    sum += 2.0 * textureLod(source, uv + vec2( 0.0,  o.y), 0.0).rgb;
    sum += textureLod(source, uv + vec2( o.x,  o.y), 0.0).rgb;
    pixel = vec4(sum * (params.tuning.y / 16.0), 1.0);
}
