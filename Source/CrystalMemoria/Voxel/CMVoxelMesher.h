#pragma once

#include "Voxel/CMVoxelTypes.h"

class UProceduralMeshComponent;
class UMaterialInterface;

/** Greedy mesher: merges same-colored coplanar faces into larger quads. */
namespace CMVoxelMesher
{
	/**
	 * Builds a mesh for the grid. Voxel (0,0,0)'s minimum corner is placed at Origin (cm),
	 * each voxel is VoxelSize cm. Grid X/Y/Z map to Unreal X/Y/Z.
	 */
	CRYSTALMEMORIA_API void Build(const FCMVoxelGrid& Grid, float VoxelSize, const FVector& Origin, FCMMeshData& Out);

	/**
	 * v0.8.0 voxel look. bEdgesAtBounds: whether the grid's own border counts as open air for the
	 * edge highlights. True for props and characters; terrain chunks pass false so the seams
	 * between chunks do not get a bright line.
	 */
	CRYSTALMEMORIA_API void Build(const FCMVoxelGrid& Grid, float VoxelSize, const FVector& Origin, FCMMeshData& Out, bool bEdgesAtBounds);

	/** Uploads mesh data into a section, with the voxel-look channels (UV1..UV3). */
	CRYSTALMEMORIA_API void CreateSection(UProceduralMeshComponent* Comp, int32 Section, const FCMMeshData& Data, bool bCollision);

	/** Convenience: builds the grid into a section of a procedural mesh component. */
	CRYSTALMEMORIA_API void BuildSection(UProceduralMeshComponent* Comp, int32 Section, const FCMVoxelGrid& Grid,
		float VoxelSize, const FVector& Origin, bool bCollision, UMaterialInterface* Material);
}
