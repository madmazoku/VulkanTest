#version 450
#extension GL_GOOGLE_include_directive : require
#include "../../src/shared/shader_interface.h"

layout(location = 0) in vec2 edgePoint;
layout(location = 1) flat in float edgeLength;
layout(location = 2) flat in float reveal;
layout(location = 0) out vec2 mask;

void main() {
    // Clamp to the finite segment, including its two endpoints. MIN combines all edges.
    vec2 closest = vec2(clamp(edgePoint.x, 0.0, edgeLength), 0.0);
    float d = min(length(edgePoint - closest), 1.0);
    // A soft edge starts with a proportionally weaker memory. MIN retains
    // the strongest observation, so repeated glimpses never accumulate light.
    float strength = 1.0 - smoothstep(reveal, 1.0, d);
    float age = -log2(max(strength, 1.0 / 256.0)) * (float(fogStepsPerHalfLife) / float(fogExpiredAge));
    mask = vec2(d, min(age, 1.0));
}
