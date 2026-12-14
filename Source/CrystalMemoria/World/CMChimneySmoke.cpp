#include "World/CMChimneySmoke.h"
#include "Effects/CMVoxelFX.h"

ACMChimneySmoke::ACMChimneySmoke()
{
	PrimaryActorTick.bCanEverTick = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ACMChimneySmoke::BeginPlay()
{
	Super::BeginPlay();
	Timers.SetNum(Tops.Num());
	for (float& T : Timers) { T = FMath::FRandRange(0.f, 1.5f); }
}

void ACMChimneySmoke::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!FX) return;
	for (int32 I = 0; I < Tops.Num(); ++I)
	{
		Timers[I] -= DeltaSeconds;
		if (Timers[I] > 0.f) continue;
		Timers[I] = FMath::FRandRange(0.7f, 1.3f);
		FCMVoxelParticle P;
		P.Location = Tops[I] + FVector(FMath::FRandRange(-6.f, 6.f), FMath::FRandRange(-6.f, 6.f), 4.f);
		P.Velocity = FVector(FMath::FRandRange(18.f, 34.f), FMath::FRandRange(-8.f, 8.f), FMath::FRandRange(45.f, 70.f));
		const float G = FMath::FRandRange(0.6f, 0.75f);
		P.Color = FLinearColor(G, G, G * 1.02f);
		P.Size = FMath::FRandRange(9.f, 13.f);
		P.Grow = FMath::FRandRange(8.f, 13.f);
		P.Life = FMath::FRandRange(3.f, 4.2f);
		P.FadeStart = 0.4f;
		P.Gravity = -10.f;
		P.Drag = 0.25f;
		P.SpinSpeed = FMath::FRandRange(-20.f, 20.f);
		FX->Add(P);
	}
}
