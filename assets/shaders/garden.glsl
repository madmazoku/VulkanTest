#ifndef VULKANTEST_GARDEN_GLSL
#define VULKANTEST_GARDEN_GLSL

#include "board_scene.glsl"
#include "board_inputs.glsl"

// See src/shared/texture_layers.h and src/shared/shader_interface.h for layouts.

// The coarseness of a ground material, from 0 to 1, as a roughness for the highlights.
float groundRoughness(float coarseness) { return mix(0.52, 0.91, coarseness); }

const mat2 patchTurn = mat2(0.8, 0.6, -0.6, 0.8);

// Direct and reflected light share the slow patch color. The two scales and
// different axes keep the grass from repeating at every blade tile.
vec3 turfColor(vec2 point) {
    vec2 p = point + gardenGrid.header.transform.xy;
    float broad = textureLod(garden, vec3(patchTurn * p / 10.7, lawnLayer), 4.0).g;
    float tufts = textureLod(garden, vec3(p / 4.7, lawnLayer), 3.0).g;
    float warmth = clamp(broad + 0.36 * (tufts - 0.5), 0.0, 1.0);
    return mix(vec3(0.049, 0.205, 0.067), vec3(0.193, 0.408, 0.076), warmth);
}

vec4 grassBlades(vec2 point, vec2 dx, vec2 dy) {
    const float tile = 3.2;
    vec2 uv = (point + gardenGrid.header.transform.xy) / tile;
    return textureGrad(garden, vec3(uv, lawnLayer), dx / tile, dy / tile);
}

struct SurfacePaint {
    vec3 color;
    vec2 slope;
    float roughness;
    float lawn;
    float pebble;
};

// The rounded base carries a single earth finish between either floor and either
// wall. Use the profile weight so that a hillside cannot lift it off the ground.
void bankPaint(inout SurfacePaint paint, float footprint) {
    float rise = 1.0 - vertexOpacity;
    // Continue the texture around the curve where the XY projection flattens.
    vec2 p = localPosition.xy + gardenGrid.header.transform.xy - 0.065 * rise * localDirection.xy;
    float texels = float(textureSize(garden, 0).x);
    float lod = log2(max(footprint * texels, 0.001));
    vec4 chips = textureLod(garden, vec3(patchTurn * p, crushedStoneLayer), lod);
    const float soilTile = 2.8;
    vec2 soil = textureLod(garden, vec3(p / soilTile, stoneGrainLayer), lod - log2(soilTile)).rg - 0.5;
    // The end of the garden varies along the bank. Retain any whole gravel
    // pebble that passed the centre clearance test, including its glass glint.
    float settled = smoothstep(-0.25, 0.23, soil.x + 0.62 * soil.y);
    // Leave the very foot of the profile identical to the floor it overlaps.
    float width = mix(0.32, 0.05, settled);
    float amount = smoothstep(0.01, width, rise) * (1.0 - paint.pebble);
    // Small patches of chips show through where the topsoil is thin.
    float exposed = smoothstep(-0.19, 0.17, soil.y - 0.28 * soil.x);
    vec3 earth = mix(vec3(0.18, 0.115, 0.070), vec3(0.355, 0.305, 0.245), chips.g * exposed);
    earth *= (chips.r * 255.0 / 128.0) * (1.0 + 0.36 * soil.x + 0.18 * soil.y);
    paint.color = mix(paint.color, earth, amount);
    paint.roughness = mix(paint.roughness, 0.94, amount);
    vec2 slope = transpose(patchTurn) * (chips.ba * 255.0 - 128.0) / 104.0;
    paint.slope = mix(paint.slope, slope * mix(0.35, 1.0, exposed), amount);
    paint.lawn *= 1.0 - amount;
}

// The largest stone fits in 16 texels of the 512-texel tile.
float gravelScale() {
    return 1.0 / (32.0 * scene.gravelRadius);
}

vec2 gravelUV(vec2 point) {
    return patchTurn * (point + gardenGrid.header.transform.xy) * gravelScale();
}

// Addressing is independent of the camera footprint. Only the colour, relief
// and silhouette are filtered. Wrapped texels still name the same board point.
vec2 stoneCenter(vec2 point, out vec2 soilSlope) {
    int side = textureSize(garden, 0).x;
    ivec2 texel = ivec2(floor(gravelUV(point) * float(side)));
    ivec2 wrapped = texel & ivec2(side - 1);
    vec4 data = round(texelFetch(garden, ivec3(wrapped, gravelPlacementLayer), 0) * 255.0) - 128.0;
    soilSlope = data.ba;
    vec2 center = vec2(texel) + 0.5 + 0.25 * data.rg;
    return transpose(patchTurn) * center / (float(side) * gravelScale()) - gardenGrid.header.transform.xy;
}

// Direct light reads the fine relief. Bounce light only needs the broad
// reflected color, filtered over many stones rather than a single glint.
SurfacePaint gardenPaint(vec2 point, float edge, mat2 grad, bool detail,
                         bool keepStone, MaterialLook lawn, MaterialLook gravel, vec2 soilSlope) {
    SurfacePaint paint = SurfacePaint(vec3(0), vec2(0), 0.0, 0.0, 0.0);
    if (edge < 1.0) {
        float coarseness = lawn.coarseness;
        paint.color = turfColor(point);
        if (detail) {
            vec4 grass = grassBlades(point, grad[0], grad[1]);
            paint.color *= 1.0 + vec3(1.66, 1.24, 0.62) * (grass.r - 0.5) + 0.16 * (grass.g - 0.5);
            paint.slope = (grass.ba - 0.5) * mix(0.20, 3.75, coarseness);
        }
        float luminance = dot(paint.color, vec3(0.21, 0.72, 0.07));
        paint.color = mix(paint.color, luminance * vec3(1.05, 0.79, 0.51), 0.78 * coarseness) *
            (1.0 - 0.44 * coarseness);
        paint.roughness = groundRoughness(coarseness);
        paint.lawn = 1.0;
    }
    if (edge > -1.0 || keepStone) {
        vec2 uv = gravelUV(point);
        float weight = smoothstep(-1.0, 1.0, edge);
        vec4 stones;
        vec2 slope = vec2(0);
        if (detail) {
            mat2 footprint = patchTurn * grad * gravelScale();
            vec4 relief = textureGrad(garden, vec3(uv, gravelReliefLayer), footprint[0], footprint[1]);
            if (keepStone) {
                stones = textureGrad(garden, vec3(uv, gravelLayer), footprint[0], footprint[1]);
                stones.rgb *= mix(vec3(1.0), gravel.color, relief.b);
                // An opaque pebble masks the lawn completely, including raised tips.
                weight = mix(weight, 1.0, relief.b);
                paint.pebble = relief.b;
                slope = relief.rg * 255.0 - 128.0;
            } else {
                // Expose bare earth without the rejected stone's outline or highlight.
                // Alpha stores round(128 * tone) in UNORM, so recover tone explicitly.
                float soilTone = relief.a * (255.0 / 128.0);
                stones = vec4((vec3(50, 31, 18) / 255.0) * soilTone, 0.0);
                slope = soilSlope;
            }
            slope = transpose(patchTurn) * slope / 104.0;
        } else {
            stones = textureLod(garden, vec3(uv, gravelLayer), 6.0);
            stones.rgb *= gravel.color;
        }
        float coarseness = gravel.coarseness;
        // The glass is a smoother dielectric under the same light and shadows.
        float roughness = mix(groundRoughness(coarseness), mix(0.26, 0.39, coarseness), stones.a);
        paint.roughness = mix(paint.roughness, roughness, weight);
        paint.color = mix(paint.color, stones.rgb * (1.13 - 0.30 * coarseness), weight);
        paint.slope = mix(paint.slope, slope * mix(0.43, 1.28, coarseness), weight);
        paint.lawn = 1.0 - weight;
    }
    return paint;
}

// Project an eye or light ray up through the short lawn. Limit grazing
// projections so the raised plants stay inside their own atlas cell.
vec3 gardenRay(vec3 ray, vec3 n) {
    return ray / max(0.8, dot(n, ray));
}

struct GardenLight {
    vec2 transmission; // Direct light and diffuse room fill, respectively.
    float height;      // Height of the visible part above the ground, in metres.
};

// Each segment ends at b. A zero reciprocal starts a new stroke or stamps
// a single landing. Overlapping passes flatten the same blades only once.
vec3 grassPressure(vec2 point) {
    vec3 press = vec3(0.0);
    int count = scene.trailCount;
    for (int first = 0; first < count; first += trailBlock) {
        TrailBounds box = scene.trailBounds[first / trailBlock];
        if (any(lessThan(point, box.low)) || any(greaterThan(point, box.high))) continue;
        TrailPoint a = scene.trailPoints[max(first - 1, 0)];
        for (int i = first; i < min(first + trailBlock, count); ++i) {
            TrailPoint b = scene.trailPoints[i];
            float t = clamp(dot(point - b.position, a.position - b.position) * b.inverseLength2, 0.0, 1.0);
            vec2 offset = (point - mix(b.position, a.position, t)) * scene.trailScale;
            float weight = (1.0 - smoothstep(0.0, 1.0, mix(b.age, a.age, t)))
                         * (1.0 - smoothstep(0.02, 1.0, dot(offset, offset)));
            if (weight > press.z) press = vec3(offset, weight);
            a = b;
        }
    }
    return press;
}

// The covered part receives light above this layer. Only exposed lower
// surfaces receive its shadow. Filtering alpha smooths the silhouette.
void coverSurface(inout GardenLight field, float height, float alpha, vec2 blocked) {
    field.transmission = mix(field.transmission * (1.0 - blocked), vec2(1.0), alpha);
    field.height = mix(field.height, height, alpha);
}

// Draw a second, sparse set of blades above the close-cut base. Its shadow
// follows the room light while the tips move relative to the roots with tilt.
void bladeTips(inout vec3 color, inout vec3 normal, inout GardenLight field,
               vec2 point, mat2 pixelSize, vec2 viewRay, vec2 sunRay, float lift, float lawn) {
    const float tile = 4.2;
    float height = 0.036 * lift;
    vec2 base = point + gardenGrid.header.transform.xy;
    mat2 grad = pixelSize / tile;
    vec4 blade = textureGrad(garden, vec3((base + height * viewRay) / tile, bladeTipLayer), grad[0], grad[1]);
    float shadow = textureGrad(garden, vec3((base + height * sunRay) / tile, bladeTipLayer),
                               grad[0] * 1.4, grad[1] * 1.4).a;
    coverSurface(field, height, blade.a * lawn, vec2(0.47 * lift * shadow * lawn, 0.0));
    color *= 1.0 + lawn * (vec3(1.55, 1.59, 1.03) * blade.b - 0.72 * blade.a);
    vec2 bend = (blade.rg * 255.0 - 128.0) / 127.0;
    normal = normalize(normal + mat3(draw.model) * vec3(lift * lawn * bend, 0.0));
}

// At eight texels per stamp the outermost centres are 7/16 from its centre.
// Clamp there so even the shadow lookup stays within the transparent gutter.
vec4 stamp(int layer, vec3 slot, vec2 local, mat2 grad) {
    vec2 uv = slot.xy + clamp(local, -0.4375, 0.4375) * slot.z;
    return textureGrad(garden, vec3(uv, layer), grad[0] * slot.z, grad[1] * slot.z);
}

// Fraction of the sky blocked by a layer above the receiver. A wider cone
// reaches taller plants. Filter their coverage in board space, independent
// of the sun direction. Keep at least eight texels across a stamp.
float skyCover(int layer, vec3 slot, vec2 receiver, float height, float footprint) {
    float width = min(0.125, max(footprint, 2.0 * height));
    return stamp(layer, slot, receiver, mat2(width)).a;
}

struct PlantStamp {
    vec2 cell;
    int turnStep;
    bool hasFlower;
    int flowerPage;
    vec2 flowerCell;
    float densityThreshold;
};

PlantStamp unpackPlantStamp(uint bits) {
    return PlantStamp(
        vec2(bits & 3u, (bits >> 2) & 3u),
        int((bits >> 4) & 15u),
        (bits & 8u) != 0u,
        int((bits >> 2) & 1u),
        vec2(bits & 1u, (bits >> 1) & 1u),
        float(bits >> 8) / 256.0
    );
}

void plantGroups(inout vec3 color, inout vec3 normal, inout GardenLight field,
                  vec2 point, mat2 pixelSize, vec3 ground, vec2 viewRay, vec2 sunRay, float lift) {
    // GardenGrid has already rejected whole groups near walls and material edges.
    vec2 axis = gardenGrid.header.transform.zw;
    mat2 grid = mat2(axis, vec2(-axis.y, axis.x));
    vec2 cell = floor(grid * (point + gardenGrid.header.transform.xy));
    ivec2 index = ivec2(cell) - gardenGrid.header.bounds.xy;
    ivec2 count = gardenGrid.header.bounds.zw;
    if (any(lessThan(index, ivec2(0))) || any(greaterThanEqual(index, count))) return;
    GardenGroup group = gardenGrid.groups[index.y * count.x + index.x];
    float width = group.width;
    if (width <= 0.0) return;
    vec2 relative = (point - group.center) / width;
    if (dot(relative, relative) > 0.48 * 0.48) return;
    PlantStamp info = unpackPlantStamp(group.bits);
    float density = textureLod(garden, vec3((cell + 0.5) / 13.7, lawnLayer), 4.0).g;
    if (info.densityThreshold > 0.17 + 0.77 * density) return;
    float footprint = max(length(pixelSize[0]), length(pixelSize[1])) / width;
    if (footprint >= 1.0 / 8.0) return;
    float cover = 1.0 - smoothstep(1.0 / 16.0, 1.0 / 8.0, footprint);

    float angle = float(info.turnStep) * 0.39269908;
    float c = cos(angle), s = sin(angle);
    mat2 turn = mat2(c, s, -s, c);
    mat2 toAtlas = turn * patchTurn;
    mat2 grad = toAtlas * pixelSize / width;
    vec2 local = toAtlas * relative;
    vec3 slot = vec3((info.cell + 0.5) * 0.25, 0.25);

    // Heights in fractions of the group's width. Keep the contact shadows
    // on the receiving surface and do not shade a layer with its own mask.
    vec2 view = toAtlas * viewRay * lift;
    vec2 sun = toAtlas * sunRay * lift;
    const float leafHeight = 0.036;
    const float headHeight = 0.080;
    vec2 leafUV = local + leafHeight * view;
    vec4 plant = stamp(cloverLayer, slot, leafUV, grad);
    vec2 bend = stamp(cloverBendLayer, slot, leafUV, grad).rg * 255.0 - 128.0;
    // Blur cast shadows slightly without reaching neighbouring stamps.
    mat2 shadowGrad = grad * min(1.5, 0.125 / max(footprint, 0.001));
    float shadow = stamp(cloverLayer, slot, local + leafHeight * sun, shadowGrad).a;
    float sky = skyCover(cloverLayer, slot, local, leafHeight * lift, footprint);
    coverSurface(field, leafHeight * width * lift, plant.a * cover,
                 lift * cover * vec2(0.62 * shadow, 0.72 * sky));
    if (info.hasFlower) {
        // Four flowering groups per page. Each gets twice the resolution of its leaves.
        int page = info.flowerPage;
        int layer = flowerLayer + page;
        vec3 head = vec3((info.flowerCell + 0.5) * 0.5, 0.5);
        vec2 flowerUV = local + headHeight * view;
        vec4 flower = stamp(layer, head, flowerUV, grad);
        vec4 curls = stamp(flowerBendLayer, head, flowerUV, grad);
        vec2 curl = (page == 0 ? curls.rg : curls.ba) * 255.0 - 128.0;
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

#endif
