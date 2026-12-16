#pragma once

#include "CoreMinimal.h"

/**
 * v0.8.0 voxel look: the switches for M_Voxel's extras (cube edge highlights, fine surface
 * detail, glow), for the Graphics tab. Each is a console variable from 0 (off) to 1 (full):
 *   cm.VoxelEdges   outer cube edges catch a thin highlight
 *   cm.VoxelDetail  subtle blocky noise that breaks up big flat faces
 *   cm.VoxelGlow    crystals, fire, lamps and windows glow (with bloom, a real glow)
 * They reach the materials through MPC_World, so changing one takes effect at once.
 * The Options > Graphics "Voxel material detail" row (cm.VoxelMaterialQuality 0..2) drives all three.
 */
namespace CMVoxelLook
{
	/** One switch for all three: 0 low (flat look, glow halved), 1 medium (edges, no detail), 2 high (everything). */
	CRYSTALMEMORIA_API void SetQuality(int32 Level);
	/** The level that matches the current switches (2 when they are all on). */
	CRYSTALMEMORIA_API int32 GetQuality();

	/** Pushes the switches into the world's MPC_World (called every frame by the day/night cycle). */
	CRYSTALMEMORIA_API void Apply(UObject* WorldContext);
}
