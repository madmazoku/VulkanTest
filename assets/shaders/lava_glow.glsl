// All parts of the emission sample one travelling heat wave in board coordinates.
float lavaHeat(vec2 xy) {
    float t = scene.seconds;
    float wave = 0.68 * sin(t * 2.35 - dot(xy, vec2(5.2, 2.6)) + 0.65 * sin(2.1 * xy.y))
               + 0.32 * sin(t * 1.63 + dot(xy, vec2(-2.7, 4.4)));
    return smoothstep(-0.68, 0.68, wave);
}

float impactGlow(vec2 xy) {
    if (scene.lavaFlash <= 0.0) return 0.0;
    // The falling ball hides the contact point. Start a hot front at its
    // silhouette and let it spread across the crust as the center cools.
    float remaining = scene.lavaFlash;
    float d = distance(xy, scene.lavaImpact) / scene.standardBallRadius;
    float front = 1.0 + 1.4 * (1.0 - remaining * remaining);
    float crest = exp2(-10.0 * (d - front) * (d - front));
    float pool = 1.0 - smoothstep(0.4, 2.8, d);
    return smoothstep(0.0, 0.8, remaining) * pool * (0.70 + 1.05 * crest);
}

vec4 crackLight(vec2 xy, vec2 uv, float aa) {
    float heat = lavaHeat(xy);
    float flash = impactGlow(xy);
    // Push hot molten cracks into HDR so thin lines survive the half-res bloom downsample.
    vec3 ember = mix(vec3(0.14, 0.003, 0.001), vec3(2.8, 0.36, 0.02), heat);
    if (uv.y < 0.0) {
        float d = abs(uv.x);
        float core = 1.0 - smoothstep(0.08, 0.16 + aa, d);
        float halo = exp2(-4.0 * d) * (1.0 - smoothstep(0.65, 1.0, d));
        return vec4(ember * core + vec3(0.20, 0.006, 0.002) * halo * halo * (0.12 + 0.88 * heat)
                    + vec3(0.45, 0.16, 0.017) * halo * flash, 1.0);
    }
    float height = mix(0.40, 1.0, heat);
    float fade = 1.0 - smoothstep(0.0, height, uv.y);
    float opacity = fade * fade * (0.14 + 0.66 * heat + 0.22 * flash);
    return vec4(ember + vec3(0.2, 0.12, 0.03) * flash, opacity * opacity);
}
