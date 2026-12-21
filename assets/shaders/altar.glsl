// One carving per design in the garden atlas. The distance channels use
// the same distorted outline as the stones, including all four arrowheads.
const float altarSpan = 4.5;

int altarAt(vec2 point) {
    int best = -1;
    float nearest = 0.25 * altarSpan * altarSpan;
    for (int i = 0; i < scene.markers.length(); ++i) {
        vec3 pad = scene.markers[i].xyz;
        vec2 delta = point - pad.xy;
        float d2 = dot(delta, delta);
        if (d2 < nearest * pad.z * pad.z) {
            best = i;
            nearest = d2 / (pad.z * pad.z);
        }
    }
    return best;
}

// Positive inside, in pad radii. Placement always reads the unfiltered layout.
float altarEdge(int site, vec2 p) {
    return (textureLod(garden, vec3(p / altarSpan + 0.5, 16), 0.0)[min(site, 2)] * 255.0 - 128.0) / 300.0;
}

bool clearOfAltar(vec2 center) {
    int site = altarAt(center);
    if (site < 0) return true;
    vec3 pad = scene.markers[site].xyz;
    // Include the antialiased silhouette and the pebble's contact shadow.
    return altarEdge(site, (center - pad.xy) / pad.z) * pad.z < -1.2 * scene.floorFinish.w;
}

// The step down to the small arrow stones falls in the gap outside the rim.
// Scale the bevel normals and their shadows together, leaving the inlay intact.
float altarRelief(int site, vec2 p) {
    float gap = site == 1 ? 1.25 : 1.155;
    // Keep height, normals and the reach of the cast shadow in the same scale.
    return mix(1.45, 0.78, smoothstep(gap - 0.035, gap + 0.035, length(p)));
}

// The foundation and approach are in the shared mesh. Only the block joints,
// chamfers and the smaller arrow stones need relief inside a triangle.
float carvingHeight(int site, vec2 p, float lod) {
    return textureLod(garden, vec3(p / altarSpan + 0.5, 17), lod)[min(site, 2)];
}

vec2 carvingHit(int site, vec2 p, float relief, float footprint, out float shade) {
    vec3 n = normalize(localDirection);
    mat3 toBoard = mat3(scene.worldToBoard);
    vec3 view = toBoard * normalize(scene.eye.xyz - worldPosition);
    float facing = dot(n, view);
    float depth = 0.073 * relief * smoothstep(0.1, 0.52, facing) *
                  (1.0 - smoothstep(0.025, 0.085, footprint));
    shade = 1.0;
    if (depth <= 0.0) return p;
    float lod = max(0.0, log2(footprint * float(textureSize(garden, 0).x) / altarSpan));
    vec2 ray = (n.xy * facing - view.xy) * (depth / max(0.4, facing));
    // Split the relief around the physical surface so a rolling ball
    // remains in contact with the broad tops and crosses the recessed joints.
    vec2 top = p - 0.44 * ray;
    float previous = 1.0 - carvingHeight(site, top, lod);
    float travel = 1.0;
    const int steps = 12;
    for (int i=1; i<=steps; ++i) {
        float t = float(i) / float(steps);
        float gap = 1.0 - carvingHeight(site, top + t * ray, lod) - t;
        if (gap <= 0.0) {
            travel = t + gap / (float(steps) * max(previous - gap, 1e-6));
            break;
        }
        previous = gap;
    }
    vec2 hit = top + travel * ray;
    if (travel > 0.15) {
        vec3 light = toBoard * scene.lightDirection.xyz;
        float cosine = dot(n, light);
        vec2 sun = (light.xy - n.xy * cosine) * (depth * travel / max(0.35, cosine));
        for (int i=1; i<5; ++i) {
            float t = float(i) / 5.0;
            float above = carvingHeight(site, hit + t * sun, lod) - (1.0 - travel * (1.0 - t));
            shade = min(shade, 1.0 - 0.74 * smoothstep(0.015, 0.22, above));
        }
    }
    return hit;
}

// The slab casts a short soft shadow onto the surrounding soil. Moving the
// lookup towards the sun places the shadow on the opposite side of each stone.
float altarShade(int site, vec2 p, float edge, float relief) {
    vec3 sun = mat3(scene.worldToBoard) * scene.lightDirection.xyz;
    vec2 offset = 0.065 * relief * sun.xy / max(0.42, sun.z);
    float shade = smoothstep(-0.038, 0.025, altarEdge(site, p + offset));
    return (1.0 - 0.46 * smoothstep(-0.095 * relief, 0.0, edge)) * (1.0 - 0.62 * shade);
}

float ringCoverage(float r, float center, float width, float aa) {
    return 1.0 - smoothstep(width, width + aa, abs(r - center));
}

// The temporary rings use the same hold and visit state as the upcoming runes.
vec3 captureInlay(int i, vec2 p, float aa, vec3 base, out vec3 emission) {
    emission = vec3(0.0);
    float r = length(p);
    vec4 marker = scene.markers[i];
    bool start = i == 0, goal = i == 1, checkpoint = i >= 2;
    vec3 tint = scene.markerPaint[i].rgb;
    float highlighted = checkpoint ? step(1.0, marker.w) : scene.markerPaint[i].w;
    float outline = ringCoverage(r, checkpoint ? scene.checkpointRadiusFactor : 0.96, 0.030, aa);
    float paint = max((1.0 - smoothstep(0.0, 1.0, r)) * 0.12, outline * mix(0.55, 0.86, highlighted));
    if (start && highlighted > 0.0) paint = max(paint, 0.72 * ringCoverage(r, 0.76, 0.025, aa));
    if (goal) paint = max(paint, 0.65 * ringCoverage(r, 0.28, 0.025, aa));
    // A captured checkpoint shares the start's tint. Its remaining track remembers the visit.
    bool visited = checkpoint && scene.markerPaint[i].w > 0.0;
    vec3 fillTint = checkpoint ? scene.markerPaint[0].rgb : tint;
    float fill = 0.0;
    if (!start && (marker.w > 0.0 || visited)) {
        const float halfWidth = 0.055;
        // Preserve the checkpoint's outside edge when swapping the two stroke widths.
        float radius = goal ? 1.08 : 0.99 - halfWidth;
        float track = ringCoverage(r, radius, halfWidth, aa);
        float distanceToRing = abs(r - radius);
        if (distanceToRing < 3.0 * halfWidth) {
            bool lit = marker.w >= 1.0;
            if (!lit && marker.w > 0.0) {
                float arc = fract(atan(p.x, abs(p.y) < 1e-6 ? 1e-6 : p.y) / 6.2831853);
                lit = arc <= marker.w;
            }
            if (lit) fill = track;
            else paint = max(paint, 0.30 * track);
            // Local glow follows the lit stroke and is occluded like the floor itself.
            float halo = 1.0 - smoothstep(0.0, 3.0 * halfWidth, distanceToRing);
            vec3 light = lit ? fillTint : visited ? 0.12 * tint : vec3(0.0);
            emission += light * (0.65 * track + 0.18 * halo * halo);
        }
    }
    return mix(mix(base, tint, paint), fillTint, fill);
}

// Fine, close-set tesserae cover the physical braking material. Their scale
// stays fixed as resistance changes the grain and sheen.
void cupMosaic(inout SurfacePaint stone, vec2 p, mat2 grad) {
    float grain = smoothstep(0.0, 0.15, scene.cup.y);
    vec4 tile = textureGrad(garden, vec3(p / 0.73, 10), grad[0] / 0.73, grad[1] / 0.73);
    float face = smoothstep(0.015, 0.15, tile.r);
    stone.color *= (0.52 + 0.48 * face) * (0.78 + 0.44 * tile.a);
    stone.slope += mix(0.06, 0.36, grain) * (1.0 - face) * (tile.gb * 2.0 - 1.0);
    stone.roughness = mix(0.52, 0.96, grain);
}

SurfacePaint altarStone(int site, vec2 p, mat2 grad, float relief, bool cup) {
    vec4 slab = textureGrad(garden, vec3(p / altarSpan + 0.5, 13 + min(site, 2)),
                            grad[0] / altarSpan, grad[1] / altarSpan);
    vec4 rock = textureGrad(garden, vec3(p * 0.77 + scene.markers[site].xy, 11),
                            grad[0] * 0.77, grad[1] * 0.77) - 0.5;
    vec3 granite = masonryAlbedo(true);
    vec3 sandstone = masonryAlbedo(false);
    vec3 stone = site == 0 ? mix(granite, sandstone, 0.30) :
                 site == 1 ? mix(granite, sandstone, 0.88) : mix(granite, sandstone, 0.12);
    float grain = dot(rock.rgb, vec3(0.38, 0.25, 0.33));
    vec3 color = stone * (1.0 + grain) * slab.r + 0.034 * smoothstep(0.15, 0.32, rock.a);
    vec2 slope = (slab.ba * 255.0 - 128.0) * (relief / 104.0) + rock.ba * 0.19;
    SurfacePaint paint = SurfacePaint(color, slope, 0.73, 0.0, 0.0);
    if (cup) cupMosaic(paint, p, grad);
    vec3 insert = scene.markerPaint[site].rgb;
    paint.color = mix(paint.color, insert * (1.0 + grain), slab.g);
    paint.roughness = mix(paint.roughness, 0.31, slab.g);
    return paint;
}
