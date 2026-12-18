// Each vertex of an icosahedron points at the center of a football pentagon.
const float a = 0.5257311;
const float b = 0.8506508;
const vec3 axes[12] = vec3[](
    vec3(0,a,b), vec3(0,a,-b), vec3(0,-a,b), vec3(0,-a,-b),
    vec3(a,b,0), vec3(a,-b,0), vec3(-a,b,0), vec3(-a,-b,0),
    vec3(b,0,a), vec3(b,0,-a), vec3(-b,0,a), vec3(-b,0,-a)
);

vec3 football(vec3 direction) {
    if (scene.ballPaint.w == 0.0) return scene.ballPaint.rgb;
    int panel = 0;
    float facing = -1.0;
    for (int i = 0; i < 12; ++i) {
        float candidate = dot(axes[i], direction);
        if (candidate > facing) {
            panel = i;
            facing = candidate;
        }
    }
    vec3 center = axes[panel];
    float edge = -1.0;
    for (int i = 0; i < 12; ++i) {
        const float neighbor = 0.4472136;
        if (abs(dot(axes[i], center) - neighbor) < 0.01) {
            vec3 tangent = (axes[i] - neighbor * center) / 0.8944272;
            edge = max(edge, dot(direction, tangent));
        }
    }
    float boundary = edge - 0.246 * facing;
    float outline = 1.0 - smoothstep(-0.007, 0.007, boundary);
    vec3 dark = panel == 0 ? vec3(0.05, 0.58, 0.72) : vec3(0.055, 0.08, 0.115);
    return mix(scene.ballPaint.rgb, linearRgb(dark), outline);
}
