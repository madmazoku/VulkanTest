#ifndef VULKANTEST_NIGHT_SKY_GLSL
#define VULKANTEST_NIGHT_SKY_GLSL

#include "board_bindings.glsl"
#include "color_space.glsl"

// Coordinates are in viewport heights. Hidden fragments, the fog transition
// and pixels beyond the rim all see the same sky at a given screen position.
vec3 starSeed(vec2 cell) {
    vec3 h = fract(cell.xyx * vec3(.1031, .11369, .13787));
    h += dot(h, h.yzx + 19.19);
    return fract((h.xxy + h.yzz) * h.zyx);
}

vec3 starLayer(vec2 p, float height, float seconds, bool nearLayer) {
    float grid = nearLayer ? 17.0 : 63.0;
    vec2 cell = p*grid;
    vec3 seed = starSeed(floor(cell) + (nearLayer ? 28.0 : 0.0));
    vec2 delta = fract(cell) - (0.18 + 0.64*seed.xy);
    float d2 = dot(delta,delta);
    float size = nearLayer ? .024 : .042;
    // Preserve integrated brightness as the window shrinks below one pixel per star.
    float footprint = grid/height;
    float variance = size*size + 0.20*footprint*footprint;
    float core = exp(-d2/variance) * (size*size/variance);
    float power = smoothstep(nearLayer ? .58 : .39, 1.0, seed.z);
    float intensity = core;
    if (nearLayer) {
        float flare = smoothstep(.93, 1.0, seed.z);
        vec2 q = abs(delta);
        float rays = exp(-155.0*min(q.x,q.y) - 24.0*max(q.x,q.y));
        intensity += .12*exp(-d2*280.0) + flare*(.28*rays + .07*exp(-d2*75.0));
    }
    intensity *= 1.0-smoothstep(.0196,.0324,d2);
    float twinkle = .81 + .19*sin(seconds*(.62 + 1.3*seed.y) + 37.0*seed.x);
    vec3 tint = mix(vec3(.52,.72,1.0), vec3(1.0,.84,.70), smoothstep(.56,.95,seed.x));
    return tint * intensity * power*power * twinkle * (nearLayer ? .88 : .49);
}

vec3 meteorTrail(vec2 p, float height) {
    if (scene.meteorLight <= 0.0) return vec3(0);
    vec2 toHead = scene.meteorHead - p;
    vec2 dir = scene.meteorDirection;
    float along = dot(toHead,dir);
    float width = max(.00075, .75/height);
    float across = dot(toHead,vec2(-dir.y,dir.x))/width;
    float tail = smoothstep(-width, 0.0, along) * (1.0-smoothstep(0.0,.135,along));
    float d = length(toHead)/width;
    float light = .65*exp(-.6*d*d) + .18*exp(-.06*d*d);
    light += tail*tail*(.47*exp(-across*across) + .065*exp(-.12*across*across));
    return vec3(.62,.84,1.0) * light * scene.meteorLight;
}

vec3 nightSky() {
    if (scene.skyBrightness == 0.0) return vec3(0);
    float height = scene.framebufferSize.y;
    float aspect = scene.framebufferSize.x/height;
    vec2 screen = (gl_FragCoord.xy - .5*scene.framebufferSize)/height;
    vec2 shift = .50*scene.skyOffset;
    vec2 p = screen + .30*shift;
    float drift = scene.cloudDrift;
    // Alpha is a periodic field, sampled twice at different scales and velocities.
    float mist = textureLod(skyAtlas, p*.53 + vec2(drift,.36*drift), 0.0).a;
    float veil = textureLod(skyAtlas, p.yx*.86 + vec2(.18*drift,-.51*drift), 0.0).a;
    float band = p.y + .36*p.x - .10 + .52*(mist-.5);
    vec3 haze = vec3(.040,.039,.106) * mist*mist;
    float gas = smoothstep(.29,.79,mist) * smoothstep(.23,.75,veil);
    vec3 tint = mix(vec3(.018,.139,.179), vec3(.174,.082,.227), smoothstep(.42,.79,veil));
    haze += tint * gas * exp(-7.0*band*band);
    vec3 color = vec3(.014,.022,.054) + .80*haze;

    // Rotate in the plane of the disk, keeping the inclined major axis still.
    vec2 disk = screen + .15*shift - vec2(.26*aspect,-.275);
    disk = mat2(.9063,.4226,-.4226,.9063) * disk;
    disk /= vec2(.94,.50) * mix(.64,1.0,min(aspect,1.0));
    vec2 spin = scene.galaxySpin;
    vec2 uv = .5 + .5 * mat2(spin.x,-spin.y,spin.y,spin.x)*disk;
    // The disk falls to zero before its rim. Clamp to its dark margin to avoid repeats.
    vec3 galaxy = textureLod(skyAtlas, clamp(uv,.002,.998), 0.0).rgb;
    color += .54*galaxy;
    color += starLayer(p, height, scene.seconds, false);
    color += starLayer(screen + shift, height, scene.seconds, true);
    // The sky palette and its brightness control were authored in display space.
    return linearRgb(scene.skyBrightness * (color + meteorTrail(screen + shift, height)));
}

#endif
