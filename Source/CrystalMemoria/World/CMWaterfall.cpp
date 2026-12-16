#include "World/CMWaterfall.h"
#include "Effects/CMVoxelFX.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"
#include "Voxel/CMVoxelMesher.h"
#include "Voxel/CMVoxelTypes.h"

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
	// v0.8.0: two leaping fish shared by all the falls of the area (only falls near the hero use them).
	NextJump.Init(0.f, Falls.Num());
	for (float& NJ : NextJump) { NJ = FMath::FRandRange(1.5f, 5.f); }
	if (Jumpers.Num() == 0 && Falls.Num() > 0)
	{
		UMaterialInterface* VoxMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel"));
		using namespace CMPal;
		for (int32 I = 0; I < 2; ++I)
		{
			FCMVoxelGrid G(7, 3, 3);
			const uint8 Back = I == 0 ? HairAuburn : SteelShade, Belly = I == 0 ? Gold : Steel;
			G.Box(1, 0, 0, 5, 2, 0, Belly); G.Box(1, 0, 1, 5, 2, 2, Back); G.Box(2, 1, 0, 4, 1, 0, Belly);
			G.Box(0, 1, 0, 0, 1, 2, Back);               // tail fin
			G.Set(6, 1, 1, Back);                        // nose
			G.Set(5, 0, 2, Eye); G.Set(5, 2, 2, Eye);
			UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this, *FString::Printf(TEXT("LeapFish%d"), I));
			M->SetupAttachment(Root);
			M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			M->SetCastShadow(true);
			M->RegisterComponent();
			CMVoxelMesher::BuildSection(M, 0, G, 5.f, FVector(-3.5f, -1.5f, -1.5f) * 5.f, false, VoxMat);
			M->SetVisibility(false);
			FJumper J; J.Mesh = M;
			Jumpers.Add(J);
			JumperMeshes.Add(M);
		}
	}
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
	TickJumpers(Dt, HL, FX);
}

void ACMWaterfalls::Splash(const FVector& LocalPos, int32 Count, UCMVoxelFX* FX)
{
	const FTransform& Xf = GetActorTransform();
	for (int32 K = 0; K < Count; ++K)
	{
		FCMVoxelParticle P;
		P.Color = FMath::RandBool() ? FLinearColor(0.93f, 0.97f, 1.f) : FLinearColor(0.75f, 0.9f, 0.97f);
		P.Size = FMath::FRandRange(3.f, 6.f);
		P.Life = FMath::FRandRange(0.4f, 0.7f);
		P.FadeStart = 0.3f;
		P.Gravity = 900.f;
		P.Glow = 0.3f; P.GlowDecay = 0.5f; P.MinGlow = 0.15f;
		const float A = FMath::FRandRange(0.f, 2.f * PI), S = FMath::FRandRange(30.f, 90.f);
		P.Location = Xf.TransformPosition(LocalPos + FVector(0, 0, 2.f));
		P.Velocity = Xf.TransformVector(FVector(FMath::Cos(A) * S, FMath::Sin(A) * S, FMath::FRandRange(120.f, 260.f)));
		FX->Add(P);
	}
}

void ACMWaterfalls::TickJumpers(float Dt, const FVector& HL, UCMVoxelFX* FX)
{
	constexpr float G = 980.f;
	for (FJumper& J : Jumpers)
	{
		if (J.T < 0.f || !J.Mesh) continue;
		J.T += Dt;
		if (J.T >= J.Dur)
		{
			const FFall& F = Falls[J.Fall];
			Splash(FVector(J.From.X + J.Vel.X * J.Dur, J.From.Y + J.Vel.Y * J.Dur, F.PoolZ), 10, FX);
			J.Mesh->SetVisibility(false);
			J.T = -1.f;
			continue;
		}
		const FVector P = J.From + J.Vel * J.T + FVector(0, 0, -0.5f * G * J.T * J.T);
		const FVector V = J.Vel + FVector(0, 0, -G * J.T);
		J.Mesh->SetRelativeLocation(P);
		// Nose along the flight, with a flick of the tail.
		const FRotator R = V.Rotation();
		J.Mesh->SetRelativeRotation(FRotator(R.Pitch, R.Yaw + FMath::Sin(J.T * 28.f) * 14.f, 0.f));
	}
	for (int32 I = 0; I < Falls.Num(); ++I)
	{
		const FFall& F = Falls[I];
		const FVector C((F.X0 + F.X1) * 0.5f, F.FaceY, F.PoolZ);
		if (FVector::DistSquared2D(C, HL) > FMath::Square(2000.f)) continue;
		NextJump[I] -= Dt;
		if (NextJump[I] > 0.f) continue;
		NextJump[I] = FMath::FRandRange(3.f, 9.f);
		FJumper* Free = Jumpers.FindByPredicate([](const FJumper& J) { return J.T < 0.f && J.Mesh; });
		if (!Free) continue;
		// Up out of the pool a little way out from the foot, toward the falling water, and back in.
		const float H = F.TopZ - F.PoolZ;
		const float ImpactY = F.FaceY + SheetOut(H);
		const float Up = FMath::FRandRange(380.f, 520.f);
		Free->Fall = I;
		Free->Dur = 2.f * Up / G;
		Free->From = FVector(FMath::FRandRange(F.X0 + 10.f, F.X1 - 10.f), ImpactY + FMath::FRandRange(70.f, 140.f), F.PoolZ - 5.f);
		Free->Vel = FVector(FMath::FRandRange(-25.f, 25.f), -FMath::FRandRange(40.f, 80.f) / FMath::Max(Free->Dur, 0.3f), Up);
		Free->T = 0.f;
		Free->Mesh->SetVisibility(true);
		Splash(Free->From + FVector(0, 0, 5.f), 8, FX);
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
