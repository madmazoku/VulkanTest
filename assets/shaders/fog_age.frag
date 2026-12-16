#version 450

layout(push_constant) uniform Fade { layout(offset = 24) float increment; } fade;
layout(location = 0) out vec2 delta;

void main() {
    // Saturating ADD resets the old distance and ages the remembered view.
    delta = vec2(1.0, fade.increment);
}
