#include "World/CMSea.h"
#include "ProceduralMeshComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"

float CMSea::SwellOffset(float D, const FVector& WP, float T, float Fade)
{
	const float Dp = FMath::Max(D, 0.f);
	const float Ph = 0.9f * (D - 4.f * FMath::Exp(-Dp / 3.f)) + T * 1.1f;
	const float S = 0.5f + 0.5f * FMath::Sin(Ph);
	const float Crest = FMath::Pow(S, FMath::Lerp(1.f, 3.f, FMath::Exp(-Dp / 2.f)));
	const float Irr = 0.75f + 0.25f * FMath::Sin(WP.X * 0.0021f + T * 0.37f) * FMath::Sin(WP.Y * 0.0017f - T * 0.29f + 1.3f);
	const float Amp = D >= 0.f ? (6.f + 16.f * FMath::Exp(-Dp / 2.5f)) * Irr : 34.f * FMath::Exp(D * 1.5f) * Irr;
	const float Cross = 3.f * FMath::Sin(WP.X * 0.0011f + WP.Y * 0.0007f + T * 0.7f) * FMath::Clamp(D / 4.f, 0.f, 1.f);
	return (Amp * (Crest - (D >= 0.f ? 0.35f : 0.f)) + Cross) * Fade;
}

ACMSea::ACMSea()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Sheet = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Sheet"));
	Sheet->SetupAttachment(Root);
	Sheet->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Sheet->SetCastShadow(false);
}

ACMSea* ACMSea::Get(const UObject* WorldContext)
{
	static TWeakObjectPtr<ACMSea> Cached;
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World) return nullptr;
	if (Cached.IsValid() && Cached->GetWorld() == World) return Cached.Get();
	for (TActorIterator<ACMSea> It(World); It; ++It) { Cached = *It; return *It; }
	return nullptr;
}

void ACMSea::SetDistances(TArray<float>&& InDist, FIntPoint InMin, int32 InW, int32 InH, float InTileSize)
{
	Dist = MoveTemp(InDist); Min = InMin; W = InW; H = InH; TileSize = InTileSize;
}

float ACMSea::DistAt(const FVector& WorldPos) const
{
	if (W <= 0 || H <= 0) return 10.f;
	const FVector L = GetActorTransform().InverseTransformPosition(WorldPos);
	const float FX = L.X / TileSize - 0.5f - Min.X, FY = L.Y / TileSize - 0.5f - Min.Y;
	const int32 X0 = FMath::Clamp(FMath::FloorToInt(FX), 0, W - 1), Y0 = FMath::Clamp(FMath::FloorToInt(FY), 0, H - 1);
	const int32 X1 = FMath::Min(X0 + 1, W - 1), Y1 = FMath::Min(Y0 + 1, H - 1);
	const float AX = FMath::Clamp(FX - X0, 0.f, 1.f), AY = FMath::Clamp(FY - Y0, 0.f, 1.f);
	auto At = [&](int32 X, int32 Y) { return Dist[Y * W + X]; };
	return FMath::Lerp(FMath::Lerp(At(X0, Y0), At(X1, Y0), AX), FMath::Lerp(At(X0, Y1), At(X1, Y1), AX), AY);
}

float ACMSea::SwellAt(const FVector& WorldPos) const
{
	return CMSea::SwellOffset(DistAt(WorldPos), WorldPos, GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
}

void ACMSea::AddRider(USceneComponent* C, float Amount)
{
	if (C) { Riders.Add({ C, C->GetRelativeLocation(), C->GetRelativeRotation(), Amount }); }
}

void ACMSea::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	for (const FRider& R : Riders)
	{
		USceneComponent* C = R.C.Get();
		if (!C) continue;
		// Sample the swell under the middle and a little to each side, to rock with the slope.
		const FVector P = GetActorTransform().TransformPosition(R.Base);
		const float Hc = SwellAt(P);
		const float Hx = SwellAt(P + FVector(60.f, 0, 0)) - SwellAt(P - FVector(60.f, 0, 0));
		const float Hy = SwellAt(P + FVector(0, 60.f, 0)) - SwellAt(P - FVector(0, 60.f, 0));
		C->SetRelativeLocation(R.Base + FVector(0, 0, Hc * 0.8f * R.Amount));
		const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(Hx, 120.f)) * 0.7f * R.Amount;
		const float Roll = FMath::RadiansToDegrees(FMath::Atan2(Hy, 120.f)) * 0.7f * R.Amount;
		C->SetRelativeRotation(R.BaseRot + FRotator(-Pitch, 0, Roll));
	}
}
