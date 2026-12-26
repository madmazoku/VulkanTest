#version 450
#extension GL_GOOGLE_include_directive : require
#include "../../src/shared/shader_interface.h"

layout(push_constant) uniform Fade { layout(offset = fogAgeOffset) float increment; } fade;
layout(location = 0) out vec2 delta;

void main() {
    // Saturating ADD resets the old distance and ages the remembered view.
    delta = vec2(1.0, fade.increment);
}
