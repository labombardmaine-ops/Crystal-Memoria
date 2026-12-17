#include "World/CMModelProp.h"
#include "CrystalMemoria.h"
#include "Voxel/CMVoxelMesher.h"
#include "Voxel/CMVoxelTypes.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Base64.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

/** One model file, read once and shared by every prop that uses it. */
struct FCMPropModel
{
	struct FPart
	{
		FName Name;
		int32 Parent = INDEX_NONE;   // index into Parts (parents come first)
		FVector Offset = FVector::ZeroVector, Pivot = FVector::ZeroVector; // voxels
		FCMVoxelGrid Grid;           // game palette indices
		bool bHidden = false;
	};
	struct FTrack
	{
		int32 Part = INDEX_NONE;
		TArray<float> Keys;          // per frame: pitch, yaw, roll, x, y, z
	};
	FString Kind;
	float Vox = 12.5f;
	FBox Bounds = FBox(ForceInit);
	float DeckTop = -1.f;
	TArray<FPart> Parts;
	float Fps = 30.f;
	int32 Frames = 0;
	bool bLoop = true;
	TArray<FTrack> Tracks;
};

namespace
{
	FVector JVec(const TSharedPtr<FJsonObject>& O, const TCHAR* F, const FVector& Default = FVector::ZeroVector)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O->TryGetArrayField(F, A) || A->Num() < 3) return Default;
		return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
	}

	TSharedPtr<const FCMPropModel> LoadModel(FName Model)
	{
		static TMap<FName, TSharedPtr<const FCMPropModel>> Cache;
		if (const TSharedPtr<const FCMPropModel>* Hit = Cache.Find(Model)) return *Hit;
		TSharedPtr<FCMPropModel> M;
		const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Models"), TEXT("Props"), Model.ToString() + TEXT(".cmmodel.json"));
		FString Text;
		TSharedPtr<FJsonObject> J;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid())
		{
			UE_LOG(LogCrystal, Error, TEXT("ModelProp: can't read %s"), *Path);
			Cache.Add(Model, nullptr);
			return nullptr;
		}
		M = MakeShared<FCMPropModel>();
		J->TryGetStringField(TEXT("kind"), M->Kind);
		if (J->HasField(TEXT("voxelSize"))) { M->Vox = (float)J->GetNumberField(TEXT("voxelSize")); }
		if (J->HasField(TEXT("deckTop"))) { M->DeckTop = (float)J->GetNumberField(TEXT("deckTop")); }
		const TSharedPtr<FJsonObject>* B = nullptr;
		if (J->TryGetObjectField(TEXT("bounds"), B)) { M->Bounds = FBox(JVec(*B, TEXT("min")), JVec(*B, TEXT("max"))); }

		// The model's own palette, mapped onto the game's (new colours are added to it).
		TArray<uint8> Pal;
		for (const TSharedPtr<FJsonValue>& CV : J->GetArrayField(TEXT("palette")))
		{
			const TArray<TSharedPtr<FJsonValue>>& C = CV->AsArray();
			Pal.Add(Pal.Num() == 0 ? (uint8)0 : CMPal::AddColor(FColor((uint8)C[0]->AsNumber(), (uint8)C[1]->AsNumber(), (uint8)C[2]->AsNumber())));
		}

		// Parts, ordered so each parent comes before its children.
		TArray<TSharedPtr<FJsonObject>> Src;
		for (const TSharedPtr<FJsonValue>& PV : J->GetArrayField(TEXT("parts"))) { Src.Add(PV->AsObject()); }
		TMap<FString, int32> Index;
		TArray<bool> Done; Done.Init(false, Src.Num());
		for (int32 Pass = 0; Pass < Src.Num() + 1; ++Pass)
		{
			for (int32 I = 0; I < Src.Num(); ++I)
			{
				if (Done[I]) continue;
				const TSharedPtr<FJsonObject>& P = Src[I];
				FString ParentName;
				const bool bChild = P->TryGetStringField(TEXT("parent"), ParentName) && !ParentName.IsEmpty();
				const int32* Idx = bChild ? Index.Find(ParentName) : nullptr;
				if (bChild && !Idx && Pass < Src.Num()) continue; // parent not placed yet
				FCMPropModel::FPart& Part = M->Parts.AddDefaulted_GetRef();
				Part.Name = FName(*P->GetStringField(TEXT("name")));
				Part.Parent = Idx ? *Idx : INDEX_NONE;
				Part.Offset = JVec(P, TEXT("offset"));
				Part.Pivot = JVec(P, TEXT("pivot"));
				P->TryGetBoolField(TEXT("hidden"), Part.bHidden);
				const FVector Size = JVec(P, TEXT("size"), FVector(1));
				Part.Grid.Init(FMath::Max(1, FMath::RoundToInt(Size.X)), FMath::Max(1, FMath::RoundToInt(Size.Y)), FMath::Max(1, FMath::RoundToInt(Size.Z)));
				TArray<uint8> Bytes;
				FBase64::Decode(P->GetStringField(TEXT("voxels")), Bytes);
				int32 K = 0;
				for (int32 R = 0; R + 1 < Bytes.Num(); R += 2)
				{
					const uint8 Col = Pal.IsValidIndex(Bytes[R + 1]) ? Pal[Bytes[R + 1]] : 0;
					for (int32 N = 0; N < Bytes[R] && K < Part.Grid.Data.Num(); ++N) { Part.Grid.Data[K++] = Col; }
				}
				Index.Add(Part.Name.ToString(), M->Parts.Num() - 1);
				Done[I] = true;
			}
		}

		// The first baked clip (plants sway, creatures idle). "_root" tracks are not used by props.
		const TSharedPtr<FJsonObject>* Baked = nullptr;
		if (J->TryGetObjectField(TEXT("baked"), Baked) && (*Baked)->Values.Num() > 0)
		{
			const TSharedPtr<FJsonObject> Clip = (*Baked)->Values.CreateConstIterator().Value()->AsObject();
			if (Clip.IsValid())
			{
				M->Fps = FMath::Max(1.f, (float)Clip->GetNumberField(TEXT("fps")));
				M->Frames = (int32)Clip->GetNumberField(TEXT("frames"));
				Clip->TryGetBoolField(TEXT("loop"), M->bLoop);
				const TSharedPtr<FJsonObject>* Tracks = nullptr;
				if (Clip->TryGetObjectField(TEXT("tracks"), Tracks))
				{
					for (const TPair<FString, TSharedPtr<FJsonValue>>& T : (*Tracks)->Values)
					{
						const int32* Idx = Index.Find(T.Key);
						if (!Idx) continue;
						FCMPropModel::FTrack& Tr = M->Tracks.AddDefaulted_GetRef();
						Tr.Part = *Idx;
						for (const TSharedPtr<FJsonValue>& V : T.Value->AsArray()) { Tr.Keys.Add((float)V->AsNumber()); }
						if (Tr.Keys.Num() < M->Frames * 6) { M->Tracks.Pop(); }
					}
				}
			}
		}
		if (!M->Bounds.IsValid) { M->Bounds = FBox(FVector(-50, -50, 0), FVector(50, 50, 100)); }
		UE_LOG(LogCrystal, Log, TEXT("ModelProp: %s, %d parts, %d animated, %s"), *Model.ToString(), M->Parts.Num(), M->Tracks.Num(), *M->Kind);
		Cache.Add(Model, M);
		return M;
	}
}

bool ACMModelProp::GetBounds(FName Model, FBox& OutBounds)
{
	const TSharedPtr<const FCMPropModel> M = LoadModel(Model);
	if (!M.IsValid()) return false;
	OutBounds = M->Bounds;
	return true;
}

float ACMModelProp::GetDeckTop(FName Model)
{
	const TSharedPtr<const FCMPropModel> M = LoadModel(Model);
	return M.IsValid() ? M->DeckTop : -1.f;
}

ACMModelProp::ACMModelProp()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Root->SetMobility(EComponentMobility::Movable);
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetupAttachment(Root);
	Blocker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Blocker->SetCanEverAffectNavigation(false);
}

void ACMModelProp::BeginPlay()
{
	Super::BeginPlay();
	if (!FMath::IsNearlyEqual(Scale, 1.f)) { SetActorScale3D(FVector(Scale)); }
	Build();
}

void ACMModelProp::Build()
{
	Data = LoadModel(Model);
	if (!Data.IsValid()) return;
	const FCMPropModel& M = *Data;
	ECMPropCollision Col = Collision;
	if (Col == ECMPropCollision::Auto) { Col = M.Kind == TEXT("structure") ? ECMPropCollision::Voxel : (M.Kind == TEXT("prop") || M.Kind == TEXT("terrain")) ? ECMPropCollision::Box : ECMPropCollision::None; }

	TArray<USceneComponent*> Comps;
	for (int32 I = 0; I < M.Parts.Num(); ++I)
	{
		const FCMPropModel::FPart& P = M.Parts[I];
		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, FName(*FString::Printf(TEXT("Part_%s"), *P.Name.ToString())));
		Mesh->SetupAttachment(P.Parent != INDEX_NONE ? Comps[P.Parent] : Root.Get());
		Mesh->SetRelativeLocation(P.Offset * M.Vox);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(true);
		Mesh->bUseAsyncCooking = true;
		if (Col == ECMPropCollision::Voxel) { Mesh->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName); }
		else { Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision); }
		Mesh->RegisterComponent();
		if (!P.Grid.IsEmpty()) { CMVoxelMesher::BuildSection(Mesh, 0, P.Grid, M.Vox, -P.Pivot * M.Vox, Col == ECMPropCollision::Voxel, Material); }
		if (P.bHidden) { Mesh->SetVisibility(false, false); }
		Comps.Add(Mesh);
		PartMeshes.Add(Mesh);
		Rest.Add(P.Offset * M.Vox);
		Track.Add(INDEX_NONE);
	}
	for (int32 T = 0; T < M.Tracks.Num(); ++T) { if (Track.IsValidIndex(M.Tracks[T].Part)) { Track[M.Tracks[T].Part] = T; } }

	if (Col == ECMPropCollision::Box)
	{
		// A box a little inside the outline, so the hero can brush the edges.
		const FVector Ext = M.Bounds.GetExtent() * FVector(0.85f, 0.85f, 1.f);
		Blocker->SetBoxExtent(Ext);
		Blocker->SetRelativeLocation(M.Bounds.GetCenter());
		Blocker->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	}

	if (M.Tracks.Num() > 0 && M.Frames > 1)
	{
		const float Dur = M.Frames / M.Fps;
		AnimT = AnimStart >= 0.f ? AnimStart : FMath::FRandRange(0.f, Dur);
		SetActorTickEnabled(true);
		SetActorTickInterval(1.f / 30.f);
	}
}

void ACMModelProp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Data.IsValid()) return;
	const FCMPropModel& M = *Data;
	AnimT += FMath::Min(DeltaSeconds, 0.1f);
	// Far from the camera nobody sees a sway: don't move the parts.
	if (const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0))
	{
		if (FVector::DistSquared(Cam->GetCameraLocation(), GetActorLocation()) > FMath::Square(4500.f)) return;
	}
	const float F = AnimT * M.Fps;
	int32 F0, F1;
	float A;
	if (M.bLoop)
	{
		const float W = FMath::Fmod(F, (float)M.Frames);
		F0 = FMath::Clamp(FMath::FloorToInt(W), 0, M.Frames - 1); F1 = (F0 + 1) % M.Frames; A = W - F0;
	}
	else
	{
		const float W = FMath::Min(F, (float)(M.Frames - 1));
		F0 = FMath::Clamp(FMath::FloorToInt(W), 0, M.Frames - 1); F1 = FMath::Min(F0 + 1, M.Frames - 1); A = W - F0;
	}
	for (int32 I = 0; I < PartMeshes.Num(); ++I)
	{
		if (Track[I] == INDEX_NONE || !PartMeshes[I]) continue;
		const TArray<float>& K = M.Tracks[Track[I]].Keys;
		float V[6];
		for (int32 C = 0; C < 6; ++C) { V[C] = FMath::Lerp(K[F0 * 6 + C], K[F1 * 6 + C], A); }
		PartMeshes[I]->SetRelativeLocationAndRotation(Rest[I] + FVector(V[3], V[4], V[5]), FRotator(V[0], V[1], V[2]));
	}
}
