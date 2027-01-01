#pragma once
#include "check.h"
#include "level/level_definition.h"
namespace vt
{
class BoardMesh;
}
namespace vt::checks
{
// Print the values stored in baselines.inc.
void printBoardBaselines();

// altar_checks.cpp
void altarChecks();
void altarRuneChecks();

// baseline_checks.cpp
void baselineChecks();

// fill_checks.cpp
void areaFillChecks();

// floor_cut_checks.cpp
void floorCutChecks();

// floor_material_checks.cpp
void floorMaterialMapChecks();

// layout_mesh_checks.cpp
void layoutMeshChecks();

// mesh_checks.cpp
// Every edge of the floor belongs to two triangles, or to one at a pit and at the frame.
void checkFloorEdges(const BoardMesh& mesh);
void meshChecks();
void floorPatchChecks();

// owner_checks.cpp
void triangleOwnerChecks();

// pit_checks.cpp
// Two pits with inward curves in one area. Their contours run in opposite directions.
LevelDefinition makeBentPitLevel();
void pitShapeChecks();

// seat_checks.cpp
void seatShapeChecks();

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
void wallJointChecks();
void wallOverPitChecks();
void wallShapeChecks();
} // namespace vt::checks
