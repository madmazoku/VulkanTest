// All visibility queries here are in board space. Fog and the viewing camera
// never choose which surfaces exchange light.
layout(set = 0, binding = 6) uniform sampler2D geometryMap;
layout(set = 0, binding = 7) uniform sampler2D ballLightMap;

vec4 geometry(vec2 point) {
    return textureLod(geometryMap, boardUV(point), 0.0);
}

// Keep steps shorter than half a maze wall and offset secondary wall samples
// by one texel toward open space to avoid self-intersection at a filtered edge.
float traceStep() { return 0.8 * scene.sight.z; }
float mapTexel() { return 1.0 / (float(textureSize(geometryMap, 0).x) * scene.contact.x); }

// Trace the short segment to a secondary source through the unblurred map.
float pathVisibility(vec3 p, vec3 q) {
    int steps = max(1, int(ceil(length(q.xy - p.xy) / traceStep())));
    float open = 1.0;
    for (int i = 1; i < steps; ++i) {
        vec3 at = mix(p, q, float(i) / float(steps));
        vec4 field = geometry(at.xy);
        if (at.z < scene.contact.y) open = min(open, 1.0 - field.r);
        open = min(open, 1.0 - field.a * smoothstep(0.01, 0.06, groundHeight(field) - at.z));
        if (open <= 0.0) break;
    }
    return open;
}

// Interpolate adjacent projected disks. Longitude wraps, latitude stays on
// texel centers inside one slice. Each sample is stored as sqrt(linear RGB).
vec3 ballRadiance(vec3 direction, float ratio) {
    const float pi = 3.14159265;
    float u = dot(direction.xy, direction.xy) > 1e-10 ? atan(direction.y, direction.x) / (2.0 * pi) : 0.0;
    float v = asin(clamp(direction.z, -1.0, 1.0)) / pi + 0.5;
    float height = scene.ballFinish.w;
    float sliceCount = float(ballLightSlices);
    float slice = (sliceCount - 1.0) * ratio;
    float lower = min(floor(slice), sliceCount - 2.0);
    float sliceHeight = 1.0 / sliceCount;
    vec2 uv = vec2(u, sliceHeight * (lower + (0.5 + v * (height - 1.0)) / height));
    vec3 a = textureLod(ballLightMap, uv, 0.0).rgb;
    vec3 b = textureLod(ballLightMap, uv + vec2(0.0, sliceHeight), 0.0).rgb;
    return mix(a * a, b * b, slice - lower);
}

// Return the visible fraction of the receiving hemisphere covered by the ball.
// This same fraction replaces the room light that the sphere already obscures.
float ballContribution(vec3 p, vec3 n, out vec3 radiance) {
    radiance = vec3(0.0);
    float r = scene.ball.w;
    if (r <= 0.0) return 0.0;
    vec3 delta = p - scene.ball.xyz;
    float invD = inversesqrt(max(dot(delta, delta), r * r));
    vec3 dir = delta * invD;
    float ratio = min(1.0, r * invD);
    float projected = clamp(dot(n, -dir), 0.0, 1.0) * ratio * ratio;
    if (projected <= 0.0) return 0.0;
    // Bound the secondary path cost. The analytic ambient occlusion keeps its
    // inverse-square tail even when the reflected contribution becomes small.
    // Fade the trace from five to ten radii, where even a face-on ball
    // occupies at most one percent of the projected hemisphere.
    float local = smoothstep(0.1, 0.2, ratio);
    if (local == 0.0) return projected;
    float open = pathVisibility(p, scene.ball.xyz + dir * r);
    radiance = ballRadiance(dir, ratio) * (projected * open * local);
    return projected * mix(1.0, open, local);
}

// A static patch is also hidden when the sphere lies between it and the receiver.
float sphereVisibility(vec3 p, vec3 q, bool ball) {
    if (ball || scene.ball.w <= 0.0) return 1.0;
    vec3 pq = q - p;
    float t = clamp(dot(scene.ball.xyz - p, pq) / max(dot(pq, pq), 1e-6), 0.0, 1.0);
    return smoothstep(0.85, 1.15, distance(p + t * pq, scene.ball.xyz) / scene.ball.w);
}

float patchVisibility(vec3 p, vec3 q, bool ball) {
    return pathVisibility(p, q) * sphereVisibility(p, q, ball);
}

// Missing neighbors at a rim do not describe a slope toward zero elevation.
float floorHeight(vec2 xy, float fallback) {
    vec4 field = geometry(xy);
    return field.a > 0.0 ? groundHeight(field) : fallback;
}

// Integrate local diffuse floor color over a small footprint facing the receiver.
// Empty texels (holes and outside the board) never become imaginary light sources.
// Alpha carries coverage so empty samples leave the room light unchanged.
vec4 floorLight(vec3 p, vec3 n, float h, bool ball) {
    float r = ball ? scene.ball.w : scene.boardSize.z;
    float reach = clamp(h, 0.55 * r, 2.0 * r);
    vec2 center = p.xy + n.xy * reach;
    vec4 sum = vec4(0.0);
    const vec2 taps[4] = vec2[](vec2(1,0), vec2(-1,0), vec2(0,1), vec2(0,-1));
    for (int i = 0; i < 4; ++i) {
        vec2 xy = center + 0.55 * reach * taps[i];
        vec4 field = geometry(xy);
        if (field.a <= 0.0) continue;
        vec3 q = vec3(xy, groundHeight(field));
        vec3 ray = q - p;
        vec3 direction = ray * inversesqrt(max(dot(ray, ray), 1e-8));
        float facing = smoothstep(0.0, 0.2, dot(n, direction));
        if (facing <= 0.0) continue;
        float open = field.a * facing * patchVisibility(p, q, ball);
        if (open <= 0.0) continue;
        vec2 dx = vec2(2.0 * mapTexel(), 0.0), dy = dx.yx;
        vec2 slope = vec2(floorHeight(xy + dx, q.z) - floorHeight(xy - dx, q.z),
                          floorHeight(xy + dy, q.z) - floorHeight(xy - dy, q.z));
        vec3 normal = normalize(vec3(-slope, 2.0 * dx.x));
        open *= smoothstep(0.0, 0.2, dot(normal, -direction));
        if (open <= 0.0) continue;
        float coating = 0.0;
        bool chartOverride;
        vec3 markerEmission;
        vec3 color = surfacePaint(xy, 0.0, vec3(0.0), true, coating, mat2(dx, dy), false,
                                  chartOverride, markerEmission).color;
        color = reliefColor(color, q.z);
        float blocked = textureLod(contactMap, boardUV(xy), 0.0).r;
        sum += open * vec4(diffuseSource(q, normal, color, blocked) + markerEmission, 1.0);
    }
    return sum * 0.25;
}

// The gradient of the smoothed wall mask gives a dominant direction near a
// wall. Stop at its first solid side, even where several branches meet.
vec3 wallLight(vec3 p, vec3 n, bool ball) {
    vec2 uv = boardUV(p.xy);
    vec2 dx = vec2(scene.contact.x * 2.0 * mapTexel(), 0.0), dy = dx.yx;
    vec2 gradient = vec2(textureLod(contactMap, uv + dx, 0.0).r - textureLod(contactMap, uv - dx, 0.0).r,
                         textureLod(contactMap, uv + dy, 0.0).r - textureLod(contactMap, uv - dy, 0.0).r);
    if (dot(gradient, gradient) < 1e-6) return vec3(0.0);
    vec2 toward = normalize(gradient);
    float previous = geometry(p.xy).r;
    for (int i = 1; i <= 6; ++i) {
        float d = float(i) * traceStep();
        float coverage = geometry(p.xy + toward * d).r;
        if (coverage >= 0.5) {
            float edge = d - traceStep() * (coverage - 0.5) / max(coverage - previous, 0.001);
            vec2 xy = p.xy + toward * max(0.0, edge - mapTexel());
            float z = min(scene.contact.y, p.z + scene.boardSize.z + max(edge, 0.0));
            vec3 q = vec3(xy, z);
            vec3 ray = q - p;
            float facing = clamp(dot(n, ray) * inversesqrt(max(dot(ray, ray), 1e-8)), 0.0, 1.0);
            vec2 halfSize = 0.5 * scene.boardSize.xy;
            float chart = float(surfaceInnerWall);
            vec2 point = xy;
            if (abs(xy.x) > halfSize.x - 0.12) {
                chart = float(xy.x < 0.0 ? surfaceWest : surfaceEast);
                point = q.yz;
            } else if (abs(xy.y) > halfSize.y - 0.12) {
                chart = float(xy.y < 0.0 ? surfaceSouth : surfaceNorth);
                point = q.xz;
            }
            float coating = 0.0;
            bool chartOverride;
            vec3 unusedEmission;
            vec3 color = surfacePaint(point, chart, masonryAlbedo(chart != float(surfaceInnerWall)), false,
                                      coating, mat2(0), false, chartOverride, unusedEmission).color;
            return facing * patchVisibility(p, q, ball) * diffuseSource(q, vec3(-toward, 0.0), color, 0.0);
        }
        previous = coverage;
    }
    return vec3(0.0);
}

IndirectLight reflectedLight(vec3 p, vec3 n, bool ball, bool wall) {
    vec4 field = textureLod(contactMap, boardUV(p.xy), 0.0);
    float h = p.z - groundHeight(field);
    float r = ball ? scene.ball.w : scene.boardSize.z;
    float blocked = min(0.65, field.r);
    if (wall) {
        // A wall sees its own footprint. Keep only corner occlusion above the base.
        float corner = smoothstep(0.48, 0.78, field.r);
        float foot = 1.0 - smoothstep(0.2, 1.65, abs(h) / r);
        blocked = min(0.65, mix(0.35 * corner, field.r, foot) * smoothstep(0.0, r, scene.contact.y - p.z));
    }
    if (ball) blocked = ballContact(p, n, field);

    vec3 bounce = vec3(0.0);
    float sphere = 0.0;
    if (!ball) sphere = ballContribution(p, n, bounce);
    float wallShare = !wall ? min(blocked, field.r) : 0.0;
    if (wallShare > 0.0)
        bounce += (1.0 - sphere) * wallShare * wallLight(p, n, ball);
    if ((ball || wall) && h >= 0.0 && n.z < 1.0) {
        // Projected lower hemisphere, restricted to a local disk of radius 3R.
        float disk = 9.0 * r * r / (9.0 * r * r + h * h);
        float floorShare = 0.5 * (1.0 - n.z) * disk * (1.0 - wallShare);
        // The floor replaces that part of the room, including any overlap
        // with contact shading. The sphere has already taken its share.
        vec4 patchLight = floorLight(p, n, h, ball);
        blocked = max(blocked, wallShare + floorShare * patchLight.a);
        bounce += (1.0 - sphere) * floorShare * patchLight.rgb;
    }
    return IndirectLight(sphere + (1.0 - sphere) * blocked, bounce);
}
