#include "Voxel/CMVoxelLook.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialParameterCollection.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	TAutoConsoleVariable<float> CVarVoxelEdges(TEXT("cm.VoxelEdges"), 1.f,
		TEXT("Voxel look: outer cube edge highlights, 0 off .. 1 full."), ECVF_Default);
	TAutoConsoleVariable<float> CVarVoxelDetail(TEXT("cm.VoxelDetail"), 1.f,
		TEXT("Voxel look: fine blocky surface detail on big flat faces, 0 off .. 1 full."), ECVF_Default);
	TAutoConsoleVariable<float> CVarVoxelGlow(TEXT("cm.VoxelGlow"), 1.f,
		TEXT("Voxel look: glow of crystals, fire, lamps and windows, 0 off .. 1 full."), ECVF_Default);

	UMaterialParameterCollection* WorldMPC()
	{
		static TWeakObjectPtr<UMaterialParameterCollection> Cached;
		if (!Cached.IsValid()) { Cached = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Voxel/MPC_World.MPC_World")); }
		return Cached.Get();
	}
}

namespace CMVoxelLook
{
	void SetQuality(int32 Level)
	{
		Level = FMath::Clamp(Level, 0, 2);
		CVarVoxelEdges->Set(Level >= 1 ? 1.f : 0.f, ECVF_SetByGameSetting);
		CVarVoxelDetail->Set(Level >= 2 ? 1.f : 0.f, ECVF_SetByGameSetting);
		CVarVoxelGlow->Set(Level >= 1 ? 1.f : 0.5f, ECVF_SetByGameSetting);
	}

	int32 GetQuality()
	{
		if (CVarVoxelDetail.GetValueOnGameThread() > 0.5f) { return 2; }
		return CVarVoxelEdges.GetValueOnGameThread() > 0.5f ? 1 : 0;
	}

	void Apply(UObject* WorldContext)
	{
		// The Options > Graphics "Voxel material detail" row (Low / Medium / High) sets
		// cm.VoxelMaterialQuality 0..2; follow it whenever it changes. (Registered by the menu code.)
		static IConsoleVariable* MenuQuality = nullptr;
		static int32 LastMenuQuality = -1;
		if (!MenuQuality) { MenuQuality = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.VoxelMaterialQuality")); }
		if (MenuQuality)
		{
			const int32 Level = MenuQuality->GetInt();
			if (Level != LastMenuQuality) { LastMenuQuality = Level; SetQuality(Level); }
		}
		UMaterialParameterCollection* MPC = WorldMPC();
		if (!MPC || !WorldContext) { return; }
		// An MPC_World from before the voxel look has no such parameters: the materials then use their defaults.
		if (!MPC->GetScalarParameterByName(TEXT("VoxelEdges"))) { return; }
		UKismetMaterialLibrary::SetScalarParameterValue(WorldContext, MPC, TEXT("VoxelEdges"), FMath::Clamp(CVarVoxelEdges.GetValueOnGameThread(), 0.f, 1.f));
		UKismetMaterialLibrary::SetScalarParameterValue(WorldContext, MPC, TEXT("VoxelDetail"), FMath::Clamp(CVarVoxelDetail.GetValueOnGameThread(), 0.f, 1.f));
		UKismetMaterialLibrary::SetScalarParameterValue(WorldContext, MPC, TEXT("VoxelGlow"), FMath::Clamp(CVarVoxelGlow.GetValueOnGameThread(), 0.f, 2.f));
	}
}
