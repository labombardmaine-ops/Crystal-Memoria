// v0.8.0 dev tool: a census of what the scene draws, to find geometry that wastes render time.
#include "Characters/CMHero.h"
#include "CrystalMemoria.h"
#include "ProceduralMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "UObject/UObjectIterator.h"

void ACMHero::CMRenderStats()
{
#if !UE_BUILD_SHIPPING
	struct FRow { int32 Comps = 0, Sections = 0, Shadow = 0; int64 Tris = 0; };
	TMap<FString, FRow> ByOwner;
	FRow All;
	struct FBig { FString Name; int64 Tris; };
	TArray<FBig> Big;
	const UWorld* W = GetWorld();
	for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
	{
		UPrimitiveComponent* C = *It;
		if (!C || C->GetWorld() != W || !C->IsRegistered() || !C->IsVisible() || C->bHiddenInGame) continue;
		int32 Sections = 0; int64 Tris = 0;
		if (const UProceduralMeshComponent* PM = Cast<UProceduralMeshComponent>(C))
		{
			for (int32 I = 0; I < PM->GetNumSections(); ++I)
			{
				const FProcMeshSection* S = const_cast<UProceduralMeshComponent*>(PM)->GetProcMeshSection(I);
				if (S && S->ProcIndexBuffer.Num() > 0 && S->bSectionVisible) { ++Sections; Tris += S->ProcIndexBuffer.Num() / 3; }
			}
		}
		else if (const UStaticMeshComponent* SM = Cast<UStaticMeshComponent>(C))
		{
			const UStaticMesh* M = SM->GetStaticMesh();
			const FStaticMeshRenderData* RD = M ? M->GetRenderData() : nullptr;
			if (RD && RD->LODResources.Num() > 0)
			{
				const FStaticMeshLODResources& L = RD->LODResources[0];
				const int32 Inst = Cast<UInstancedStaticMeshComponent>(SM) ? Cast<UInstancedStaticMeshComponent>(SM)->GetInstanceCount() : 1;
				Sections = L.Sections.Num();
				Tris = (int64)L.GetNumTriangles() * Inst;
			}
		}
		else if (const USkeletalMeshComponent* SK = Cast<USkeletalMeshComponent>(C)) { Sections = SK->GetNumMaterials(); }
		else { Sections = 1; }
		if (Sections == 0) continue;
		const AActor* O = C->GetOwner();
		FRow& R = ByOwner.FindOrAdd(FString::Printf(TEXT("%s / %s"), O ? *O->GetClass()->GetName() : TEXT("-"), *C->GetClass()->GetName()));
		Big.Add({ FString::Printf(TEXT("%s.%s"), O ? *O->GetName() : TEXT("-"), *C->GetName()), Tris });
		for (FRow* X : { &R, &All }) { X->Comps++; X->Sections += Sections; X->Tris += Tris; X->Shadow += C->CastShadow ? Sections : 0; }
	}
	ByOwner.ValueSort([](const FRow& A, const FRow& B) { return A.Sections > B.Sections; });
	UE_LOG(LogCrystal, Log, TEXT("RenderStats: %d components, %d mesh sections (about the draw calls per pass), %lld triangles, %d sections cast shadows"), All.Comps, All.Sections, All.Tris, All.Shadow);
	int32 N = 0;
	for (const auto& P : ByOwner)
	{
		UE_LOG(LogCrystal, Log, TEXT("RenderStats:   %-52s %5d comps %6d sections %9lld tris %5d shadow"), *P.Key, P.Value.Comps, P.Value.Sections, P.Value.Tris, P.Value.Shadow);
		if (++N >= 25) break;
	}
	Big.Sort([](const FBig& A, const FBig& B) { return A.Tris > B.Tris; });
	for (int32 I = 0; I < FMath::Min(12, Big.Num()); ++I) { UE_LOG(LogCrystal, Log, TEXT("RenderStats: biggest %-60s %9lld tris"), *Big[I].Name, Big[I].Tris); }
#endif
}
