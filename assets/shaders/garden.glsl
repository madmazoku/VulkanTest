// Layers match tools/bake_turf.py. Lawn, tips, clover and leaf bends (0..3),
// two 2x2 flower atlases (4..5) and their paired XY bends (6).
layout(set = 0, binding = 9) uniform sampler2DArray garden;

const mat2 patchTurn = mat2(0.8, 0.6, -0.6, 0.8);

// Direct and reflected light share the slow patch color. The two scales and
// different axes keep the grass from repeating at every blade tile.
vec3 turfColor(vec2 point) {
    vec2 p = point + pattern.gardenTransform.xy;
    float broad = textureLod(garden, vec3(patchTurn * p / 10.7, 0.0), 4.0).g;
    float tufts = textureLod(garden, vec3(p / 4.7, 0.0), 3.0).g;
    float warmth = clamp(broad + 0.36 * (tufts - 0.5), 0.0, 1.0);
    return mix(vec3(0.049, 0.205, 0.067), vec3(0.193, 0.408, 0.076), warmth);
}

vec4 grassBlades(vec2 point, vec2 dx, vec2 dy) {
    const float tile = 3.2;
    vec2 uv = (point + pattern.gardenTransform.xy) / tile;
    return textureGrad(garden, vec3(uv, 0.0), dx / tile, dy / tile);
}

// Project an eye or light ray up through the short lawn. Limit grazing
// projections so the raised plants stay inside their own atlas cell.
vec3 gardenRay(vec3 ray, vec3 n) {
    return ray / max(0.8, dot(n, ray));
}

struct GardenLight {
    vec2 transmission; // Direct light and diffuse room fill, respectively.
    float height;      // Height of the visible part above the ground, in board units.
};

// The covered part receives light above this layer. Only exposed lower
// surfaces receive its shadow. Filtering alpha smooths the silhouette.
void coverSurface(inout GardenLight field, float height, float alpha, vec2 blocked) {
    field.transmission = mix(field.transmission * (1.0 - blocked), vec2(1.0), alpha);
    field.height = mix(field.height, height, alpha);
}

// Draw a second, sparse set of blades above the close-cut base. Its shadow
// follows the room light while the tips move relative to the roots with tilt.
void bladeTips(inout vec3 color, inout vec3 normal, inout GardenLight field,
               vec2 point, mat2 pixelSize, vec2 viewRay, vec2 sunRay, float lift) {
    const float tile = 4.2;
    float height = scene.boardSize.z * 0.09 * lift;
    vec2 base = point + pattern.gardenTransform.xy;
    mat2 grad = pixelSize / tile;
    vec4 blade = textureGrad(garden, vec3((base + height * viewRay) / tile, 1.0), grad[0], grad[1]);
    float shadow = textureGrad(garden, vec3((base + height * sunRay) / tile, 1.0),
                               grad[0] * 1.4, grad[1] * 1.4).a;
    coverSurface(field, height, blade.a, vec2(0.47 * lift * shadow, 0.0));
    color *= 1.0 - 0.72 * blade.a + vec3(1.55, 1.59, 1.03) * blade.b;
    vec2 bend = (blade.rg * 255.0 - 128.0) / 127.0;
    normal = normalize(normal + mat3(draw.model) * vec3(lift * bend, 0.0));
}

// At eight texels per stamp the outermost centres are 7/16 from its centre.
// Clamp there so even the shadow lookup stays within the transparent gutter.
vec4 stamp(float layer, vec3 slot, vec2 local, mat2 grad) {
    vec2 uv = slot.xy + clamp(local, -0.4375, 0.4375) * slot.z;
    return textureGrad(garden, vec3(uv, layer), grad[0] * slot.z, grad[1] * slot.z);
}

// Fraction of the sky blocked by a layer above the receiver. A wider cone
// reaches taller plants. Filter their coverage in board space, independent
// of the sun direction. Keep at least eight texels across a stamp.
float skyCover(float layer, vec3 slot, vec2 receiver, float height, float footprint) {
    float width = min(0.125, max(footprint, 2.0 * height));
    return stamp(layer, slot, receiver, mat2(width)).a;
}

void plantGroups(inout vec3 color, inout vec3 normal, inout GardenLight field,
                  vec2 point, mat2 pixelSize, vec3 ground, vec2 viewRay, vec2 sunRay, float lift) {
    // GardenGrid has already rejected whole groups near walls and material edges.
    vec2 axis = pattern.gardenTransform.zw;
    mat2 grid = mat2(axis, vec2(-axis.y, axis.x));
    vec2 cell = floor(grid * (point + pattern.gardenTransform.xy));
    ivec2 index = ivec2(cell) - pattern.gardenBounds.xy;
    ivec2 count = pattern.gardenBounds.zw;
    if (any(lessThan(index, ivec2(0))) || any(greaterThanEqual(index, count))) return;
    vec4 group = pattern.groups[index.y * count.x + index.x];
    float width = group.z;
    if (width <= 0.0) return;
    vec2 relative = (point - group.xy) / width;
    if (dot(relative, relative) > 0.48 * 0.48) return;
    uint bits = uint(group.w);
    float density = textureLod(garden, vec3((cell + 0.5) / 13.7, 0.0), 4.0).g;
    if (float(bits >> 8) / 256.0 > 0.17 + 0.77 * density) return;
    float footprint = max(length(pixelSize[0]), length(pixelSize[1])) / width;
    if (footprint >= 1.0 / 8.0) return;
    float cover = 1.0 - smoothstep(1.0 / 16.0, 1.0 / 8.0, footprint);
    for (int i = 0; i < scene.markers.length(); ++i) {
        vec3 pad = scene.markers[i].xyz;
        if (pad.z > 0.0)
            cover = min(cover, smoothstep(1.12, 1.54, distance(point, pad.xy) / pad.z));
    }
    if (cover <= 0.0) return;

    float angle = float((bits >> 4) & 15u) * 0.39269908;
    float c = cos(angle), s = sin(angle);
    mat2 turn = mat2(c, s, -s, c);
    mat2 toAtlas = turn * patchTurn;
    mat2 grad = toAtlas * pixelSize / width;
    vec2 local = toAtlas * relative;
    vec3 slot = vec3((vec2(bits & 3u, (bits >> 2) & 3u) + 0.5) * 0.25, 0.25);

    // Heights in fractions of the group's width. Keep the contact shadows
    // on the receiving surface and do not shade a layer with its own mask.
    vec2 view = toAtlas * viewRay * lift;
    vec2 sun = toAtlas * sunRay * lift;
    const float leafHeight = 0.036;
    const float headHeight = 0.080;
    vec2 leafUV = local + leafHeight * view;
    vec4 plant = stamp(2.0, slot, leafUV, grad);
    vec2 bend = stamp(3.0, slot, leafUV, grad).rg * 255.0 - 128.0;
    // Blur cast shadows slightly without reaching neighbouring stamps.
    mat2 shadowGrad = grad * min(1.5, 0.125 / max(footprint, 0.001));
    float shadow = stamp(2.0, slot, local + leafHeight * sun, shadowGrad).a;
    float sky = skyCover(2.0, slot, local, leafHeight * lift, footprint);
    coverSurface(field, leafHeight * width * lift, plant.a * cover,
                 lift * cover * vec2(0.62 * shadow, 0.72 * sky));
    if ((bits & 8u) != 0u) {
        // Four flowering groups per page. Each gets twice the resolution of its leaves.
        uint page = (bits >> 2) & 1u;
        float layer = 4.0 + float(page);
        vec3 head = vec3((vec2(bits & 1u, (bits >> 1) & 1u) + 0.5) * 0.5, 0.5);
        vec2 flowerUV = local + headHeight * view;
        vec4 flower = stamp(layer, head, flowerUV, grad);
        vec4 curls = stamp(6.0, head, flowerUV, grad);
        vec2 curl = (page == 0u ? curls.rg : curls.ba) * 255.0 - 128.0;
        // A flower can shade either the lawn or a leaf closer to its head.
        vec2 receiver = mix(local, leafUV, plant.a);
        float gap = headHeight - plant.a * leafHeight;
        shadow = stamp(layer, head, receiver + gap * sun, shadowGrad).a;
        sky = skyCover(layer, head, receiver, gap * lift, footprint);
        coverSurface(field, headHeight * width * lift, flower.a * cover,
                     lift * cover * vec2(0.75 * shadow, 0.85 * sky));
        plant = plant * (1.0 - flower.a) + flower;
        bend = bend * (1.0 - flower.a) + curl;
    }
    color = color * (1.0 - cover * plant.a) + cover * plant.rgb;
    vec2 slope = transpose(toAtlas) * bend * (lift * cover / 105.0);
    normal = normalize(mix(normal, ground, plant.a * cover) + mat3(draw.model) * vec3(slope, 0.0));
}
