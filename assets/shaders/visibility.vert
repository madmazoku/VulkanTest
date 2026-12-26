#version 450
#extension GL_GOOGLE_include_directive : require
#include "../../src/shared/shader_interface.h"

layout(location = 0) in vec2 a;
layout(location = 1) in vec2 b;

layout(push_constant) uniform MaskBlock { MaskData mask; };

// Edge-local coordinates in units of the distance limit. The fan is zero everywhere.
layout(location = 0) out vec2 edgePoint;
layout(location = 1) flat out float edgeLength;
layout(location = 2) flat out float reveal;

void main() {
    reveal = mask.parameters.z / mask.parameters.w;
    vec2 p;
    if (gl_VertexIndex < 3) {
        p = gl_VertexIndex == 0 ? mask.origin.xy : gl_VertexIndex == 1 ? a : b;
        edgePoint = vec2(0);
        edgeLength = 0.0;
    } else {
        const vec2 corners[] = vec2[](vec2(-1,-1), vec2(1,-1), vec2(1,1),
                                      vec2(-1,-1), vec2(1,1), vec2(-1,1));
        vec2 corner = corners[gl_VertexIndex - 3];
        float limit = mask.parameters.w;
        float len = length(b - a);
        vec2 along = len > 0.0 ? (b - a) / len : vec2(1,0);
        vec2 offset = corner * limit + vec2(corner.x > 0.0 ? len : 0.0, 0.0);
        p = a + mat2(along, vec2(-along.y, along.x)) * offset;
        edgePoint = offset / limit;
        edgeLength = len / limit;
    }
    gl_Position = vec4(2.0 * p * mask.parameters.xy, 0.0, 1.0);
}
