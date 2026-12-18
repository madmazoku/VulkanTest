#version 450

// Bake the face-on disk once. Inclination, rotation and the two moving layers
// of gas are applied when sampling the texture, independently of the camera zoom.
layout(push_constant) uniform Bake { float inverseSide; } bake;
layout(location = 0) out vec4 pixel;

float hash(ivec2 p) {
    uvec2 cell = uvec2(p);
    uint h = cell.x * 1597334677u ^ cell.y * 3812015801u;
    h = (h ^ (h >> 16)) * 2246822519u;
    h = (h ^ (h >> 13)) * 3266489917u;
    return float(h >> 8) / 16777216.0;
}

// Wrap the lattice, including the far neighbours, for seamless clouds on REPEAT.
float noiseAt(vec2 p, int period) {
    ivec2 i = ivec2(floor(p));
    ivec2 wrap = ivec2(period - 1);
    vec2 f = fract(p);
    f = f*f*(3.0-2.0*f);
    return mix(mix(hash(i & wrap), hash((i+ivec2(1,0)) & wrap), f.x),
               mix(hash((i+ivec2(0,1)) & wrap), hash((i+ivec2(1)) & wrap), f.x), f.y);
}

float clouds(vec2 uv) {
    float total = 0.0;
    float weight = 0.395;
    vec2 p = uv*4.0;
    for (int i = 0; i < 8; ++i) {
        total += weight * noiseAt(p, 4 << i);
        p = 2.0*p.yx + vec2(15.37, 3.85);
        weight *= 0.62;
    }
    return total;
}

vec3 galaxy(vec2 p) {
    float r = length(p);
    if (r >= 1.0) return vec3(0);
    float a = atan(p.y, p.x);
    // The clumps and dark lanes follow the arms but break their threefold symmetry.
    float twist = a + 3.65*log(0.11 + r);
    vec2 spiral = r*vec2(cos(twist), sin(twist));
    float gas = clouds(0.83*spiral + 0.22*p + 0.36);
    float dust = clouds(1.82*p + gas*0.08);
    float knots = clouds(p*4.5 + spiral*0.2);
    float wave = 3.0*twist + 4.2*(gas-0.5) + 0.7*sin(2.0*a + 4.0*r) + 1.3*(dust-0.5);
    float ridge = 0.5 + 0.5*cos(wave);
    float arms = ridge*ridge * smoothstep(0.06, 0.25, r);
    float lane = smoothstep(0.62, 1.0, cos(wave-0.80)) * smoothstep(0.34, 0.64, dust);
    float grains = hash(ivec2(gl_FragCoord.xy));
    float cluster = smoothstep(0.25, 0.87, 0.48*gas + 0.32*dust + 0.20*knots);
    float density = (0.12 + arms*1.35) * (0.16 + 1.9*cluster*cluster) * (1.0 - 0.76*lane);
    density *= (0.48 + 0.9*grains) * exp(-1.65*r);
    vec3 stars = mix(vec3(0.16,0.26,0.58), vec3(0.48,0.71,1.0), smoothstep(0.41,0.77,knots));
    stars += vec3(0.78,0.16,0.34) * smoothstep(0.54,0.71,gas);
    stars *= density;
    stars += vec3(0.70,0.83,1.0) * smoothstep(0.975,1.0,grains) * sqrt(density);
    // A compact warm nucleus and a broader lavender bulge behind the dust.
    vec3 bulge = vec3(0.49,0.32,0.48) * exp(-8.0*r) * (0.6 + dust);
    bulge += vec3(0.96,0.79,0.48) * exp(-24.0*r);
    bulge += vec3(0.36,0.24,0.06) * exp(-70.0*r);
    bulge *= 1.0 - 0.56*lane*smoothstep(0.035,0.17,r);
    // Compress only the bright nucleus so the red and green channels do not
    // both clip to the same flat value when stored in the 8-bit texture.
    bulge /= 1.0 + 0.47*max(bulge.r-0.40, 0.0);
    // Keep the warm center subdued next to gold beacons. Grade the disk once
    // here so foreground stars and meteors retain their original contrast.
    vec3 disk = 0.60*stars + 0.40*bulge;
    float luminance = dot(disk, vec3(0.2126, 0.7152, 0.0722));
    return mix(disk, vec3(luminance), 0.20) * (1.0 - smoothstep(0.61,1.0,r));
}

void main() {
    vec2 uv = gl_FragCoord.xy * bake.inverseSide;
    pixel = vec4(galaxy(2.0*uv-1.0), clouds(uv));
}
