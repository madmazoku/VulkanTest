#ifndef VULKANTEST_OPTICAL_MATERIAL_GLSL
#define VULKANTEST_OPTICAL_MATERIAL_GLSL

#include "board_bindings.glsl"

// All colors here are linear. Roughness is perceptual, independent of mass or friction.
const float sunIrradiance = 0.80;
const float dielectricF0 = 0.04;

struct OpticalMaterial {
    vec3 baseColor;
    float roughness;
    float metallic;
    vec3 emission;
};

// Room light stays fixed when the board tilts. The lower hemisphere is dimmer.
vec3 roomFill(vec3 normal, vec3 light) {
    float upper = 0.5 + 0.5 * dot(normal, scene.roomUp);
    vec3 hemisphere = mix(vec3(.022, .020, .020), vec3(.196, .234, .296), upper);
    vec3 side = light - scene.roomUp * dot(light, scene.roomUp);
    return max(hemisphere + .065 * dot(normal, side), vec3(0.0));
}

float fresnelWeight(float cosine) {
    float x = clamp(1.0 - cosine, 0.0, 1.0);
    return x * x * x * x * x;
}

// GGX distribution and height-correlated Smith visibility. The light strength
// is expressed as irradiance divided by pi, so pi cancels in both BRDF terms.
vec3 directLight(OpticalMaterial m, vec3 f0, vec3 n, vec3 l, vec3 v) {
    float nl = dot(n, l);
    if (nl <= 0.0) return vec3(0.0);
    float nv = max(dot(n, v), 0.001);
    vec3 h = (l + v) * inversesqrt(max(dot(l + v, l + v), 1e-8));
    float nh = clamp(dot(n, h), 0.0, 1.0);
    float alpha = max(m.roughness * m.roughness, 0.01);
    float a2 = alpha * alpha;
    float d = nh * nh * (a2 - 1.0) + 1.0;
    float distribution = a2 / (d * d);
    float visibility = 0.5 / (nl * sqrt(nv * nv * (1.0 - a2) + a2) +
                              nv * sqrt(nl * nl * (1.0 - a2) + a2));
    vec3 fresnel = mix(f0, vec3(1.0), fresnelWeight(dot(v, h)));
    vec3 diffuse = m.baseColor * (1.0 - m.metallic) * (1.0 - fresnel);
    return nl * (diffuse + fresnel * distribution * visibility);
}

struct IndirectLight {
    float occlusion;
    vec3 bounce;
};

vec3 shade(OpticalMaterial m, vec3 smoothNormal, vec3 n, vec3 light, vec3 eye,
           float directVisibility, IndirectLight indirect) {
    vec3 f0 = mix(vec3(dielectricF0), m.baseColor, m.metallic);
    // Approximate a broad environment with the same hemispheres as the diffuse fill.
    vec3 grazing = max(f0, vec3(1.0 - m.roughness));
    vec3 fresnel = mix(f0, grazing, fresnelWeight(dot(smoothNormal, eye)));
    vec3 diffuse = m.baseColor * (1.0 - m.metallic) * (1.0 - fresnel);
    vec3 reflected = reflect(-eye, smoothNormal);
    vec3 ambient = diffuse * roomFill(smoothNormal, light) + fresnel * roomFill(reflected, light);
    vec3 direct = vec3(0.0);
    if (directVisibility > 0.0)
        direct = directVisibility * sunIrradiance * directLight(m, f0, n, light, eye);
    return ambient * (1.0 - indirect.occlusion) + diffuse * indirect.bounce + direct + m.emission;
}

#endif
