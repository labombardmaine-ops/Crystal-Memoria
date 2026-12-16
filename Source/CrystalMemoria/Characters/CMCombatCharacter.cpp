#include "Characters/CMCombatCharacter.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "Dom/JsonObject.h"
#include "Game/CMSfx.h"
#include "Effects/CMVoxelFX.h"
#include "Voxel/CMVoxelMesher.h"
#include "ProceduralMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "HAL/IConsoleManager.h"
#include "Characters/CMHero.h"

static TAutoConsoleVariable<float> CVarSeeThrough(TEXT("cm.SeeThrough"), 0.f,
	TEXT("v0.7.8: how far a big creature's parts fade when they hide the hero from the camera (0 off: it stays solid, 1 gone)."));
static TAutoConsoleVariable<int32> CVarSeeOutline(TEXT("cm.SeeThrough.Outline"), 1,
	TEXT("v0.7.8: draw the hero's gold silhouette over a big creature that hides him (0 off)."));

void ACMCombatCharacter::UpdateSeeThrough(float DeltaSeconds)
{
	static UMaterialInterface* FadeBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_VoxelFade.M_VoxelFade"));
	const APlayerCameraManager* Cam = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!FadeBase || !Cam || !Hero) return;
	SeeFade.SetNum(Parts.Num()); SeeOrigMat.SetNum(Parts.Num()); SeeMID.SetNum(Parts.Num());
	const FVector Eye = Cam->GetCameraLocation();
	// His feet, middle and head: any of them hidden counts.
	const FVector Mid = Hero->GetActorLocation();
	const FVector Pts[3] = { Mid - FVector(0, 0, 70.f), Mid, Mid + FVector(0, 0, 60.f) };
	const float Want = bDead ? 0.f : FMath::Clamp(CVarSeeThrough.GetValueOnGameThread(), 0.f, 0.95f);
	bool bAnyHides = false;
	for (int32 I = 0; I < Parts.Num(); ++I)
	{
		UProceduralMeshComponent* P = Parts[I];
		if (!P || !P->IsVisible()) continue;
		bool bHides = false;
		if (Want > 0.f || CVarSeeOutline.GetValueOnGameThread() != 0)
		{
			// The part's own (turned) box, a little shrunk, in its own space: only a part that really
			// stands between the camera and his body or head counts, not everything whose world box
			// happens to span the line.
			const FTransform Xf = P->GetComponentTransform();
			const FBox Lb = P->CalcBounds(FTransform::Identity).GetBox();
			if (Lb.IsValid)
			{
				const FBox B = Lb.ExpandBy(-Lb.GetExtent() * 0.12f);
				const FVector E = Xf.InverseTransformPosition(Eye);
				for (int32 K = 1; K < 3 && !bHides; ++K)
				{
					FVector HitL, HitN; float HitT;
					const FVector Pt = Xf.InverseTransformPosition(Pts[K]);
					bHides = B.IsInside(E) || (FMath::LineExtentBoxIntersection(B, E, Pt, FVector::ZeroVector, HitL, HitN, HitT) && HitT < 0.95f);
				}
			}
		}
		bAnyHides |= bHides;
		const float Old = SeeFade[I];
		const float New = FMath::FInterpConstantTo(Old, bHides && !bDead ? Want : 0.f, DeltaSeconds, bHides ? 4.f : 2.5f);
		SeeFade[I] = New;
		if (New <= 0.001f)
		{
			if (Old > 0.001f && SeeOrigMat[I]) { P->SetMaterial(0, SeeOrigMat[I]); }
			continue;
		}
		if (!SeeMID[I]) { SeeMID[I] = UMaterialInstanceDynamic::Create(FadeBase, this); }
		SeeMID[I]->SetScalarParameterValue(TEXT("Fade"), New);
		// (Re-taken each time: a part rebuilt with its own material, the phase-3 crystals say, keeps it.)
		if (P->GetMaterial(0) != SeeMID[I]) { SeeOrigMat[I] = P->GetMaterial(0); P->SetMaterial(0, SeeMID[I]); }
	}
	// And his silhouette drawn over it, so both read: the creature stays mostly solid.
	if (ACMHero* H = Cast<ACMHero>(const_cast<APawn*>(Hero))) { H->SetHiddenByBig(this, bAnyHides && !bDead && CVarSeeOutline.GetValueOnGameThread() != 0); }
}

ACMCombatCharacter::ACMCombatCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	BodyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BodyRoot"));
	BodyRoot->SetupAttachment(GetCapsuleComponent());

	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false;
	Move->MaxStepHeight = 30.f;
	Move->bConstrainToPlane = false;
	Move->GravityScale = 2.f;
	Move->BrakingDecelerationWalking = 4000.f;
	Move->GroundFriction = 10.f;
}

void ACMCombatCharacter::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;

	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel")))
	{
		BodyMaterial = UMaterialInstanceDynamic::Create(Base, this);
	}
	// Keep the voxel body's feet on the capsule bottom.
	BodyRoot->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	BuildBody();
}

UProceduralMeshComponent* ACMCombatCharacter::AddPart(FName Name, const FCMVoxelGrid& Grid, const FVector& Pivot,
	USceneComponent* Parent, const FVector& LocalOffsetVoxels)
{
	UProceduralMeshComponent* Part = NewObject<UProceduralMeshComponent>(this, Name);
	Part->SetupAttachment(Parent ? Parent : BodyRoot.Get());
	Part->SetRelativeLocation(LocalOffsetVoxels * BodyVoxelSize);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetCastShadow(true);
	Part->RegisterComponent();
	CMVoxelMesher::BuildSection(Part, 0, Grid, BodyVoxelSize, -Pivot * BodyVoxelSize, false, BodyMaterial);
	Parts.Add(Part);
	PartGrids.Add(Grid);
	PartPivots.Add(Pivot);
	return Part;
}

TMap<FName, UProceduralMeshComponent*> ACMCombatCharacter::LoadVoxelModel(const FString& Name, UMaterialInterface* GlowMaterial)
{
	TMap<FName, UProceduralMeshComponent*> Out;
	const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Models"), Name + TEXT(".cmvox"));
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *Path) || Lines.Num() < 3 || !Lines[0].StartsWith(TEXT("CMVOX")))
	{
		UE_LOG(LogTemp, Error, TEXT("LoadVoxelModel: can't read %s"), *Path);
		return Out;
	}
	auto Nums = [](const FString& L, int32 Skip)
	{
		TArray<FString> T; L.ParseIntoArrayWS(T);
		TArray<float> V;
		for (int32 I = Skip; I < T.Num(); ++I) { V.Add(FCString::Atof(*T[I])); }
		return V;
	};
	// v0.8.0: the model's own voxel size wins over the class default, so a model the Lab re-cuts to
	// another density keeps its real size: a "voxelsize <cm>" header line in the .cmvox, else
	// "voxelSize" in a <Name>.cmmodel.json next to it.
	{
		float Vox = 0.f;
		for (int32 I = 1; I < FMath::Min(Lines.Num(), 6); ++I)
		{
			if (Lines[I].StartsWith(TEXT("voxelsize"), ESearchCase::IgnoreCase)) { Vox = FCString::Atof(*Lines[I].RightChop(9).TrimStartAndEnd()); Lines.RemoveAt(I); break; }
		}
		if (Vox <= 0.f)
		{
			FString Js;
			const FString JPath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Models"), Name + TEXT(".cmmodel.json"));
			if (FFileHelper::LoadFileToString(Js, *JPath))
			{
				TSharedPtr<FJsonObject> J;
				if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Js), J) && J.IsValid() && J->HasField(TEXT("voxelSize"))) { Vox = (float)J->GetNumberField(TEXT("voxelSize")); }
			}
		}
		if (Vox > 0.1f && Vox < 50.f && !FMath::IsNearlyEqual(Vox * ModelVoxelScale, BodyVoxelSize, 0.001f))
		{
			UE_LOG(LogTemp, Log, TEXT("LoadVoxelModel %s: voxel size %.2f cm from the model x%.2f (class default %.2f)"), *Name, Vox, ModelVoxelScale, BodyVoxelSize);
			BodyVoxelSize = Vox * ModelVoxelScale;
		}
	}
	int32 Line = 1;
	TArray<float> O = Nums(Lines[Line++], 1);
	const FVector Origin(O[0], O[1], O[2]);
	const int32 NumColors = FCString::Atoi(*Lines[Line++].RightChop(7));
	TArray<uint8> Map;
	for (int32 I = 0; I < NumColors; ++I)
	{
		TArray<float> C = Nums(Lines[Line++], 0);
		Map.Add(CMPal::AddColor(FColor((uint8)C[0], (uint8)C[1], (uint8)C[2])));
	}
	TMap<FName, FVector> Pivots;
	while (Line < Lines.Num())
	{
		TArray<FString> T; Lines[Line++].ParseIntoArrayWS(T);
		if (T.Num() < 8 || T[0] != TEXT("part")) continue;
		const FName PartName(*T[1]);
		const FName Parent = T[2] == TEXT("-") ? NAME_None : FName(*T[2]);
		const FVector Pivot(FCString::Atof(*T[3]), FCString::Atof(*T[4]), FCString::Atof(*T[5]));
		const bool bGlow = FCString::Atoi(*T[6]) != 0;
		const int32 N = FCString::Atoi(*T[7]);
		TArray<FIntVector> Vox; TArray<uint8> Col;
		FIntVector Lo(MAX_int32), Hi(MIN_int32);
		for (int32 I = 0; I < N && Line < Lines.Num(); ++I)
		{
			TArray<FString> V; Lines[Line++].ParseIntoArrayWS(V);
			if (V.Num() < 4) continue;
			const FIntVector P(FCString::Atoi(*V[0]), FCString::Atoi(*V[1]), FCString::Atoi(*V[2]));
			Vox.Add(P); Col.Add(Map.IsValidIndex(FCString::Atoi(*V[3])) ? Map[FCString::Atoi(*V[3])] : 1);
			Lo = FIntVector(FMath::Min(Lo.X, P.X), FMath::Min(Lo.Y, P.Y), FMath::Min(Lo.Z, P.Z));
			Hi = FIntVector(FMath::Max(Hi.X, P.X), FMath::Max(Hi.Y, P.Y), FMath::Max(Hi.Z, P.Z));
		}
		if (Vox.Num() == 0) { Lo = Hi = FIntVector(0); }
		FCMVoxelGrid G(Hi.X - Lo.X + 1, Hi.Y - Lo.Y + 1, Hi.Z - Lo.Z + 1);
		for (int32 I = 0; I < Vox.Num(); ++I) { G.Set(Vox[I].X - Lo.X, Vox[I].Y - Lo.Y, Vox[I].Z - Lo.Z, Col[I]); }
		UProceduralMeshComponent* ParentComp = Parent.IsNone() ? nullptr : Out.FindRef(Parent);
		const FVector ParentPivot = ParentComp ? Pivots[Parent] : Origin;
		UProceduralMeshComponent* Part = AddPart(PartName, G, Pivot - FVector(Lo), ParentComp, Pivot - ParentPivot);
		if (bGlow && GlowMaterial) { Part->SetMaterial(0, GlowMaterial); }
		if (bGlow) { for (uint8 C : Col) { GlowColors.Add(C); } }
		Out.Add(PartName, Part);
		Pivots.Add(PartName, Pivot);
	}
	return Out;
}

FVector ACMCombatCharacter::FeetLocation() const
{
	return GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

void ACMCombatCharacter::BurstIntoVoxels(const FVector& Away, int32 MaxVoxels, bool bRadial, float Power, float LifeScale, uint8 GlowColor)
{
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!FX) return;
	const TArray<FLinearColor>& Pal = CMPal::LinearColors();

	int32 Total = 0;
	for (int32 I = 0; I < Parts.Num(); ++I)
	{
		if (!Parts[I] || !Parts[I]->IsVisible()) continue;
		for (const uint8 V : PartGrids[I].Data) { Total += V != 0; }
	}
	const float Keep = Total > MaxVoxels ? (float)MaxVoxels / Total : 1.f;
	const FVector Center = GetActorLocation();
	FVector Push = (Center - Away).GetSafeNormal2D();
	if (Push.IsNearlyZero()) { Push = FVector::ForwardVector; }

	for (int32 I = 0; I < Parts.Num(); ++I)
	{
		UProceduralMeshComponent* Part = Parts[I];
		if (!Part || !Part->IsVisible()) continue;
		const FCMVoxelGrid& G = PartGrids[I];
		const FTransform CT = Part->GetComponentTransform();
		const float Size = BodyVoxelSize * CT.GetScale3D().GetMax();
		for (int32 Z = 0; Z < G.SZ; ++Z)
			for (int32 Y = 0; Y < G.SY; ++Y)
				for (int32 X = 0; X < G.SX; ++X)
				{
					const uint8 V = G.Get(X, Y, Z);
					if (!V || (Keep < 1.f && FMath::FRand() > Keep)) continue;
					FCMVoxelParticle P;
					P.Location = CT.TransformPosition((FVector(X, Y, Z) + 0.5f - PartPivots[I]) * BodyVoxelSize);
					P.Color = Pal.IsValidIndex(V) ? Pal[V] : FLinearColor::White;
					P.Size = Size * 0.95f;
					const FVector Out = (P.Location - Center).GetSafeNormal();
					if (bRadial)
					{
						const FVector Flat = FVector(Out.X, Out.Y, 0.f).GetSafeNormal();
						P.Velocity = (Flat.IsNearlyZero() ? FMath::VRand() : Flat) * FMath::FRandRange(350.f, 1000.f) * Power
							+ FVector(0, 0, FMath::FRandRange(450.f, 1050.f) * Power) + FMath::VRand() * 120.f;
					}
					else
					{
						const FVector Dir = FRotator(FMath::FRandRange(12.f, 50.f), Push.Rotation().Yaw + FMath::FRandRange(-35.f, 35.f), 0.f).Vector();
						P.Velocity = Dir * FMath::FRandRange(380.f, 780.f) * Power + Out * 120.f;
					}
					P.Life = FMath::FRandRange(1.2f, 1.8f) * LifeScale;
					P.FadeStart = 0.55f;
					P.Gravity = 1500.f;
					P.Drag = 0.4f;
					P.Glow = 1.f;
					P.GlowDecay = 4.f;
					P.SpinSpeed = FMath::FRandRange(-600.f, 600.f);
					P.bBounce = true;
					if ((GlowColor != 0 && V == GlowColor) || GlowColors.Contains(V))
					{
						// Crystal shards: fly highest, keep glowing, fade last.
						P.Velocity.Z += FMath::FRandRange(500.f, 800.f) * Power;
						P.Size *= 1.25f;
						P.MinGlow = 0.6f;
						P.Life *= 1.35f;
						P.FadeStart = 0.7f;
					}
					FX->Add(P);
				}
	}
	BodyRoot->SetVisibility(false, true);
}

bool ACMCombatCharacter::IsInvulnerable() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() - LastHitTime < HitInvulnerability;
}

ECMHitResult ACMCombatCharacter::ReceiveHit(const FCMHit& Hit)
{
	if (bDead || IsInvulnerable()) return ECMHitResult::Ignored;
	if (!CanBeHurtBy(Hit))
	{
		OnBlocked(Hit);
		return ECMHitResult::Blocked;
	}

	const float Damage = FMath::Max(1.f, FMath::RoundToFloat(ModifyDamage(Hit, Hit.Damage)));
	Health = FMath::Max(0.f, Health - Damage);
	LastHitTime = GetWorld()->GetTimeSeconds();
	Flash(1.f);
	if (const FName S = GetHurtSound(); !S.IsNone()) { CMSfx::PlayAt(this, S, GetActorLocation(), 0.75f); }

	FVector Dir = Hit.Direction.GetSafeNormal2D();
	if (Dir.IsNearlyZero() && Hit.Source) { Dir = (GetActorLocation() - Hit.Source->GetActorLocation()).GetSafeNormal2D(); }
	LaunchCharacter(Dir * Hit.Knockback + FVector(0, 0, Hit.Knockback * 0.35f), true, true);

	OnHurt(Hit);
	if (Health <= 0.f)
	{
		Die(Hit);
		return ECMHitResult::Killed;
	}
	return ECMHitResult::Damaged;
}

void ACMCombatCharacter::OnBlocked(const FCMHit& Hit)
{
	CMSfx::PlayAt(this, TEXT("Block"), GetActorLocation(), 0.6f, 1.15f);
	Flash(0.6f, FLinearColor(0.6f, 0.8f, 1.f));
}

void ACMCombatCharacter::Heal(float Amount)
{
	if (bDead) return;
	Health = FMath::Min(MaxHealth, Health + Amount);
	Flash(0.5f, FLinearColor(0.4f, 1.f, 0.5f));
}

void ACMCombatCharacter::Die(const FCMHit& Hit)
{
	bDead = true;
	DeathTime = GetWorld()->GetTimeSeconds();
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
}

void ACMCombatCharacter::Flash(float Strength, FLinearColor Color)
{
	FlashAmount = Strength;
	if (BodyMaterial)
	{
		BodyMaterial->SetVectorParameterValue(TEXT("FlashColor"), Color);
	}
}

void ACMCombatCharacter::FaceYaw(float TargetYaw, float DeltaSeconds, float DegreesPerSecond, bool bSnap8)
{
	if (bSnap8) { TargetYaw = FMath::RoundToFloat(TargetYaw / 45.f) * 45.f; }
	const float Delta = FMath::FindDeltaAngleDegrees(BodyYaw, TargetYaw);
	const float StepDeg = DegreesPerSecond * DeltaSeconds;
	BodyYaw = FRotator::NormalizeAxis(BodyYaw + FMath::Clamp(Delta, -StepDeg, StepDeg));
	BodyRoot->SetRelativeRotation(FRotator(BodyRoot->GetRelativeRotation().Pitch, BodyYaw, BodyRoot->GetRelativeRotation().Roll));
}

void ACMCombatCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (FlashAmount > 0.f)
	{
		FlashAmount = FMath::Max(0.f, FlashAmount - DeltaSeconds * 6.f);
		if (BodyMaterial) { BodyMaterial->SetScalarParameterValue(TEXT("Flash"), FlashAmount); }
	}

	if (bDead && !bOwnDeathAnim)
	{
		// Shrink, spin and vanish.
		const float T = (GetWorld()->GetTimeSeconds() - DeathTime) / 0.5f;
		const float S = FMath::Max(0.01f, 1.f - T);
		BodyRoot->SetRelativeScale3D(FVector(S + T * 0.6f, S + T * 0.6f, S));
		BodyRoot->AddLocalRotation(FRotator(0, 900.f * DeltaSeconds, 0));
		if (BodyMaterial) { BodyMaterial->SetScalarParameterValue(TEXT("Flash"), FMath::Min(1.f, T * 2.f)); }
	}
}
