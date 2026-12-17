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

	/**
	 * Faces at the grid's border that nobody can see, for terrain chunks: the side walls at the
	 * seams between chunks (the neighbour chunk's ground fills the other side) and the underside of
	 * the chunk. Side[i] (0: -X, 1: +X, 2: -Y, 3: +Y) gives, for each cell along that border (Y for
	 * the X sides, X for the Y sides), how many voxels up from Z 0 the ground just outside is
	 * certainly solid: a face there below that height is left out. An empty array culls nothing.
	 */
	struct FHiddenBounds
	{
		bool bBottom = false;
		TArray<int16> Side[4];
	};
	CRYSTALMEMORIA_API void Build(const FCMVoxelGrid& Grid, float VoxelSize, const FVector& Origin, FCMMeshData& Out, bool bEdgesAtBounds, const FHiddenBounds* Hidden);

	/** Uploads mesh data into a section, with the voxel-look channels (UV1..UV3). */
	CRYSTALMEMORIA_API void CreateSection(UProceduralMeshComponent* Comp, int32 Section, const FCMMeshData& Data, bool bCollision);

	/** Convenience: builds the grid into a section of a procedural mesh component. */
	CRYSTALMEMORIA_API void BuildSection(UProceduralMeshComponent* Comp, int32 Section, const FCMVoxelGrid& Grid,
		float VoxelSize, const FVector& Origin, bool bCollision, UMaterialInterface* Material);
}
