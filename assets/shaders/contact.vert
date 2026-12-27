#version 450
#extension GL_GOOGLE_include_directive : require
#include "../../src/shared/shader_interface.h"

layout(location = 0) in vec3 position;
layout(push_constant) uniform Projection { ContactData map; };
layout(location = 0) out vec4 field;

void main() {
    float h = position.z / map.wallHeight;
    // Clip away wall fillets so only the solid wall footprint contributes.
    float depth = map.wall > 0.0 ? h - 0.5 : 0.5;
    gl_Position = vec4(2.0 * position.xy * map.inverseSpan, depth, 1.0);
    // RGB = wall coverage and signed elevation split across two UNORM channels.
    // Alpha counts open floor samples. Holes and the space outside the board stay empty.
    field = map.wall > 0.0 ? vec4(1, 0, 0, 0) : vec4(0, max(h, 0.0), max(-h, 0.0), 1);
}
