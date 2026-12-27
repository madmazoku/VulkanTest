layout(set = 0, binding = sightMaskBinding) uniform sampler2D sightMask;

// Every surface in the same board-space column shares one fog transition.
vec2 sightAt(vec2 p) {
    vec2 field = textureLod(sightMask, p * scene.sight.scale + 0.5, 0.0).rg;
    float direct = 1.0 - smoothstep(scene.sight.wallHalfWidth, scene.sight.reach, field.r * scene.sight.reach);
    // FogClock advances by 32 UNORM steps per half-life. 255 means unexplored or expired.
    float memory = field.g < 1.0 ? exp2(-field.g * (255.0 / 32.0)) : 0.0;
    // Only the part no longer in sight contributes to the dim, cool silhouette.
    return vec2(direct, 0.23 * max(memory - direct, 0.0));
}

// The additive pass uses the same weights without adding the sky a second time.
vec3 seenColor(vec3 color, vec2 sight) {
    float grey = dot(color, vec3(0.21, 0.72, 0.07));
    vec3 faded = mix(color, grey * vec3(0.76, 0.87, 1.0), 0.68);
    return color * sight.x + faded * sight.y;
}
