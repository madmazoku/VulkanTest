#pragma once
#include "check.h"
namespace vt::checks
{
// Print the values stored in baselines.inc.
void printBoardBaselines();

// altar_checks.cpp
void altarChecks();
void altarRuneChecks();

// baseline_checks.cpp
void baselineChecks();

// floor_cut_checks.cpp
void floorCutChecks();

// floor_material_checks.cpp
void floorMaterialMapChecks();

// layout_mesh_checks.cpp
void layoutMeshChecks();

// mesh_checks.cpp
void meshChecks();
void floorPatchChecks();

// owner_checks.cpp
void triangleOwnerChecks();

// terrain_checks.cpp
void levelTerrainChecks();
void reliefChecks();
void shortWaveChecks();
void reliefRouteChecks();
void reliefEnclosureChecks();
void localReliefChecks();

// wall_checks.cpp
void innerWallChecks();
void wallProfileChecks();
} // namespace vt::checks
