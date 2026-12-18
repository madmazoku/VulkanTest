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
