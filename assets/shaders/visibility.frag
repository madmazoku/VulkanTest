#version 450

layout(location = 0) in vec2 edgePoint;
layout(location = 1) flat in float edgeLength;
layout(location = 0) out float mask;

void main() {
    // Clamp to the finite segment, including its two endpoints. MIN combines all edges.
    vec2 closest = vec2(clamp(edgePoint.x, 0.0, edgeLength), 0.0);
    mask = min(length(edgePoint - closest), 1.0);
}
