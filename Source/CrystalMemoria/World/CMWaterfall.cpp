#include "World/CMWaterfall.h"
#include "Effects/CMVoxelFX.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"

namespace
{
	/** Depth of the foam patch on the pool, from where the water lands (cm). */
	constexpr float PoolDepth = 150.f;
	/** The foam patch reaches this far past each side of the fall (cm). */
	constexpr float PoolSide = 45.f;
	/** Spray, splash, mist and ring voxels per second per meter of fall width. */
	const FVector4f Rates(5.f, 45.f, 5.f, 14.f);
}

ACMWaterfalls::ACMWaterfalls()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Sheet = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Sheet"));
	Sheet->SetupAttachment(Root);
	Sheet->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Sheet->SetCastShadow(false);
	// Drawn after the water surfaces it stands in, so the foot and the foam always show on top.
	Sheet->TranslucencySortPriority = 10;
}

void ACMWaterfalls::Build(const TArray<FFall>& InFalls, UMaterialInterface* Material)
{
	Falls = InFalls;
	Owed.Init(FVector4f(0.f, 0.f, 0.f, 0.f), Falls.Num());
	TArray<FVector> V, N;
	TArray<int32> Tri;
	TArray<FVector2D> UV;
	TArray<FLinearColor> Col;
	TArray<FProcMeshTangent> Tan;

	// A strip across the fall along a profile of (y, z) points; layer 0 front, 0.5 back.
	auto Strip = [&](float X0, float X1, const TArray<FVector2D>& Prof, const TArray<float>& Down, float Layer, float Width)
	{
		const int32 Base = V.Num();
		float Arc = 0.f;
		for (int32 I = 0; I < Prof.Num(); ++I)
		{
			if (I > 0) { Arc += FVector2D::Distance(Prof[I], Prof[I - 1]); }
			// Normal: the profile's direction turned toward the camera side (+Y).
			const FVector2D D = (Prof[FMath::Min(I + 1, Prof.Num() - 1)] - Prof[FMath::Max(I - 1, 0)]).GetSafeNormal();
			FVector Nrm(0.f, -D.Y, D.X);
			if (Nrm.Y < 0.f) { Nrm = -Nrm; }
			for (int32 S = 0; S < 2; ++S)
			{
				const float X = S == 0 ? X0 : X1;
				V.Add(FVector(X, Prof[I].X, Prof[I].Y));
				N.Add(Nrm);
				UV.Add(FVector2D(X - X0, Arc));
				Col.Add(FLinearColor(0.f, Down[I], Layer, Width / 1000.f));
				Tan.Add(FProcMeshTangent(1.f, 0.f, 0.f));
			}
		}
		for (int32 I = 0; I + 1 < Prof.Num(); ++I)
		{
			const int32 A = Base + I * 2;
			Tri.Append({ A, A + 2, A + 1, A + 1, A + 2, A + 3 });
		}
	};

	for (const FFall& F : Falls)
	{
		const float H = F.TopZ - F.PoolZ;
		const float W = F.X1 - F.X0;
		// Front sheet: the river slides over the lip, curls down and hangs a little out from the
		// rock, further the further it has fallen.
		TArray<FVector2D> Prof = { FVector2D(F.FaceY - 26.f, F.TopZ + 1.5f), FVector2D(F.FaceY - 10.f, F.TopZ + 2.f), FVector2D(F.FaceY + 1.f, F.TopZ + 1.f) };
		TArray<float> Down = { 0.f, 0.f, 0.f };
		TArray<FVector2D> Back;
		TArray<float> BackDown;
		for (float D = 5.f;; D += FMath::Clamp(D * 0.35f, 6.f, 30.f))
		{
			const bool bLast = D >= H + 6.f;
			const float DD = bLast ? H + 6.f : D;
			Prof.Add(FVector2D(F.FaceY + SheetOut(DD), F.TopZ - DD));
			Down.Add(FMath::Clamp(DD / H, 0.f, 1.f));
			Back.Add(FVector2D(F.FaceY + 2.f + 0.45f * (SheetOut(DD) - 4.f), F.TopZ - DD));
			BackDown.Add(FMath::Clamp(DD / H, 0.f, 1.f));
			if (bLast) break;
		}
		Strip(F.X0, F.X1, Prof, Down, 0.f, W);
		Strip(F.X0 + 3.f, F.X1 - 3.f, Back, BackDown, 0.5f, W - 6.f);

		// Foam patch on the pool, starting just behind where the sheet lands.
		const float Y0 = F.FaceY + SheetOut(H) - 12.f;
		const float PX0 = F.X0 - PoolSide, PX1 = F.X1 + PoolSide, Z = F.PoolZ + 1.5f;
		const int32 B = V.Num();
		const float PW = PX1 - PX0;
		const FVector Corners[4] = { FVector(PX0, Y0, Z), FVector(PX1, Y0, Z), FVector(PX1, Y0 + PoolDepth, Z), FVector(PX0, Y0 + PoolDepth, Z) };
		const FVector2D CornerUV[4] = { FVector2D(0, 0), FVector2D(PW, 0), FVector2D(PW, PoolDepth), FVector2D(0, PoolDepth) };
		for (int32 K = 0; K < 4; ++K)
		{
			V.Add(Corners[K]);
			N.Add(FVector::UpVector);
			UV.Add(CornerUV[K]);
			Col.Add(FLinearColor(0.f, PoolDepth / 1000.f, 1.f, PW / 1000.f));
			Tan.Add(FProcMeshTangent(1.f, 0.f, 0.f));
		}
		Tri.Append({ B, B + 2, B + 1, B, B + 3, B + 2 });
	}

	Sheet->ClearAllMeshSections();
	if (V.Num() > 0)
	{
		Sheet->CreateMeshSection_LinearColor(0, V, Tri, N, UV, Col, Tan, false);
		if (Material) { Sheet->SetMaterial(0, Material); }
	}
	SetActorTickEnabled(Falls.Num() > 0);
}

void ACMWaterfalls::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!Hero || !FX) return;
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	const FTransform& Xf = GetActorTransform();
	const FVector HL = Xf.InverseTransformPosition(Hero->GetActorLocation());
	for (int32 I = 0; I < Falls.Num(); ++I)
	{
		const FFall& F = Falls[I];
		const FVector C((F.X0 + F.X1) * 0.5f, F.FaceY, F.PoolZ);
		// Only falls near the hero spray (the camera never sees much further).
		if (FVector::DistSquared2D(C, HL) > FMath::Square(2400.f)) { Owed[I] = FVector4f(0.f, 0.f, 0.f, 0.f); continue; }
		Emit(F, Owed[I], Dt, FX);
	}
}

void ACMWaterfalls::Emit(const FFall& F, FVector4f& Acc, float Dt, UCMVoxelFX* FX)
{
	const FTransform& Xf = GetActorTransform();
	const float Meters = (F.X1 - F.X0) / 100.f;
	const float H = F.TopZ - F.PoolZ;
	const float ImpactY = F.FaceY + SheetOut(H);
	Acc += Rates * (Meters * Dt);
	auto RandX = [&F](float Inset) { return FMath::FRandRange(F.X0 + Inset, F.X1 - Inset); };
	auto Add = [&](FCMVoxelParticle& P, const FVector& LocalPos, const FVector& LocalVel)
	{
		P.Location = Xf.TransformPosition(LocalPos);
		P.Velocity = Xf.TransformVector(LocalVel);
		FX->Add(P);
	};
	// Spray tumbling off the lip.
	for (; Acc.X >= 1.f; Acc.X -= 1.f)
	{
		FCMVoxelParticle P;
		P.Color = FLinearColor(0.88f, 0.95f, 1.f);
		P.Size = FMath::FRandRange(3.f, 5.f);
		P.Life = FMath::FRandRange(0.35f, 0.6f);
		P.FadeStart = 0.4f;
		P.Gravity = 980.f;
		P.Glow = 0.3f; P.GlowDecay = 0.5f; P.MinGlow = 0.15f;
		Add(P, FVector(RandX(4.f), F.FaceY + 6.f, F.TopZ + 1.f), FVector(FMath::FRandRange(-10.f, 10.f), FMath::FRandRange(25.f, 60.f), FMath::FRandRange(0.f, 30.f)));
	}
	// White water thrown up where the sheet hits the pool.
	for (; Acc.Y >= 1.f; Acc.Y -= 1.f)
	{
		FCMVoxelParticle P;
		P.Color = FMath::RandBool() ? FLinearColor(0.93f, 0.97f, 1.f) : FLinearColor(0.75f, 0.9f, 0.97f);
		P.Size = FMath::FRandRange(4.f, 8.f);
		P.Life = FMath::FRandRange(0.45f, 0.8f);
		P.FadeStart = 0.3f;
		P.Gravity = 800.f;
		P.Drag = 0.5f;
		P.Grow = 2.f;
		P.Glow = 0.35f; P.GlowDecay = 0.5f; P.MinGlow = 0.15f;
		Add(P, FVector(RandX(2.f), ImpactY + FMath::FRandRange(-8.f, 8.f), F.PoolZ + 2.f),
			FVector(FMath::FRandRange(-35.f, 35.f), FMath::FRandRange(-20.f, 90.f), FMath::FRandRange(140.f, 300.f)));
	}
	// Mist drifting up and out from the foot.
	for (; Acc.Z >= 1.f; Acc.Z -= 1.f)
	{
		FCMVoxelParticle P;
		P.Color = FLinearColor(0.86f, 0.93f, 0.97f);
		P.Size = FMath::FRandRange(9.f, 15.f);
		P.Life = FMath::FRandRange(1.2f, 2.2f);
		P.FadeStart = 0.05f;
		P.Gravity = -15.f;
		P.Drag = 0.8f;
		P.Grow = 5.f;
		P.Glow = 0.25f; P.GlowDecay = 0.3f; P.MinGlow = 0.12f;
		Add(P, FVector(RandX(0.f), ImpactY + FMath::FRandRange(0.f, 25.f), F.PoolZ + FMath::FRandRange(5.f, 30.f)),
			FVector(FMath::FRandRange(-15.f, 15.f), FMath::FRandRange(15.f, 50.f), FMath::FRandRange(25.f, 60.f)));
	}
	// Foam spreading out over the pool in a ring.
	for (; Acc.W >= 1.f; Acc.W -= 1.f)
	{
		FCMVoxelParticle P;
		P.Color = FLinearColor(0.92f, 0.97f, 1.f);
		P.Size = FMath::FRandRange(4.f, 6.f);
		P.Life = FMath::FRandRange(1.4f, 2.2f);
		P.FadeStart = 0.5f;
		P.Gravity = 0.f;
		P.Drag = 0.9f;
		P.Grow = -1.f;
		P.Glow = 0.3f; P.GlowDecay = 0.4f; P.MinGlow = 0.15f;
		const float A = FMath::DegreesToRadians(FMath::FRandRange(15.f, 165.f));
		const float S = FMath::FRandRange(35.f, 80.f);
		Add(P, FVector(RandX(0.f), ImpactY + 4.f, F.PoolZ + 1.f), FVector(FMath::Cos(A) * S, FMath::Sin(A) * S, 0.f));
	}
}
