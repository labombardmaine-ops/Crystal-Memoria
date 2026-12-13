#include "World/CMProps.h"
#include "World/CMArea.h"
#include "Voxel/CMVoxelMesher.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/BoxComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/CollisionProfile.h"

using namespace CMWorld;

namespace
{
	constexpr float PropVoxel = 6.25f; // half a world voxel: props are finer than the terrain
	UMaterialInterface* VoxelMat() { return LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel")); }
}

// =============================================================================================
// Lamp post
// =============================================================================================

ACMLampPost::ACMLampPost()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Post = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Post"));
	Post->SetupAttachment(Root);
	Post->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flame = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Flame"));
	Flame->SetupAttachment(Root);
	Flame->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flame->SetCastShadow(false);
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetupAttachment(Root);
	Blocker->SetBoxExtent(FVector(14.f, 14.f, 110.f));
	Blocker->SetRelativeLocation(FVector(0, 0, 110.f));
	Blocker->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetLightColor(FLinearColor(1.f, 0.62f, 0.28f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(14.f);
	Light->SetAttenuationRadius(520.f);
	Light->SetCastShadows(false);
	Light->SetSourceRadius(6.f);
}

void ACMLampPost::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Mat = VoxelMat();
	// Grid: 12 x 12 footprint, 40 tall (2.5 m). Post at the center, lantern hanging off +X.
	const int32 W = 16, H = 42;
	FCMVoxelGrid G(W, 8, H);
	const int32 PX = 3, PY = 3; // post occupies PX..PX+1, PY..PY+1
	G.Box(PX - 1, PY - 1, 0, PX + 2, PY + 2, 2, CMPal::Stone1);               // stone foot
	G.Box(PX - 1, PY - 1, 3, PX + 2, PY + 2, 3, CMPal::Stone2);
	G.Box(PX, PY, 4, PX + 1, PY + 1, H - 4, CMPal::WoodDark);                 // post
	G.Box(PX - 1, PY - 1, H - 3, PX + 2, PY + 2, H - 3, CMPal::WoodDark);     // cap
	G.Box(PX + 2, PY, H - 6, PX + 9, PY + 1, H - 5, CMPal::WoodDark);         // crossbar
	G.Box(PX + 3, PY, H - 8, PX + 3, PY + 1, H - 7, CMPal::WoodDark);         // brace
	// Lantern: iron frame with open sides, hanging from a short chain.
	const int32 LX = PX + 6, LZ = H - 18;
	G.Box(LX + 1, PY, LZ + 10, LX + 1, PY + 1, H - 7, CMPal::SteelShade);     // chain
	G.Box(LX - 1, PY - 2, LZ + 8, LX + 3, PY + 3, LZ + 9, CMPal::SteelShade); // roof
	G.Set(LX + 1, PY, LZ + 10, CMPal::Steel);
	G.Box(LX - 1, PY - 2, LZ, LX + 3, PY + 3, LZ, CMPal::SteelShade);         // floor
	for (int32 Z = LZ + 1; Z < LZ + 8; ++Z)                                     // corner bars
	{
		G.Set(LX - 1, PY - 2, Z, CMPal::SteelShade); G.Set(LX + 3, PY - 2, Z, CMPal::SteelShade);
		G.Set(LX - 1, PY + 3, Z, CMPal::SteelShade); G.Set(LX + 3, PY + 3, Z, CMPal::SteelShade);
	}
	CMVoxelMesher::BuildSection(Post, 0, G, PropVoxel, FVector(-PX - 1, -PY - 1, 0) * PropVoxel, false, Mat);

	// Flame: a small teardrop of yellow and orange voxels on its own glowing material.
	FCMVoxelGrid F(3, 3, 5);
	F.Box(0, 0, 0, 2, 2, 1, CMPal::FlowerYellow);
	F.Set(1, 1, 0, CMPal::Berry);
	F.Box(0, 1, 2, 2, 1, 2, CMPal::FlowerYellow); F.Box(1, 0, 2, 1, 2, 2, CMPal::FlowerYellow);
	F.Set(1, 1, 3, CMPal::LilyFlowerCore); F.Set(1, 1, 4, CMPal::FlowerWhite);
	if (Mat)
	{
		FlameMaterial = UMaterialInstanceDynamic::Create(Mat, this);
		FlameMaterial->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(1.f, 0.55f, 0.15f));
		FlameMaterial->SetScalarParameterValue(TEXT("Flash"), 1.2f);
	}
	const FVector FlameOrigin = FVector(LX - PX - 1 + 0.5f, -0.5f, LZ + 1) * PropVoxel;
	CMVoxelMesher::BuildSection(Flame, 0, F, PropVoxel, FlameOrigin, false, FlameMaterial ? static_cast<UMaterialInterface*>(FlameMaterial) : Mat);
	Light->SetRelativeLocation(FlameOrigin + FVector(1.5f, 1.5f, 3.f) * PropVoxel);
	Time = FMath::FRandRange(0.f, 10.f);
}

void ACMLampPost::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	// Layered sines give an uneven, candle-like flicker.
	const float Flicker = 0.82f + 0.1f * FMath::Sin(Time * 9.1f) + 0.06f * FMath::Sin(Time * 23.7f + 1.3f) + 0.04f * FMath::Sin(Time * 3.3f);
	Light->SetIntensity(14.f * Flicker);
	if (FlameMaterial) { FlameMaterial->SetScalarParameterValue(TEXT("Flash"), 1.1f * Flicker); }
	Flame->SetRelativeScale3D(FVector(1.f, 1.f, 0.9f + 0.15f * Flicker));
}

// =============================================================================================
// Shop sign
// =============================================================================================

ACMShopSign::ACMShopSign()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.03f;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Bracket = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Bracket"));
	Bracket->SetupAttachment(Root);
	Bracket->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SwingPivot = CreateDefaultSubobject<USceneComponent>(TEXT("SwingPivot"));
	SwingPivot->SetupAttachment(Root);
	Board = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Board"));
	Board->SetupAttachment(SwingPivot);
	Board->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ACMShopSign::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Mat = VoxelMat();
	// The actor sits on the wall; +X points away from the wall. Iron bracket sticking out.
	FCMVoxelGrid B(14, 2, 3);
	B.Box(0, 0, 2, 13, 1, 2, CMPal::SteelShade);
	B.Box(0, 0, 0, 1, 1, 1, CMPal::SteelShade);
	B.Set(2, 0, 1, CMPal::SteelShade); B.Set(2, 1, 1, CMPal::SteelShade);
	CMVoxelMesher::BuildSection(Bracket, 0, B, PropVoxel, FVector(0, -1, 0) * PropVoxel, false, Mat);
	SwingPivot->SetRelativeLocation(FVector(9.f, 0, 2.f) * PropVoxel);

	// Board: 12 wide (along X), 1 thick (Y), 9 tall, hanging below the bracket on two chains.
	const int32 BW = 12, BH = 9;
	FCMVoxelGrid S(BW, 3, BH + 3);
	S.Set(1, 1, BH + 2, CMPal::SteelShade); S.Set(1, 1, BH + 1, CMPal::SteelShade);
	S.Set(BW - 2, 1, BH + 2, CMPal::SteelShade); S.Set(BW - 2, 1, BH + 1, CMPal::SteelShade);
	for (int32 Z = 0; Z <= BH; ++Z)
		for (int32 X = 0; X < BW; ++X)
		{
			const bool bEdge = X == 0 || X == BW - 1 || Z == 0 || Z == BH;
			const uint8 Col = bEdge ? CMPal::WoodDark : ((Z % 3 == 0) ? CMPal::Wood1 : CMPal::Wood0);
			S.Box(X, 0, Z, X, 2, Z, Col);
		}
	// Painted symbol on both faces (Y = 0 and Y = 2).
	auto Paint = [&S](int32 X, int32 Z, uint8 C) { S.Set(X, 0, Z, C); S.Set(X, 2, Z, C); };
	if (Kind == TEXT("Weapon"))
	{
		// Round shield behind a sword.
		for (int32 Z = 2; Z <= 7; ++Z) for (int32 X = 3; X <= 8; ++X)
		{
			const float DX = X - 5.5f, DZ = Z - 4.5f;
			if (DX * DX + DZ * DZ <= 7.5f) { Paint(X, Z, (DX * DX + DZ * DZ <= 2.5f) ? CMPal::Steel : CMPal::HeroShieldFace); }
		}
		for (int32 Z = 1; Z <= 8; ++Z) { Paint(Z + 1 <= 10 ? Z + 1 : 10, Z, CMPal::FlowerWhite); }
		Paint(3, 3, CMPal::Gold); Paint(4, 2, CMPal::Gold); Paint(2, 1, CMPal::Leather);
	}
	else
	{
		// Red potion bottle with a cork.
		for (int32 Z = 1; Z <= 5; ++Z) for (int32 X = 3; X <= 8; ++X)
		{
			const float DX = X - 5.5f, DZ = Z - 3.f;
			if (DX * DX + DZ * DZ <= 6.5f) { Paint(X, Z, Z >= 4 ? CMPal::FlowerPink : CMPal::Berry); }
		}
		Paint(5, 6, CMPal::FlowerWhite); Paint(6, 6, CMPal::FlowerWhite);
		Paint(5, 7, CMPal::Leather); Paint(6, 7, CMPal::Leather);
		Paint(4, 3, CMPal::FlowerWhite);
	}
	CMVoxelMesher::BuildSection(Board, 0, S, PropVoxel, FVector(-BW * 0.5f, -1.5f, -(BH + 3)) * PropVoxel, false, Mat);
	Time = FMath::FRandRange(0.f, 6.f);
}

void ACMShopSign::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	SwingPivot->SetRelativeRotation(FRotator(0, 0, 4.f * FMath::Sin(Time * 1.3f)));
}
