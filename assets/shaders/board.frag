#version 450

layout(location = 0) in vec3 localPosition;
layout(location = 1) in vec3 localDirection;
layout(location = 2) in vec3 worldPosition;
layout(location = 3) in vec3 worldNormal;
layout(location = 4) in float vertexOpacity;
layout(location = 5) in vec2 materialPoint;
layout(location = 0) out vec4 pixel;

layout(set = 0, binding = 0) uniform Scene {
    mat4 viewProjection;
    mat4 lightViewProjection;
    vec4 lightDirection; // World-space direction towards the light.
    vec4 eye;
    vec4 boardSize;
    vec4 boardUp;
    vec4 materialRegions[4]; // Center xy, radius z, surface chart w.
    vec4 regionAppearance[4]; // RGB tint or, when w is set, checkerboard.
} scene;
layout(set = 0, binding = 1) uniform sampler2DShadow shadowMap;

// options.x: 0 flat decal, 1 lit surface, 2 lit football, 3 lit checkerboard (options.y is the board surface chart).
// options.w: fraction of the full ring, clockwise from board north.
layout(push_constant) uniform Draw {
    mat4 model;
    vec4 color;
    vec4 options;
} draw;

// Each vertex of an icosahedron points at the center of a football pentagon.
const float a = 0.5257311;
const float b = 0.8506508;
const vec3 axes[12] = vec3[](
    vec3(0,a,b), vec3(0,a,-b), vec3(0,-a,b), vec3(0,-a,-b),
    vec3(a,b,0), vec3(a,-b,0), vec3(-a,b,0), vec3(-a,-b,0),
    vec3(b,0,a), vec3(b,0,-a), vec3(-b,0,a), vec3(-b,0,-a)
);

vec3 football(vec3 direction) {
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
    return mix(vec3(0.98, 0.96, 0.89), dark, outline);
}

vec3 checkerboard() {
    vec2 cells = max(vec2(1.0), round(scene.boardSize.xy));
    vec2 cell = floor((materialPoint / scene.boardSize.xy + 0.5) * cells);
    bool odd = mod(cell.x + cell.y, 2.0) > 0.5;
    return odd ? vec3(0.29, 0.48, 0.43) : vec3(0.39, 0.58, 0.51);
}

// Percentage-closer filtering over the 3x3 neighborhood of the light-space texel.
float lightVisibility(vec3 normal) {
    vec4 light = scene.lightViewProjection * vec4(worldPosition + normal * 0.008, 1.0);
    vec3 projected = light.xyz / light.w;
    vec3 coordinate = vec3(projected.xy * 0.5 + 0.5, projected.z);
    if (any(lessThan(coordinate.xy, vec2(0.0))) || any(greaterThan(coordinate.xy, vec2(1.0))) || coordinate.z > 1.0)
        return 1.0;
    vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
    float visible = 0.0;
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            visible += texture(shadowMap, vec3(coordinate.xy + vec2(x, y) * texel, coordinate.z));
    return visible / 9.0;
}

void main() {
    if (draw.options.w < 1.0) {
        // Keep both atan arguments defined at the cardinals.
        float y = localPosition.y;
        float angle = atan(localPosition.x, abs(y) < 1e-6 ? 1e-6 : y);
        if (fract(angle / 6.28318530718) > draw.options.w)
            discard;
    }
    float mode = draw.options.x;
    vec3 color = mode > 2.5 ? checkerboard()
               : mode > 1.5 ? football(normalize(localDirection))
               : draw.color.rgb;
    // Match BoardMesh::materialAt: the last matching region takes precedence.
    for (int i = scene.materialRegions.length() - 1; i >= 0; --i) {
        vec4 region = scene.materialRegions[i];
        if (region.w == draw.options.y && region.z > 0.0 &&
            distance(materialPoint, region.xy) <= region.z) {
            vec4 appearance = scene.regionAppearance[i];
            color = appearance.w > 0.5 ? checkerboard() : appearance.rgb;
            break;
        }
    }
    if (mode > 0.5) {
        vec3 normal = normalize(worldNormal);
        vec3 light = normalize(scene.lightDirection.xyz);
        float facing = max(0.0, dot(normal, light));
        float visible = facing > 0.0 ? lightVisibility(normal) : 1.0;
        // Ambient illumination fades down the open shaft.
        float boardHeight = dot(worldPosition, scene.boardUp.xyz);
        visible *= smoothstep(-0.22, 0.0, boardHeight);
        color *= mix(0.20, 1.0, smoothstep(-0.95, 0.0, boardHeight));
        float lit = facing * visible;
        color *= 0.40 + 0.60 * lit;
        if (mode > 1.5 && mode < 2.5) {
            vec3 toEye = normalize(scene.eye.xyz - worldPosition);
            float highlight = pow(max(0.0, dot(normal, normalize(light + toEye))), 48.0);
            float rim = pow(1.0 - max(0.0, dot(normal, toEye)), 3.0);
            color += vec3(0.32 * highlight * visible) + vec3(0.07, 0.10, 0.12) * rim;
        }
    }
    pixel = vec4(color, draw.color.a * vertexOpacity);
}
