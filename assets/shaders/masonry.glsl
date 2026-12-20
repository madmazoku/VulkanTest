// A stone occupies a cell in a horizontal course, including the inside of the wall.
// Its section depends only on board XYZ. Side normals never select a texture chart.
struct Stone {
    float edge;        // Distance to the rounded mortar joint.
    vec3 inward;       // Board-space direction towards the interior of the stone.
    float tint;
};

float frameDistance(vec2 p) {
    vec2 v = abs(p) - (0.5 * scene.boardSize.xy - scene.masonry.y);
    return length(max(v, vec2(0))) + min(max(v.x, v.y), 0.0) - scene.masonry.y;
}

vec3 masonryAlbedo(bool granite) {
    return granite ? vec3(0.132, 0.178, 0.230) : vec3(0.53, 0.361, 0.225);
}

// Fit a whole number of pitches to each half-run. Stagger alternate courses
// without putting a joint through the inside of the rounded corner.
vec4 graniteSection(vec2 p, float row) {
    vec2 halfSpan = 0.5 * scene.boardSize.xy + scene.masonry.x;
    vec2 pitch = halfSpan / max(round(halfSpan / 1.24), vec2(1.0));
    vec2 grid = p / pitch + vec2(0.2, -0.2) * (2.0 * mod(row, 2.0) - 1.0);
    vec2 delta = fract(grid + 0.5) - 0.5;
    vec2 distanceToFace = (0.5 - abs(delta)) * pitch;
    vec2 axis = distanceToFace.x < distanceToFace.y ? vec2(1, 0) : vec2(0, 1);
    float tint = fract(dot(floor(grid + 0.5), vec2(0.38197, 0.72361)) + row * 0.571);
    return vec4(min(distanceToFace.x, distanceToFace.y), -axis * sign(delta), tint);
}

vec4 fieldstoneSection(vec2 p, float row, float lod) {
    const float width = 0.60;
    vec2 uv = p / (8.0 * width) + row * vec2(0.375, 0.618);
    vec4 cell = textureLod(garden, vec3(uv, 10), lod);
    return vec4(cell.r * width, (cell.gb * 255.0 - 128.0) / 127.0, cell.a);
}

Stone stoneAt(vec3 p, bool granite, vec3 irregularity, float lod) {
    float height = granite ? 0.52 : 0.39;
    // Keep the last bed joint below the shoulder so the cap belongs to the top course.
    p += irregularity * (granite ? vec3(0.013, 0.013, 0.017) : vec3(0.046, 0.046, 0.068));
    float grid = (p.z - scene.contact.y) / height + 0.68;
    float row = floor(grid);
    vec4 side = granite ? graniteSection(p.xy, row) : fieldstoneSection(p.xy, row, lod);
    float dz = fract(grid) - 0.5;
    vec2 d = vec2(side.x, height * (0.5 - abs(dz)));
    float radius = granite ? 0.045 : 0.085;
    vec2 corner = max(radius - d, vec2(0));
    float arc = length(corner);
    float edge = arc > 0.0 ? radius - arc : min(d.x, d.y);
    vec3 inward = vec3(side.yz * corner.x, -sign(dz) * corner.y) / max(arc, 0.0001);
    return Stone(edge, inward, side.w);
}

float stoneFace(float edge, bool granite) {
    return smoothstep(0.006, granite ? 0.041 : 0.057, edge);
}

void masonry(vec3 p, vec3 n, float footprint, out vec3 color,
             inout vec3 normal, out float roughness) {
    // Carry the granite slightly past the inner edge into the rounded junction.
    float joint = frameDistance(p.xy) + 0.09;
    bool granite = joint >= 0.0;
    // Sample the rock at two nonparallel slants. This keeps mineral flecks
    // continuous around a bend without stretching them up a vertical face.
    float lod = log2(max(footprint * float(textureSize(garden, 0).x) / 4.8, 0.001));
    vec2 uv = p.xy + vec2(0.73, -1.13) * p.z;
    vec4 rock = textureLod(garden, vec3(uv / 3.1, 11), lod + 0.63) - 0.5;
    vec4 mineral = textureLod(garden, vec3((p.yz + vec2(0.61, 0.87) * p.x) / 2.1, 11), lod + 1.2) - 0.5;
    vec3 warp = vec3(rock.g, mineral.g, rock.r + 0.55 * mineral.r + 0.22 * rock.g);
    Stone block = stoneAt(p, granite, warp, lod);
    // A narrow mortar seam separates the two kinds of stone at a partition root.
    float edge = min(block.edge, abs(joint));
    float aa = clamp(0.45 * footprint, 0.003, 0.035);
    float fill = smoothstep(0.010 - aa, 0.016 + aa, edge);
    float face = stoneFace(edge, granite);
    float flecks = smoothstep(0.16, 0.30, rock.a + mineral.b * 0.38);
    float grain = dot(rock.rgb, vec3(0.25, 0.15, 0.22)) + 0.18 * mineral.g;
    vec3 base = masonryAlbedo(granite);
    vec3 pigment = base * (1.0 + grain + (block.tint - 0.5) * vec3(0.48, 0.58, 0.70));
    pigment += (granite ? 0.050 : 0.038) * flecks;
    vec3 mortar = mix(vec3(0.075, 0.057, 0.045), vec3(0.029, 0.039, 0.053), float(granite));
    color = mix(mortar * (1.0 + grain), pigment * (0.52 + 0.48 * face), fill);
    // Fade unresolved joints towards the average course colour. At a grazing
    // angle several rows can land in a pixel even at a close zoom.
    float detail = 1.0 - smoothstep(0.035, 0.14, footprint);
    color = mix(0.81 * base, color, detail);
    vec3 chip = vec3(rock.b, mineral.b, mineral.a);
    float bevel = 4.0 * face * (1.0 - face);
    vec3 slope = block.inward * (0.91 * bevel + 0.11 * fill) + chip * 0.23;
    slope -= n * dot(n, slope);
    normal = normalize(normal - mat3(draw.model) * slope * detail);
    roughness = mix(0.94, granite ? 0.61 : 0.78, mix(0.81, fill, detail)) - 0.10 * flecks;
}
