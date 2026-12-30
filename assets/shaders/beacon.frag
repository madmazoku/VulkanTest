#version 450
#extension GL_GOOGLE_include_directive : require
#include "board_scene.glsl"
#include "board_inputs.glsl"

// Translucent light column over an altar. The vertices of its base disk carry materialPoint.y = 1.
vec4 beaconBase(vec3 color, float lit) {
    // Radial glowing base core fills the centre so the beacon never reads as a hollow ring.
    float r = clamp(length(localPosition.xy), 0.0, 1.0);
    float core = pow(1.0 - r, 1.55);
    vec3 coreColor = mix(color, vec3(1.0), 0.30 * core * lit) * mix(1.08, 1.65, lit);
    float opacity = clamp(draw.color.a * core * 1.15, 0.0, 0.80);
    return vec4(coreColor, opacity);
}

// Soft-edged volumetric cone: readable in daylight and luminous in dark fog.
vec4 beaconBeam(vec3 color, float lit) {
    vec3 n = normalize(worldNormal);
    vec3 v = normalize(scene.eye - worldPosition);
    vec3 axis = normalize(mat3(draw.model) * vec3(0.0, 0.0, 1.0));
    float topDown = abs(dot(axis, v));
    float edge = smoothstep(0.0, 0.55, abs(dot(n, v)));
    float radial = edge * (1.0 - 0.65 * smoothstep(0.72, 0.98, topDown));
    float h = clamp(localPosition.z, 0.0, 1.0);
    float hFade = smoothstep(0.0, 0.05, h) * pow(1.0 - h, 1.05);
    vec3 beamColor = mix(color, vec3(1.0), 0.18 * radial * lit) * mix(1.08, 1.55, lit);
    float opacity = clamp(draw.color.a * radial * hFade * 1.15, 0.0, 0.78);
    return vec4(beamColor, opacity);
}

void main() {
    float lit = clamp(draw.progress, 0.0, 1.0);
    pixel = materialPoint.y > 0.5 ? beaconBase(draw.color.rgb, lit) : beaconBeam(draw.color.rgb, lit);
}
