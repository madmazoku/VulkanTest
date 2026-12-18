// Evaluate only incoming light at a secondary point. Never read the receiver's
// bounce here: this is a single diffuse reflection, with no temporal feedback.
layout(set = 0, binding = 1) uniform sampler2DShadow shadowMap;
layout(set = 0, binding = 5) uniform sampler2D contactMap;

vec2 boardUV(vec2 p) {
    return p * scene.contact.x + 0.5;
}

float groundHeight(vec4 field) {
    return scene.contact.y * (field.g - field.b) / max(field.a, 0.01);
}

float ballContact(vec3 p, vec3 n, vec4 field) {
    float height = abs(p.z - groundHeight(field)) / scene.ball.w;
    float foot = 1.0 - smoothstep(0.2, 1.65, height);
    float rim = smoothstep(0.0, scene.ball.w, scene.contact.y - p.z);
    float ground = field.a * max(-n.z, 0.0) * foot;
    return min(0.75, 0.85 * field.r * rim + 0.65 * ground);
}

vec3 diffuseSource(vec3 p, vec3 n, vec3 albedo, float blocked) {
    mat3 board = transpose(mat3(scene.worldToBoard));
    vec3 normal = board * n;
    vec3 light = scene.lightDirection.xyz;
    float nl = max(0.0, dot(normal, light));
    float direct = 0.0;
    if (nl > 0.0) {
        // Secondary patches use one comparison, with the same normal bias as the direct pass.
        vec3 point = board * p + normal * (0.32 * scene.shadow.x);
        vec3 clip = (scene.lightViewProjection * vec4(point, 1.0)).xyz;
        // A shadow map fits the visible receivers. Fade the direct term at its
        // edge instead of clamping a distant patch to an unrelated shadow.
        float edge = max(abs(clip.x), abs(clip.y));
        float covered = 1.0 - smoothstep(0.94, 1.0, edge);
        direct = sunIrradiance * nl * covered *
                 textureLod(shadowMap, vec3(clip.xy * 0.5 + 0.5, clip.z), 0.0);
    }
    return (1.0 - dielectricF0) * albedo * (roomFill(normal, light) * (1.0 - blocked) + direct);
}
