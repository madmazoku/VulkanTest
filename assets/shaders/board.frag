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
    vec4 floorFinish; // Rolling resistance of smooth/rough floor, pattern enabled, reserved.
    vec4 materialRegions[4]; // Center xy, radius z, surface chart w.
    vec4 regionAppearance[4]; // RGB tint, w selects plain (0), smooth (1) or rough (2) checkerboard.
} scene;
layout(set = 0, binding = 1) uniform sampler2DShadow shadowMap;

// The CPU bakes this field once per layout. BoardMesh::materialAt samples the same
// 32x32 signed lattice, using the same coordinates, bilinear interpolation and zero contour.
layout(std140, set = 0, binding = 2) uniform FloorPattern {
    vec4 packedSamples[256];
} pattern;

float node(ivec2 p) {
    int i = p.y * 32 + p.x;
    return pattern.packedSamples[i / 4][i % 4];
}

bool roughAt(vec2 p) {
    vec2 grid = clamp(p / scene.boardSize.xy + 0.5, 0.0, 1.0) * 31.0;
    ivec2 cell = min(ivec2(grid), ivec2(30));
    vec2 f = grid - vec2(cell);
    return mix(mix(node(cell), node(cell + ivec2(1, 0)), f.x),
               mix(node(cell + ivec2(0, 1)), node(cell + ivec2(1)), f.x), f.y) > 0.0;
}

// Analytic gradient of a stationary, smoothly interpolated grain height field.
float grainHeight(ivec2 p) {
    uvec2 v = uvec2(p);
    uint h = v.x * 1597334677u ^ v.y * 3812015801u;
    h = (h ^ (h >> 16)) * 2246822519u;
    h = (h ^ (h >> 13)) * 3266489917u;
    h ^= h >> 16;
    return float(h >> 8) / 16777216.0;
}

vec2 grainSlope(vec2 p) {
    ivec2 cell = ivec2(floor(p));
    vec2 f = fract(p);
    vec2 t = f * f * (3.0 - 2.0 * f);
    float a = grainHeight(cell), b = grainHeight(cell + ivec2(1, 0));
    float c = grainHeight(cell + ivec2(0, 1)), d = grainHeight(cell + ivec2(1));
    return 6.0 * f * (1.0 - f) * vec2(mix(b-a, d-c, t.y), mix(c-a, d-b, t.x));
}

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
    float finish = mode > 2.5 ? 1.0 : 0.0;
    if (finish > 0.5 && scene.floorFinish.z > 0.5 && roughAt(materialPoint))
        finish = 2.0;
    // Derivatives are evaluated before per-pixel material selection to filter subpixel grain.
    vec2 footprint = fwidth(materialPoint);
    // Match BoardMesh::materialAt: the last matching region takes precedence.
    for (int i = scene.materialRegions.length() - 1; i >= 0; --i) {
        vec4 region = scene.materialRegions[i];
        if (region.w == draw.options.y && region.z > 0.0 &&
            distance(materialPoint, region.xy) <= region.z) {
            vec4 appearance = scene.regionAppearance[i];
            finish = appearance.w;
            color = finish > 0.5 ? checkerboard() : appearance.rgb;
            break;
        }
    }
    if (mode > 0.5) {
        vec3 normal = normalize(worldNormal);
        vec3 light = normalize(scene.lightDirection.xyz);
        float visible = dot(normal, light) > 0.0 ? lightVisibility(normal) : 0.0;
        float roughness = 0.0;
        if (finish > 0.5) {
            float resistance = finish > 1.5 ? scene.floorFinish.y : scene.floorFinish.x;
            roughness = smoothstep(0.0, 0.15, resistance);
            // Blend grain at two orientations to avoid embossing the sampling grid into the floor.
            const mat2 turn = mat2(0.8, 0.6, -0.6, 0.8);
            float pixelWidth = max(footprint.x, footprint.y);
            vec2 resolved = 1.0 - smoothstep(vec2(0.35), vec2(1.0), pixelWidth * vec2(19.0, 29.0));
            vec2 slope = roughness * (0.78 * resolved.x * grainSlope(materialPoint * 19.0)
                       + 0.44 * resolved.y * transpose(turn) * grainSlope(turn * materialPoint * 29.0));
            vec3 perturbation = vec3(slope, 0);
            if (draw.options.y == 1.0 || draw.options.y == 2.0) perturbation = vec3(0, slope);
            if (draw.options.y == 3.0 || draw.options.y == 4.0) perturbation = vec3(slope.x, 0, slope.y);
            normal = normalize(normal - mat3(draw.model) * perturbation);
            // Diffuse finish remains legible at overview zoom, after fine grain filters away.
            float luminance = dot(color, vec3(0.21, 0.72, 0.07));
            color = mix(color, vec3(luminance), 0.24 * roughness) * (1.0 - 0.17 * roughness);
        }
        float facing = max(0.0, dot(normal, light));
        // Ambient illumination fades down the open shaft.
        float boardHeight = dot(worldPosition, scene.boardUp.xyz);
        visible *= smoothstep(-0.22, 0.0, boardHeight);
        color *= mix(0.20, 1.0, smoothstep(-0.95, 0.0, boardHeight));
        float lit = facing * visible;
        color *= 0.40 + 0.60 * lit;
        if (finish > 0.5) {
            vec3 halfDirection = normalize(light + normalize(scene.eye.xyz - worldPosition));
            float gloss = pow(max(0.0, dot(normal, halfDirection)), mix(58.0, 7.0, roughness));
            color += vec3(mix(0.16, 0.035, roughness) * gloss * visible);
        }
        if (mode > 1.5 && mode < 2.5) {
            vec3 toEye = normalize(scene.eye.xyz - worldPosition);
            float highlight = pow(max(0.0, dot(normal, normalize(light + toEye))), 48.0);
            float rim = pow(1.0 - max(0.0, dot(normal, toEye)), 3.0);
            color += vec3(0.32 * highlight * visible) + vec3(0.07, 0.10, 0.12) * rim;
        }
    }
    pixel = vec4(color, draw.color.a * vertexOpacity);
}
