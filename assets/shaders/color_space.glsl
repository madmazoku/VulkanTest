#ifndef VULKANTEST_COLOR_SPACE_GLSL
#define VULKANTEST_COLOR_SPACE_GLSL

// IEC sRGB transfer on RGB only. Visibility, coverage, and alpha are linear.
vec3 linearRgb(vec3 srgb) {
    srgb = max(srgb, vec3(0.0));
    return mix(pow((srgb + 0.055) / 1.055, vec3(2.4)), srgb / 12.92,
               lessThanEqual(srgb, vec3(0.04045)));
}

vec3 displayRgb(vec3 linear) {
    linear = max(linear, vec3(0.0));
    return mix(1.055 * pow(linear, vec3(1.0 / 2.4)) - 0.055, linear * 12.92,
               lessThanEqual(linear, vec3(0.0031308)));
}

// Fit bright reflections and bloom into the SDR output without clipping
// individual channels. Values below the shoulder retain their original exposure.
vec3 compressHighlight(vec3 color) {
    const float knee = 0.8;
    float peak = max(color.r, max(color.g, color.b));
    float excess = max(0.0, peak - knee);
    float mapped = knee + (1.0 - knee) * excess / (1.0 - knee + excess);
    return color * (peak > knee ? mapped / peak : 1.0);
}

#endif
