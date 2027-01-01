#ifndef VULKANTEST_BOARD_SURFACE_GLSL
#define VULKANTEST_BOARD_SURFACE_GLSL

#include "ball.glsl"
#include "basalt.glsl"
#include "floor_paint.glsl"
#include "optical_material.glsl"

// Material layers of everything opaque on the board. Each kind of surface fills one BoardFinish,
// then all of them share the lighting in surface_light.glsl.
struct Fragment {
    mat2 groundGrad;   // Screen derivatives of the board XY.
    vec2 coreStep;     // Screen derivatives of triangleCoord.x.
    float footprint;   // Pixel size in metres.
    vec3 smoothNormal; // World space, without relief.
    vec3 eye;          // Unit directions in world space.
    vec3 light;
};

struct BoardFinish {
    OpticalMaterial material;
    vec3 normal;       // World space, with the fine relief.
    vec3 fillNormal;   // Normal for the broad room light.
    vec3 receiver;     // World point that reads the shadow map.
    GardenLight plants;
    vec2 wallShading;  // Room and direct light left in the joints of the masonry.
};

BoardFinish plainFinish(Fragment f, OpticalMaterial material) {
    return BoardFinish(material, f.smoothNormal, f.smoothNormal, worldPosition,
                       GardenLight(vec2(1.0), 0.0), vec2(1.0));
}

BoardFinish ballFinish(Fragment f) {
    vec3 n = normalize(localDirection);
    float pixelSize = f.footprint / ballRadius;
    float lod = clamp(log2(pixelSize * float(textureSize(garden, 0).x) / ballMapSpan), 0.0, 5.0);
    BallSurface surface = ballSurface(n, lod);
    BoardFinish finish = plainFinish(f, OpticalMaterial(surface.color, surface.roughness, surface.metallic, vec3(0.0)));
    finish.normal = normalize(mat3(draw.model) * ballNormal(n, surface.height, max(0.012, pixelSize), lod));
    finish.fillNormal = finish.normal;
    return finish;
}

// Share of the floor finish. The rounded lip of a pit starts tangent to the floor. Carry the same
// garden coordinates and finish over its shoulder, then expose rock as the local normal turns into
// the shaft. The bank at the foot of a wall fades by its profile weight.
float floorCoating(int surface) {
    if (surface == surfaceFloor) return 1.0;
    if (surface == surfaceHole) {
        // Nothing grows on the stones between the lava, however level they are.
        const float barren = 0.6;
        if (localPosition.z < scene.lavaLevel + barren) return 0.0;
        return smoothstep(0.04, 0.82, normalize(localDirection).z);
    }
    return smoothstep(0.0, 0.75, vertexOpacity);
}

// Raise blades and plants above the turf. `coating` lowers them towards the edge of the lawn.
void growLawn(inout BoardFinish finish, Fragment f, float lawn, float coating, bool plantsAllowed) {
    vec3 press = grassPressure(localPosition.xy);
    float pressure = press.z * lawn;
    float lift = coating * (1.0 - 0.90 * pressure);
    // Tips splay away from the track. Roots, stone boundaries and marker UVs stay fixed.
    vec2 tips = localPosition.xy - press.xy * (0.048 * pressure);
    vec3 color = finish.material.baseColor;
    vec3 normal = normalize(mix(finish.normal, f.smoothNormal, 0.80 * pressure));
    mat3 toBoard = mat3(scene.worldToBoard);
    vec3 viewStep = gardenRay(f.eye, f.smoothNormal);
    vec2 viewRay = (toBoard * viewStep).xy;
    vec2 sunRay = (toBoard * gardenRay(f.light, f.smoothNormal)).xy;
    bladeTips(color, normal, finish.plants, tips, f.groundGrad, viewRay, sunRay, lift, lawn);
    color *= 1.0 - vec3(0.34, 0.29, 0.15) * pressure;
    if (plantsAllowed)
        plantGroups(color, normal, finish.plants, tips, f.groundGrad, f.smoothNormal, viewRay, sunRay, lift);
    finish.material.baseColor = color;
    finish.material.roughness = mix(finish.material.roughness, 0.38, pressure);
    finish.normal = normal;
    // Read the wall and ball shadows at the same height as the visible plant.
    finish.receiver += finish.plants.height * viewStep;
}

// Floor, or the part of it that continues over a lip or up a bank.
BoardFinish groundFinish(Fragment f, int surface, float coating) {
    bool shaft = surface == surfaceHole;
    bool openFloor = surface == surfaceFloor;
    bool wall = !shaft && !openFloor;
    MaterialLook solid = materials.looks[draw.material];
    SurfacePaint paint = SurfacePaint(solid.color, vec2(0), groundRoughness(solid.coarseness), 0.0, 0.0);
    vec3 markerEmission = vec3(0.0);
    if (coating > 0.0) {
        paint = floorPaint(openFloor ? materialPoint : localPosition.xy, openFloor, f.groundGrad, true,
                           localDirection, f.eye, markerEmission);
        if (wall) bankPaint(paint, f.footprint);
    }
    float shaftRoughness = clamp(0.88 + 0.30 * (solid.coarseness - defaultCoarseness), 0.05, 1.0);
    float roughness = shaft ? mix(shaftRoughness, paint.roughness, coating) : paint.roughness;
    BoardFinish finish = plainFinish(f, OpticalMaterial(paint.color, roughness, 0.0, markerEmission));
    finish.normal = normalize(finish.normal - mat3(draw.model) * vec3(paint.slope, 0) * (shaft ? coating : 1.0));
    if (coating > 0.0) {
        if (paint.lawn > 0.0) growLawn(finish, f, paint.lawn, coating, !wall);
        finish.fillNormal = finish.normal;
        finish.material.baseColor = reliefColor(finish.material.baseColor, localPosition.z);
    }
    return finish;
}

bool columnsHere() {
    return materials.looks[draw.material].solidFinish == solidBasalt;
}

// Every top of a column is a fan of triangles that start in its centre, so triangleCoord.x is 1 there
// and 0 along the sides. See CellBuilder.
BoardFinish columnFinish(Fragment f) {
    MaterialLook solid = materials.looks[draw.material];
    vec3 n = normalize(localDirection);
    vec2 rise = vec2(0.0);
    if (n.z > 0.9 && abs(determinant(f.groundGrad)) > 1e-12)
        rise = f.coreStep * inverse(f.groundGrad);
    BoardFinish finish = plainFinish(f, OpticalMaterial(solid.color, groundRoughness(solid.coarseness), 0.0, vec3(0.0)));
    basalt(localPosition, n, f.footprint, triangleCoord.x, rise, finish.material.baseColor, finish.normal,
           finish.material.roughness);
    return finish;
}

// Lay the selected solid material over the part that its bank leaves bare.
void addWallFinish(inout BoardFinish finish, Fragment f, float coating) {
    if (coating >= 1.0) return;
    MaterialLook solid = materials.looks[draw.material];
    vec3 rockColor = solid.color, rockNormal = f.smoothNormal;
    float rockRoughness = groundRoughness(solid.coarseness);
    if (solid.solidFinish == solidDressed) {
        dressedStone(localPosition, normalize(localDirection), f.footprint, rockColor, rockNormal, rockRoughness);
    } else if (solid.solidFinish != solidPlain) {
        mat3 toBoard = mat3(scene.worldToBoard);
        masonry(solid.solidFinish, localPosition, normalize(localDirection), toBoard * f.eye, toBoard * f.light,
                f.footprint, coating, rockColor, rockNormal, rockRoughness, finish.wallShading);
        // The established stone palette corresponds to the default wall tint.
        rockColor *= solid.color / linearRgb(vec3(wallBaseRed, wallBaseGreen, wallBaseBlue));
        rockRoughness = clamp(rockRoughness + 0.30 * (solid.coarseness - defaultCoarseness), 0.05, 1.0);
    }
    finish.material.baseColor = mix(rockColor, finish.material.baseColor, coating);
    finish.material.roughness = mix(rockRoughness, finish.material.roughness, coating);
    finish.normal = normalize(mix(rockNormal, finish.normal, coating));
    finish.fillNormal = finish.normal;
}

#endif
