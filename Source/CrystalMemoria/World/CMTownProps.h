#pragma once

#include "CoreMinimal.h"
#include "Voxel/CMVoxelTypes.h"
#include "World/CMTileMap.h"

/**
 * v0.8 town scenery from a map's [props] section: the manor, the watchtower, the stable, the
 * gatehouse, the well, market stalls, the crane, the fallen tree and the rockslide, and so on.
 * They are voxels built into the terrain chunks (Solid collides, Decor does not); the cargo ship
 * is its own mesh riding the swell (BuildShip, used by ACMArea::BuildSea).
 */
namespace CMTownProps
{
	/** How many voxels a terrain prop of this type stands above its ground (0: not a terrain prop). */
	CRYSTALMEMORIA_API int32 Height(FName Type);

	/**
	 * Builds one prop into a chunk's grids; (OX, OY) is the world voxel at the grids' (0, 0) and Z0
	 * the first empty voxel above the prop's ground. Voxels outside the grids are dropped, so a prop
	 * straddling chunks is built once per chunk.
	 */
	CRYSTALMEMORIA_API void Build(FCMVoxelGrid& Solid, FCMVoxelGrid& Decor, FCMVoxelGrid& Block, int32 OX, int32 OY, int32 Z0, const FCMPropEntry& P, const FCMTileMap& Map);

	/** The cargo ship, centered in G (its long axis along X); Z0 is the waterline. */
	CRYSTALMEMORIA_API void BuildShip(FCMVoxelGrid& G, int32 Z0, int32 Masts);
}
