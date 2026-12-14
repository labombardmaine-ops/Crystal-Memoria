#include "World/CMForge.h"
#include "World/CMArea.h"
#include "World/CMDayNight.h"
#include "Voxel/CMVoxelMesher.h"
#include "Voxel/CMVoxelTypes.h"
#include "Effects/CMVoxelFX.h"
#include "Game/CMSfx.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/BoxComponent.h"
#include "Components/AudioComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/CollisionProfile.h"

namespace
{
	constexpr float FVS = CMWorld::VoxelSize;
}

ACMForge::ACMForge()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Coals = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Coals"));
	Coals->SetupAttachment(Root);
	Coals->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Coals->SetCastShadow(false);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetLightColor(FLinearColor(1.f, 0.5f, 0.18f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(0.f);
	Light->SetAttenuationRadius(900.f);
	Light->SetCastShadows(false);
	Light->SetSourceRadius(20.f);
}

void ACMForge::BeginPlay()
{
	Super::BeginPlay();
	using namespace CMPal;
	UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel"));
	// Local voxel coords: X across the wall (-10..10), Y from -8 (outside) to 6 (inside), the wall
	// itself at Y 0..WallT-1, Z up from the floor.
	const int32 OXv = 11, OYv = 9;
	const int32 Top = FMath::Max(ChimneyTopZ, 30);
	FCMVoxelGrid G(23, 17, Top + 2);
	auto Set = [&](int32 X, int32 Y, int32 Z, uint8 C) { G.Set(X + OXv, Y + OYv, Z, C); };
	auto Box = [&](int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1, uint8 C) { G.Box(X0 + OXv, Y0 + OYv, Z0, X1 + OXv, Y1 + OYv, Z1, C); };
	auto Stone = [&](int32 X, int32 Y, int32 Z)
	{
		// Darker, sooty stone than the house walls, so the forge reads at a glance.
		if (Z % 3 == 0) return (uint8)RockDark;
		const float N = CMHash01((X + 40) >> 1, Y + 20, Z >> 1, 611);
		return (uint8)(N < 0.45f ? Stone2 : N < 0.85f ? Rock2 : Stone1);
	};
	auto StoneBox = [&](int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		for (int32 Z = Z0; Z <= Z1; ++Z) for (int32 Y = Y0; Y <= Y1; ++Y) for (int32 X = X0; X <= X1; ++X) { Set(X, Y, Z, Stone(X, Y, Z)); }
	};
	// --- Outside: the forge's stone back against the wall, and the chimney. ---
	StoneBox(-5, -6, 0, 5, -1, 11);
	StoneBox(-5, -6, -2, 5, -1, -1);                       // footing down into the ground
	Box(-6, -7, 12, 6, -1, 12, RockDark);                  // a capping course
	StoneBox(-2, -5, 13, 2, -2, Top - 2);                  // chimney stack
	Box(-3, -6, Top - 1, 3, -1, Top - 1, RockDark);        // chimney crown
	for (int32 Y = -5; Y <= -2; ++Y) for (int32 X = -2; X <= 2; ++X) { if (FMath::Abs(X) <= 1 && Y >= -4 && Y <= -3) { G.Set(X + OXv, Y + OYv, Top - 1, Black); } }
	// --- Inside: the hearth just in front of the wall. ---
	const int32 In = WallT;                                 // first voxel inside the room
	StoneBox(-4, In, 0, 4, In + 2, 7);
	Box(-2, In, 2, 2, In + 2, 6, Empty);                   // the firebox, open to the room
	Box(-2, In, 1, 2, In + 2, 1, RockDark);                // its floor (the coals sit on it)
	// The hood: stone narrowing up into the wall.
	StoneBox(-5, In, 8, 5, In + 3, 10);
	StoneBox(-4, In, 11, 4, In + 2, 13);
	StoneBox(-3, In, 14, 3, In + 1, 17);
	// Bellows on the west side: a wooden frame with a leather belly.
	Box(-8, In, 0, -5, In + 3, 0, WoodDark);
	Box(-8, In, 1, -5, In + 3, 3, Leather);
	Box(-8, In, 4, -5, In + 3, 4, Wood0);
	Box(-8, In + 1, 5, -8, In + 2, 6, WoodDark);           // handle
	// Quench barrel on the east side, dark water inside.
	Box(5, In, 0, 8, In + 3, 6, Wood0);
	Box(5, In, 2, 8, In + 3, 2, Iron); Box(5, In, 5, 8, In + 3, 5, Iron);
	Box(6, In + 1, 6, 7, In + 2, 6, WaterDeep);
	// Tongs and a hammer hanging from the hood's iron lip.
	Box(-4, In + 4, 5, -4, In + 4, 7, Iron); Box(-3, In + 4, 4, -3, In + 4, 7, Iron);
	Box(3, In + 4, 5, 3, In + 4, 7, WoodDark); Box(3, In + 4, 4, 4, In + 4, 4, SteelShade);
	Box(-5, In + 4, 8, 5, In + 4, 8, Iron);
	CMVoxelMesher::BuildSection(Mesh, 0, G, FVS, FVector(-OXv * FVS, -OYv * FVS, 0.f), false, Mat);

	// The coal bed and low flames, on their own glowing material.
	FCMVoxelGrid C(5, 3, 3);
	for (int32 Y = 0; Y < 3; ++Y) for (int32 X = 0; X < 5; ++X)
	{
		const float N = CMHash01(X, Y, 0, 613);
		C.Set(X, Y, 0, N < 0.4f ? FireRed : N < 0.8f ? FireOrange : FireYellow);
		if (CMHash01(X, Y, 1, 617) < 0.45f) { C.Set(X, Y, 1, N < 0.5f ? FireOrange : FireYellow); }
	}
	C.Set(2, 1, 2, FireCore); C.Set(1, 1, 1, FireCore);
	if (Mat)
	{
		CoalMID = UMaterialInstanceDynamic::Create(Mat, this);
		CoalMID->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(1.f, 0.45f, 0.1f));
		CoalMID->SetScalarParameterValue(TEXT("Flash"), 1.f);
	}
	CMVoxelMesher::BuildSection(Coals, 0, C, FVS, FVector(-2.5f * FVS, In * FVS, 2.f * FVS), false, CoalMID ? (UMaterialInterface*)CoalMID : Mat);
	CoalPoint = FVector(0.f, (In + 1.5f) * FVS, 3.f * FVS);
	Light->SetRelativeLocation(FVector(0.f, (In + 5.f) * FVS, 4.f * FVS));
	ChimneyTop = FVector(0.f, -3.5f * FVS, Top * FVS);

	// Collision: the outside block and chimney, the hearth, bellows and barrel inside.
	auto AddBox = [this](const FVector& Min, const FVector& Max)
	{
		UBoxComponent* Bx = NewObject<UBoxComponent>(this);
		Bx->SetupAttachment(Root);
		Bx->SetRelativeLocation((Min + Max) * 0.5f);
		Bx->SetBoxExtent((Max - Min) * 0.5f);
		Bx->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Bx->RegisterComponent();
	};
	AddBox(FVector(-5.5f, -6.5f, 0) * FVS, FVector(5.5f, 0.f, 13.f) * FVS);
	AddBox(FVector(-8.5f, In, 0) * FVS, FVector(8.5f, In + 3.f, 8.f) * FVS);

	FireLoop = CMSfx::Loop(Coals, TEXT("AmbFire"), 0.5f, 900.f);
	Time = FMath::FRandRange(0.f, 10.f);
}

void ACMForge::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	// Roaring while the shop is open, banked low after closing.
	const float Target = ACMDayNight::AreShopsOpen(this) ? 1.f : 0.25f;
	Heat = FMath::FInterpTo(Heat, Target, DeltaSeconds, 0.3f);
	const float Flicker = 0.85f + 0.08f * FMath::Sin(Time * 7.3f) + 0.05f * FMath::Sin(Time * 17.1f + 0.7f) + 0.04f * FMath::Sin(Time * 2.3f);
	Light->SetIntensity(70.f * Heat * Flicker);
	if (CoalMID) { CoalMID->SetScalarParameterValue(TEXT("Flash"), (0.35f + 0.9f * Heat) * Flicker); }
	Coals->SetRelativeScale3D(FVector(1.f, 1.f, 0.6f + 0.5f * Heat * Flicker));
	if (FireLoop) { FireLoop->SetVolumeMultiplier(0.15f + 0.4f * Heat); }

	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!FX) return;
	const FTransform T = GetActorTransform();
	// Smoke: soft grey puffs that rise from the chimney, drift with the breeze, swell and fade.
	SmokeTimer -= DeltaSeconds;
	if (SmokeTimer <= 0.f)
	{
		SmokeTimer = FMath::Lerp(1.1f, 0.35f, Heat) * FMath::FRandRange(0.7f, 1.3f);
		FCMVoxelParticle P;
		P.Location = T.TransformPosition(ChimneyTop + FVector(FMath::FRandRange(-8.f, 8.f), FMath::FRandRange(-8.f, 8.f), 4.f));
		P.Velocity = FVector(FMath::FRandRange(25.f, 45.f), FMath::FRandRange(-10.f, 10.f), FMath::FRandRange(55.f, 85.f));
		const float G = FMath::FRandRange(0.42f, 0.6f);
		P.Color = FLinearColor(G, G, G * 1.02f);
		P.Size = FMath::FRandRange(12.f, 18.f);
		P.Grow = FMath::FRandRange(10.f, 16.f);
		P.Life = FMath::FRandRange(3.5f, 5.f);
		P.FadeStart = 0.45f;
		P.Gravity = -12.f;
		P.Drag = 0.25f;
		P.SpinSpeed = FMath::FRandRange(-25.f, 25.f);
		FX->Add(P);
	}
	// Embers spitting up from the coals now and then.
	EmberTimer -= DeltaSeconds;
	if (EmberTimer <= 0.f)
	{
		EmberTimer = FMath::FRandRange(0.25f, 0.9f) / FMath::Max(0.2f, Heat);
		FCMVoxelParticle P;
		P.Location = T.TransformPosition(CoalPoint + FVector(FMath::FRandRange(-20.f, 20.f), FMath::FRandRange(-5.f, 10.f), 0.f));
		P.Velocity = T.TransformVector(FVector(FMath::FRandRange(-30.f, 30.f), FMath::FRandRange(20.f, 60.f), FMath::FRandRange(90.f, 180.f)));
		P.Color = FLinearColor(1.f, FMath::FRandRange(0.35f, 0.65f), 0.1f);
		P.Size = 2.5f; P.Life = FMath::FRandRange(0.6f, 1.2f); P.Gravity = -40.f; P.Drag = 1.2f;
		P.Glow = 8.f; P.GlowDecay = 2.5f; P.MinGlow = 2.f;
		FX->Add(P);
	}
	// While the shop is open the smith works: a hammer clink now and then.
	ClinkTimer -= DeltaSeconds;
	if (ClinkTimer <= 0.f)
	{
		ClinkTimer = FMath::FRandRange(4.f, 9.f);
		if (Heat > 0.7f)
		{
			const FVector At = T.TransformPosition(FVector(0.f, 8.f * FVS, 6.f * FVS));
			CMSfx::PlayAt(this, TEXT("Block"), At, 0.22f, 1.9f, 0.08f);
			FTimerHandle H;
			GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this, At]() { CMSfx::PlayAt(this, TEXT("Block"), At, 0.18f, 2.f, 0.08f); }), 0.42f, false);
		}
	}
}
