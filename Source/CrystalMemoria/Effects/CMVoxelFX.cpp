#include "Effects/CMVoxelFX.h"
#include "World/CMArea.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"

UCMVoxelFX* UCMVoxelFX::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UCMVoxelFX>() : nullptr;
}

ACMArea* UCMVoxelFX::GetArea() const
{
	if (!CachedArea.IsValid())
	{
		for (TActorIterator<ACMArea> It(GetWorld()); It; ++It) { CachedArea = *It; break; }
	}
	return CachedArea.Get();
}

float UCMVoxelFX::GroundZ(const FVector& P) const
{
	if (const ACMArea* A = GetArea())
	{
		const FIntPoint T = A->WorldToTile(P);
		const TCHAR C = A->GetMap().TerrainAt(T.X, T.Y);
		const float Z = A->TileToWorld(T).Z;
		// Water sits below the bank; let debris sink a little there.
		return (C == 'W' || C == 'w') ? Z - 30.f : Z;
	}
	return P.Z - 1000.f;
}

FLinearColor UCMVoxelFX::DustColor(const FVector& P) const
{
	FLinearColor C(0.78f, 0.7f, 0.55f); // light tan
	if (const ACMArea* A = GetArea())
	{
		const FIntPoint T = A->WorldToTile(P);
		switch (A->GetMap().TerrainAt(T.X, T.Y))
		{
		case 'G': case 'g': case 'T': case 'E': C = FLinearColor(0.62f, 0.7f, 0.42f); break;   // green-tan
		case 'S': case 'X': C = FLinearColor(0.9f, 0.82f, 0.6f); break;
		case 'N': C = FLinearColor(0.42f, 0.32f, 0.22f); break;                       // sand
		case 'D': case 'U': case 'V': C = FLinearColor(0.6f, 0.46f, 0.3f); break;                                  // dirt path
		case 'P': case 'Q': case 'M': C = FLinearColor(0.72f, 0.72f, 0.74f); break;                                // plaza stone
		case 'B': case 'K': case 'F': C = FLinearColor(0.62f, 0.48f, 0.32f); break;            // planks
		case 'W': case 'w': C = FLinearColor(0.75f, 0.88f, 1.f); break;                                  // spray
		case 'R': C = FLinearColor(0.7f, 0.56f, 0.4f); break;
		default: break;
		}
	}
	// Lighten a touch and convert to linear (palette values above are sRGB-ish).
	C = FMath::Lerp(C, FLinearColor::White, 0.12f);
	return FLinearColor(FMath::Pow(C.R, 2.2f), FMath::Pow(C.G, 2.2f), FMath::Pow(C.B, 2.2f), 1.f);
}

bool UCMVoxelFX::EnsureComponent()
{
	if (ISM) return true;
	UWorld* World = GetWorld();
	if (!World) return false;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_VoxelDebris.M_VoxelDebris"));
	if (!Cube || !Mat) return false;

	FActorSpawnParameters SP;
	SP.ObjectFlags |= RF_Transient;
	Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP);
	if (!Holder) return false;
	ISM = NewObject<UInstancedStaticMeshComponent>(Holder, TEXT("VoxelFX"));
	ISM->SetStaticMesh(Cube);
	ISM->SetMaterial(0, Mat);
	ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ISM->SetCanEverAffectNavigation(false);
	ISM->SetCastShadow(true);
	ISM->bDisableCollision = true;
	ISM->SetNumCustomDataFloats(5);
	ISM->SetMobility(EComponentMobility::Movable);
	Holder->SetRootComponent(ISM);
	ISM->RegisterComponent();
	return true;
}

void UCMVoxelFX::Add(const FCMVoxelParticle& P)
{
	if (!EnsureComponent()) return;
	int32 Index;
	if (FreeList.Num() > 0) { Index = FreeList.Pop(EAllowShrinking::No); }
	else if (Slots.Num() < MaxParticles)
	{
		Index = Slots.AddDefaulted();
		ISM->AddInstance(FTransform(FQuat::Identity, P.Location, FVector::ZeroVector), true);
	}
	else
	{
		// Full: recycle the oldest-ish slot (round robin).
		Index = NextRecycle;
		NextRecycle = (NextRecycle + 1) % Slots.Num();
		if (Slots[Index].bAlive) { --Alive; }
	}
	FSlot& S = Slots[Index];
	S.P = P;
	S.Age = 0.f;
	S.Bounces = 0;
	S.Rot = FQuat(FVector(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f)).GetSafeNormal(), FMath::FRandRange(0.f, PI));
	S.SpinAxis = FMath::VRand();
	S.bAlive = true;
	++Alive;
	bDirty = true;
}

void UCMVoxelFX::Dust(const FVector& Ground, int32 Count, float Spread, float Size, float Life, const FVector& Dir)
{
	// Skip effects far from the player's view.
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (const APawn* Pawn = PC->GetPawn())
		{
			if (FVector::DistSquared2D(Pawn->GetActorLocation(), Ground) > FMath::Square(4500.f)) return;
		}
	}
	const FLinearColor Base = DustColor(Ground);
	for (int32 I = 0; I < Count; ++I)
	{
		FCMVoxelParticle P;
		const FVector2D R = FMath::RandPointInCircle(1.f);
		P.Location = Ground + FVector(R.X * 18.f, R.Y * 18.f, FMath::FRandRange(2.f, 10.f));
		P.Velocity = FVector(R.X, R.Y, 0.f) * Spread + Dir + FVector(0, 0, FMath::FRandRange(60.f, 160.f));
		const float V = FMath::FRandRange(0.88f, 1.1f);
		P.Color = FLinearColor(Base.R * V, Base.G * V, Base.B * V, 1.f);
		P.Size = Size * FMath::FRandRange(0.75f, 1.25f);
		P.Life = Life * FMath::FRandRange(0.8f, 1.2f);
		P.FadeStart = 0.25f;
		P.Gravity = -40.f;
		P.Drag = 4.f;
		P.Grow = Size * 0.8f;
		P.SpinSpeed = FMath::FRandRange(-180.f, 180.f);
		Add(P);
	}
}

void UCMVoxelFX::DustRing(const FVector& Ground, int32 Count, float Speed, float Size, float Life)
{
	if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (const APawn* Pawn = PC->GetPawn())
		{
			if (FVector::DistSquared2D(Pawn->GetActorLocation(), Ground) > FMath::Square(4500.f)) return;
		}
	}
	const FLinearColor Base = DustColor(Ground);
	for (int32 I = 0; I < Count; ++I)
	{
		const float A = 2.f * PI * (I + FMath::FRand() * 0.6f) / Count;
		const FVector Out(FMath::Cos(A), FMath::Sin(A), 0.f);
		FCMVoxelParticle P;
		P.Location = Ground + Out * 20.f + FVector(0, 0, 4.f);
		P.Velocity = Out * Speed * FMath::FRandRange(0.8f, 1.2f) + FVector(0, 0, FMath::FRandRange(30.f, 90.f));
		const float V = FMath::FRandRange(0.88f, 1.1f);
		P.Color = FLinearColor(Base.R * V, Base.G * V, Base.B * V, 1.f);
		P.Size = Size * FMath::FRandRange(0.75f, 1.25f);
		P.Life = Life * FMath::FRandRange(0.8f, 1.2f);
		P.FadeStart = 0.3f;
		P.Gravity = -30.f;
		P.Drag = 4.5f;
		P.Grow = Size * 0.7f;
		P.SpinSpeed = FMath::FRandRange(-180.f, 180.f);
		Add(P);
	}
}

void UCMVoxelFX::Tick(float DeltaTime)
{
	if (!ISM || Slots.Num() == 0) { bDirty = false; return; }
	DeltaTime = FMath::Min(DeltaTime, 0.05f);

	Xforms.SetNum(Slots.Num(), EAllowShrinking::No);
	float Data[5];
	for (int32 I = 0; I < Slots.Num(); ++I)
	{
		FSlot& S = Slots[I];
		if (!S.bAlive)
		{
			Xforms[I] = FTransform(FQuat::Identity, FVector(0, 0, -100000.f), FVector::ZeroVector);
			continue;
		}
		FCMVoxelParticle& P = S.P;
		S.Age += DeltaTime;
		const float T = S.Age / FMath::Max(0.01f, P.Life);
		if (T >= 1.f)
		{
			S.bAlive = false;
			--Alive;
			FreeList.Add(I);
			Xforms[I] = FTransform(FQuat::Identity, FVector(0, 0, -100000.f), FVector::ZeroVector);
			continue;
		}

		// Motion.
		P.Velocity.Z -= P.Gravity * DeltaTime;
		if (P.Drag > 0.f) { P.Velocity *= FMath::Max(0.f, 1.f - P.Drag * DeltaTime); }
		P.Location += P.Velocity * DeltaTime;
		P.Size += P.Grow * DeltaTime;
		if (P.bBounce)
		{
			const float Floor = GroundZ(P.Location) + P.Size * 0.5f;
			if (P.Location.Z < Floor && P.Velocity.Z < 0.f)
			{
				P.Location.Z = Floor;
				if (S.Bounces < 2 && P.Velocity.Z < -120.f)
				{
					P.Velocity.Z *= -0.38f;
					P.Velocity.X *= 0.6f; P.Velocity.Y *= 0.6f;
					P.SpinSpeed *= 0.6f;
					++S.Bounces;
				}
				else
				{
					P.Velocity = FVector(P.Velocity.X * 0.5f, P.Velocity.Y * 0.5f, 0.f);
					P.Gravity = 0.f;
					P.Drag = FMath::Max(P.Drag, 5.f);
					P.SpinSpeed = 0.f;
				}
			}
		}
		if (P.SpinSpeed != 0.f)
		{
			S.Rot = FQuat(S.SpinAxis, FMath::DegreesToRadians(P.SpinSpeed) * DeltaTime) * S.Rot;
		}
		P.Glow = FMath::Max(P.MinGlow, P.Glow - P.GlowDecay * DeltaTime);

		// Shrink and fade over the last part of the life.
		const float F = FMath::Clamp((T - P.FadeStart) / FMath::Max(0.01f, 1.f - P.FadeStart), 0.f, 1.f);
		const float Scale = P.Size * (1.f - 0.6f * F) / 100.f; // engine cube is 1 m
		Xforms[I] = FTransform(S.Rot, P.Location, FVector(Scale));

		FLinearColor Col = P.Color;
		if (P.bColorOverLife) { Col = T < 0.5f ? FMath::Lerp(P.Color, P.ColorMid, T * 2.f) : FMath::Lerp(P.ColorMid, P.ColorEnd, T * 2.f - 1.f); }
		Data[0] = Col.R; Data[1] = Col.G; Data[2] = Col.B;
		Data[3] = F; Data[4] = P.Glow;
		ISM->SetCustomData(I, MakeArrayView(Data, 5), false);
	}
	ISM->BatchUpdateInstancesTransforms(0, Xforms, true, false, true);
	ISM->MarkRenderStateDirty();
	bDirty = Alive > 0;
}
