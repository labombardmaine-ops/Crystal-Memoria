#include "World/CMProps.h"
#include "Game/CMSfx.h"
#include "World/CMArea.h"
#include "Voxel/CMVoxelMesher.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/BoxComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/CollisionProfile.h"
#include "Game/CMGameMode.h"
#include "World/CMDayNight.h"
#include "Game/CMGameInstance.h"
#include "Characters/CMHero.h"
#include "Effects/CMVoxelFX.h"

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
	F.Box(0, 0, 0, 2, 2, 1, CMPal::FireOrange);
	F.Set(1, 1, 0, CMPal::FireRed);
	F.Box(0, 1, 2, 2, 1, 2, CMPal::FireYellow); F.Box(1, 0, 2, 1, 2, 2, CMPal::FireYellow);
	F.Set(1, 1, 3, CMPal::FireCore); F.Set(1, 1, 4, CMPal::FireCore);
	if (Mat)
	{
		FlameMaterial = UMaterialInstanceDynamic::Create(Mat, this);
		FlameMaterial->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(1.f, 0.55f, 0.15f));
		FlameMaterial->SetScalarParameterValue(TEXT("Flash"), 1.2f);
	}
	const FVector FlameOrigin = FVector(LX - PX - 1 + 0.5f, -0.5f, LZ + 1) * PropVoxel;
	CMVoxelMesher::BuildSection(Flame, 0, F, PropVoxel, FlameOrigin, false, FlameMaterial ? static_cast<UMaterialInterface*>(FlameMaterial) : Mat);
	Light->SetRelativeLocation(FlameOrigin + FVector(1.5f, 1.5f, 3.f) * PropVoxel);
	CMSfx::Loop(Flame, TEXT("AmbFire"), 0.35f, 650.f);
	Time = FMath::FRandRange(0.f, 10.f);
}

void ACMLampPost::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	// Layered sines give an uneven, candle-like flicker.
	const float Flicker = 0.82f + 0.1f * FMath::Sin(Time * 9.1f) + 0.06f * FMath::Sin(Time * 23.7f + 1.3f) + 0.04f * FMath::Sin(Time * 3.3f);
	// Lit from dusk to dawn, each lamp a moment apart, as if a lamplighter walked the streets.
	const float On = ACMDayNight::LampAmount(this, FMath::Frac(GetActorLocation().X * 0.0013f + GetActorLocation().Y * 0.0007f) * 0.4f);
	Light->SetIntensity(18.f * 0.82f * On); // v0.8: steady light, flickering flame (a flickering light shimmered on everything nearby)
	Light->SetVisibility(On > 0.01f);
	if (FlameMaterial) { FlameMaterial->SetScalarParameterValue(TEXT("Flash"), 1.1f * Flicker * On); }
	Flame->SetRelativeScale3D(FVector(FMath::Max(0.01f, On), FMath::Max(0.01f, On), (0.9f + 0.15f * Flicker) * FMath::Max(0.01f, On)));
	Flame->SetVisibility(On > 0.01f);
}

// =============================================================================================
// House lamp
// =============================================================================================

ACMHouseLamp::ACMHouseLamp()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flame = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Flame"));
	Flame->SetupAttachment(Root);
	Flame->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flame->SetCastShadow(false);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetLightColor(FLinearColor(1.f, 0.66f, 0.34f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(0.f);
	Light->SetAttenuationRadius(650.f);
	Light->SetCastShadows(false);
	Light->SetSourceRadius(8.f);
}

void ACMHouseLamp::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Mat = VoxelMat();
	// A chain from the ceiling and an iron lantern; the actor sits at the lantern's floor.
	FCMVoxelGrid G(5, 5, 16);
	G.Box(2, 2, 9, 2, 2, 15, CMPal::SteelShade);       // chain
	G.Box(0, 0, 7, 4, 4, 8, CMPal::SteelShade);        // roof
	G.Box(1, 1, 9, 3, 3, 9, CMPal::Steel);
	G.Box(0, 0, 0, 4, 4, 0, CMPal::SteelShade);        // floor
	for (int32 Z = 1; Z < 7; ++Z) { G.Set(0, 0, Z, CMPal::SteelShade); G.Set(4, 0, Z, CMPal::SteelShade); G.Set(0, 4, Z, CMPal::SteelShade); G.Set(4, 4, Z, CMPal::SteelShade); }
	CMVoxelMesher::BuildSection(Mesh, 0, G, PropVoxel, FVector(-2.5f, -2.5f, 0) * PropVoxel, false, Mat);
	FCMVoxelGrid F(3, 3, 4);
	F.Box(0, 0, 0, 2, 2, 1, CMPal::FireOrange);
	F.Box(1, 0, 2, 1, 2, 2, CMPal::FireYellow); F.Box(0, 1, 2, 2, 1, 2, CMPal::FireYellow);
	F.Set(1, 1, 3, CMPal::FireCore);
	if (Mat)
	{
		FlameMaterial = UMaterialInstanceDynamic::Create(Mat, this);
		FlameMaterial->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(1.f, 0.55f, 0.15f));
		FlameMaterial->SetScalarParameterValue(TEXT("Flash"), 0.f);
	}
	CMVoxelMesher::BuildSection(Flame, 0, F, PropVoxel, FVector(-1.5f, -1.5f, 1.f) * PropVoxel, false, FlameMaterial ? static_cast<UMaterialInterface*>(FlameMaterial) : Mat);
	Light->SetRelativeLocation(FVector(0, 0, 3.f * PropVoxel));
	Time = FMath::FRandRange(0.f, 10.f);
	// Warm panes just outside each window's glass (the frame and the cross bars stay dark).
	if (Mat)
	{
		GlowMaterial = UMaterialInstanceDynamic::Create(Mat, this);
		GlowMaterial->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(1.f, 0.62f, 0.25f));
		GlowMaterial->SetScalarParameterValue(TEXT("Flash"), 0.f);
	}
	FCMVoxelGrid WG(5, 1, 6);
	for (int32 Z = 0; Z < 6; ++Z) for (int32 X = 0; X < 5; ++X) { if (X != 2 && Z != 2) { WG.Set(X, 0, Z, CMPal::FireYellow); } }
	for (int32 I = 0; I < Windows.Num(); ++I)
	{
		UProceduralMeshComponent* Pane = NewObject<UProceduralMeshComponent>(this, *FString::Printf(TEXT("WindowGlow%d"), I));
		Pane->SetupAttachment(Root);
		Pane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Pane->SetCastShadow(false);
		Pane->RegisterComponent();
		Pane->SetWorldTransform(Windows[I]);
		CMVoxelMesher::BuildSection(Pane, 0, WG, CMWorld::VoxelSize, FVector::ZeroVector, false, GlowMaterial ? static_cast<UMaterialInterface*>(GlowMaterial) : Mat);
		Pane->SetVisibility(false);
		Glows.Add(Pane);
	}
}

void ACMHouseLamp::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	const float H = ACMDayNight::GetHour(this);
	const bool bDark = H >= 18.f || H < 6.5f;
	// Homes go dark at bedtime; shops stay lit until closing.
	const bool bLit = bDark && (bShop ? ACMDayNight::AreShopsOpen(this) : (H >= 18.f && H < 21.f) || (H >= 5.5f && H < 6.5f));
	On = FMath::FInterpConstantTo(On, bLit ? 1.f : 0.f, DeltaSeconds, 1.5f);
	const float Flicker = 0.85f + 0.08f * FMath::Sin(Time * 8.3f) + 0.05f * FMath::Sin(Time * 21.1f + 0.7f);
	Light->SetIntensity(12.f * 0.85f * On); // v0.8: steady light, flickering flame
	Light->SetVisibility(On > 0.01f);
	if (FlameMaterial) { FlameMaterial->SetScalarParameterValue(TEXT("Flash"), 1.1f * Flicker * On); }
	Flame->SetVisibility(On > 0.01f);
	if (GlowMaterial) { GlowMaterial->SetScalarParameterValue(TEXT("Flash"), 0.55f * On * (0.95f + 0.05f * Flicker)); }
	for (UProceduralMeshComponent* Pane : Glows) { Pane->SetVisibility(On > 0.01f); }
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
			if (DX * DX + DZ * DZ <= 6.5f) { Paint(X, Z, Z >= 4 ? CMPal::PotionRed : CMPal::PotionRedDark); }
		}
		Paint(5, 6, CMPal::PotionGlass); Paint(6, 6, CMPal::PotionGlass);
		Paint(5, 7, CMPal::Cork); Paint(6, 7, CMPal::Cork);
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

// =============================================================================================
// Signpost
// =============================================================================================

ACMSignpost::ACMSignpost()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.03f;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Board = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Board"));
	Board->SetupAttachment(Root);
	Board->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Lantern = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Lantern"));
	Lantern->SetupAttachment(Root); // v0.8.0: on top of the post, above the sign
	Lantern->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Lantern->SetCastShadow(false);
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetupAttachment(Root);
	Blocker->SetBoxExtent(FVector(12.f, 12.f, 90.f));
	Blocker->SetRelativeLocation(FVector(0, 0, 90.f));
	Blocker->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetLightColor(FLinearColor(1.f, 0.66f, 0.3f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(5.f);
	Light->SetAttenuationRadius(280.f);
	Light->SetCastShadows(false);
}

void ACMSignpost::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Mat = VoxelMat();
	const int32 C = 6; // post at C..C+1 in a 14 x 14 footprint

	// Post with a carved, stepped cap; vines climbing it; a ring of grass and flowers at its foot.
	const int32 H = 30;
	FCMVoxelGrid G(14, 14, H + 3);
	G.Box(C - 1, C - 1, 0, C + 2, C + 2, 0, CMPal::Stone1);
	G.Box(C, C, 1, C + 1, C + 1, H - 1, CMPal::WoodDark);
	for (int32 Z = 6; Z < H - 2; Z += 7) { G.Box(C - 1, C - 1, Z, C + 2, C + 2, Z, CMPal::Wood0); } // carved bands
	G.Box(C - 1, C - 1, H, C + 2, C + 2, H, CMPal::Wood0);
	G.Box(C, C, H + 1, C + 1, C + 1, H + 1, CMPal::Wood1);
	// Vine spiralling up two faces.
	for (int32 Z = 1; Z < 20; ++Z)
	{
		const int32 Side = (Z / 4) % 2;
		const int32 X = Side ? C + 2 : C - 1, Y = C + ((Z / 2) % 2);
		G.Set(X, Y, Z, Z % 3 == 0 ? CMPal::LeafDark : CMPal::Leaf0);
		if (Z % 5 == 0) { G.Set(Side ? C + 2 : C - 1, Y + (Side ? -1 : 1), Z, CMPal::Leaf0); }
	}
	// Flowers and tufts around the base.
	static const uint8 Flowers[4] = { CMPal::FlowerPink, CMPal::FlowerYellow, CMPal::FlowerWhite, CMPal::FlowerBlue };
	for (int32 I = 0; I < 14; ++I)
	{
		const float A = I * 2.f * PI / 14.f + 0.3f;
		const int32 X = C + FMath::RoundToInt(FMath::Cos(A) * (3.f + (I % 3)));
		const int32 Y = C + FMath::RoundToInt(FMath::Sin(A) * (3.f + (I % 3)));
		G.Set(X, Y, 0, CMPal::GrassDark1);
		if (I % 2 == 0) { G.Set(X, Y, 1, CMPal::GrassDark1); G.Set(X, Y, 2, Flowers[(I / 2) % 4]); }
		else { G.Set(X, Y, 1, CMPal::GrassTip); }
	}
	CMVoxelMesher::BuildSection(Mesh, 0, G, PropVoxel, FVector(-C - 1, -C - 1, 0) * PropVoxel, false, Mat);

	// Arrow board (points along +X, rotated to ArrowYaw): framed planks with painted marks.
	const int32 BL = 18, BH = 7;
	FCMVoxelGrid B(BL + 4, 2, BH);
	for (int32 X = 0; X < BL + 4; ++X)
		for (int32 Z = 0; Z < BH; ++Z)
		{
			const int32 Tip = X - (BL - 1); // the pointed end narrows over the last 4 columns
			if (Tip > 0 && FMath::Abs(Z - BH / 2) > 3 - Tip) continue;
			const bool bEdge = Z == 0 || Z == BH - 1 || X == 0 || (Tip > 0 && FMath::Abs(Z - BH / 2) == 3 - Tip);
			B.Set(X, 0, Z, bEdge ? CMPal::WoodDark : ((Z == 3) ? CMPal::Wood0 : CMPal::Wood1));
			B.Set(X, 1, Z, bEdge ? CMPal::WoodDark : CMPal::Wood0);
		}
	// Painted "writing" on both faces.
	for (int32 X = 3; X < BL - 1; ++X)
	{
		if ((X * 7) % 5 < 3) { B.Set(X, 0, 4, CMPal::WoodDark); B.Set(X, 1, 4, CMPal::WoodDark); }
		if ((X * 3) % 4 < 2 && X < BL - 4) { B.Set(X, 0, 2, CMPal::WoodDark); B.Set(X, 1, 2, CMPal::WoodDark); }
	}
	CMVoxelMesher::BuildSection(Board, 0, B, PropVoxel, FVector(-2, -1, 0) * PropVoxel, false, Mat);
	Board->SetRelativeLocation(FVector(0, 0, (H - 9) * PropVoxel));
	Board->SetRelativeRotation(FRotator(0, ArrowYaw - GetActorRotation().Yaw, 0));

	// v0.8.0 (Matt): the little lantern sits on top of the post, above the sign (it hung under the board).
	FCMVoxelGrid L(5, 5, 8);
	L.Box(2, 2, 6, 2, 2, 7, CMPal::SteelShade);
	L.Box(0, 0, 5, 4, 4, 5, CMPal::SteelShade);
	L.Box(0, 0, 0, 4, 4, 0, CMPal::SteelShade);
	for (int32 Z = 1; Z < 5; ++Z) { L.Set(0, 0, Z, CMPal::SteelShade); L.Set(4, 0, Z, CMPal::SteelShade); L.Set(0, 4, Z, CMPal::SteelShade); L.Set(4, 4, Z, CMPal::SteelShade); }
	FCMVoxelGrid Fl(5, 5, 8);
	Fl.Box(1, 1, 1, 3, 3, 2, CMPal::FireOrange);
	Fl.Set(2, 2, 3, CMPal::FireYellow); Fl.Set(2, 2, 4, CMPal::FireCore);
	if (Mat)
	{
		FlameMID = UMaterialInstanceDynamic::Create(Mat, this);
		FlameMID->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(1.f, 0.55f, 0.15f));
		FlameMID->SetScalarParameterValue(TEXT("Flash"), 1.1f);
	}
	const FVector LOrigin = FVector(-2.5f, -2.5f, 0.f) * PropVoxel;
	CMVoxelMesher::BuildSection(Lantern, 0, L, PropVoxel, LOrigin, false, Mat);
	CMVoxelMesher::BuildSection(Lantern, 1, Fl, PropVoxel, LOrigin, false, FlameMID ? static_cast<UMaterialInterface*>(FlameMID) : Mat);
	Lantern->SetRelativeLocation(FVector(0.f, 0.f, (H + 2) * PropVoxel));
	Light->SetRelativeLocation(FVector(0.f, 0.f, (H + 5) * PropVoxel));
	Phase = FMath::FRandRange(0.f, 10.f);
}

void ACMSignpost::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Phase += DeltaSeconds;
	// The lantern sways a touch and flickers.
	// (It stands on the post now: no swing.)
	const float Flicker = 0.85f + 0.1f * FMath::Sin(Phase * 8.3f) + 0.05f * FMath::Sin(Phase * 21.f);
	const float On = ACMDayNight::LampAmount(this, 0.2f);
	Light->SetIntensity(7.f * 0.85f * On); // v0.8: steady light, flickering flame
	Light->SetVisibility(On > 0.01f);
	if (FlameMID) { FlameMID->SetScalarParameterValue(TEXT("Flash"), 1.1f * Flicker * On); }
}

void ACMSignpost::Interact(ACMHero* Hero)
{
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		CMSfx::Play(this, TEXT("SignRead"), 0.6f);
		GM->StartDialogue(NSLOCTEXT("CM", "Signpost", "Signpost"), Lines, TArray<FText>(), nullptr, this);
	}
}

// =================================================================================================
// Guardian statue
// =================================================================================================

ACMGuardianStatue::ACMGuardianStatue()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Stone = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Stone"));
	Stone->SetupAttachment(Root);
	Stone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Crystals = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Crystals"));
	Crystals->SetupAttachment(Root);
	Crystals->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Root);
	Light->SetRelativeLocation(FVector(70.f, 0, 230.f));
	Light->SetLightColor(FLinearColor(0.35f, 0.85f, 1.f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(10.f);
	Light->SetAttenuationRadius(320.f);
	Light->SetCastShadows(false);
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetupAttachment(Root);
	Blocker->SetBoxExtent(FVector(66.f, 66.f, 130.f));
	Blocker->SetRelativeLocation(FVector(0, 0, 130.f));
	Blocker->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
}

void ACMGuardianStatue::BeginPlay()
{
	Super::BeginPlay();
	UMaterialInterface* Mat = VoxelMat();
	// Built facing +X with small voxels. Plinth: 12x12x5 worn stone with moss creeping over the top
	// edges and down the sides; on it a kneeling knight leaning on a sword, a crystal crest on the
	// helm, crystals set in the pauldrons, the chest and the sword's hilt.
	constexpr float V = 10.f;
	constexpr int32 SX = 14, SY = 14, SZ = 30;
	FCMVoxelGrid G(SX, SY, SZ), C(SX, SY, SZ);
	auto H = [](int32 X, int32 Y, int32 Z) { return (uint32)(X * 73856093) ^ (uint32)(Y * 19349663) ^ (uint32)(Z * 83492791); };
	for (int32 Z = 0; Z < 5; ++Z)
		for (int32 Y = 1; Y < SY - 1; ++Y)
			for (int32 X = 1; X < SX - 1; ++X)
			{
				const bool bEdge = X == 1 || X == SX - 2 || Y == 1 || Y == SY - 2;
				if (Z == 4 && (X == 1 || X == SX - 2) && (Y == 1 || Y == SY - 2)) continue; // worn corners
				uint8 Col = (H(X, Y, Z) % 3 == 0) ? CMPal::RuinStone1 : CMPal::RuinStone0;
				if (Z == 2 && bEdge) { Col = CMPal::Stone2; } // carved band
				const uint32 R = H(X, Y, Z) % 10;
				if ((Z == 4 && R < 7) || (Z == 3 && bEdge && R < 4) || (Z <= 2 && bEdge && R < 2)) { Col = R < 3 ? CMPal::Moss1 : CMPal::RuinMoss; }
				G.Set(X, Y, Z, Col);
			}
	// Kneeling figure (base z 5).
	const int32 B = 5;
	auto StoneCol = [&](int32 X, int32 Y, int32 Z) -> uint8 { const uint32 R = H(X, Y, Z) % 12; return R == 0 ? CMPal::RuinMoss : (R < 5 ? CMPal::Stone2 : CMPal::Stone1); };
	auto Fill = [&](int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1)
	{
		for (int32 Z = Z0; Z <= Z1; ++Z) for (int32 Y = Y0; Y <= Y1; ++Y) for (int32 X = X0; X <= X1; ++X) { G.Set(X, Y, Z, StoneCol(X, Y, Z)); }
	};
	Fill(3, 4, B, 7, 6, B + 2);        // left shin on the ground (kneeling)
	Fill(6, 8, B, 8, 9, B + 5);        // right leg, knee up
	Fill(3, 4, B + 3, 6, 9, B + 4);    // thighs / hips
	Fill(3, 4, B + 5, 7, 9, B + 12);   // torso
	Fill(2, 3, B + 11, 7, 10, B + 13); // pauldrons
	Fill(4, 5, B + 14, 7, 8, B + 18);  // helm
	G.Box(7, 5, B + 15, 7, 8, B + 15, CMPal::RockDark); // visor slit
	Fill(8, 3, B + 6, 9, 4, B + 9);    // left arm forward on the sword
	Fill(8, 9, B + 6, 9, 10, B + 9);   // right arm forward
	// The sword, point down in front of the knight.
	for (int32 Z = B; Z <= B + 8; ++Z) { G.Set(11, 6, Z, CMPal::Steel); G.Set(11, 7, Z, CMPal::SteelShade); }
	G.Box(11, 4, B + 9, 11, 9, B + 9, CMPal::Stone2); // crossguard
	G.Box(11, 6, B + 10, 11, 7, B + 11, CMPal::Stone1);
	// Crystals (separate mesh with the glowing material).
	C.Box(11, 6, B + 12, 11, 7, B + 12, CMPal::CrystalGlow); // pommel gem
	C.Box(5, 6, B + 19, 6, 7, B + 21, CMPal::CrystalGlow);   // crest
	C.Set(5, 6, B + 22, CMPal::CrystalGlow);
	C.Box(4, 2, B + 13, 5, 2, B + 14, CMPal::CrystalGlow);   // pauldron studs
	C.Box(4, 11, B + 13, 5, 11, B + 14, CMPal::CrystalGlow);
	C.Box(8, 6, B + 9, 8, 7, B + 10, CMPal::CrystalGlow);    // chest gem
	C.Set(13, 2, 5, CMPal::CrystalGlow); C.Set(13, 2, 6, CMPal::CrystalGlow);   // crystals growing from the plinth
	C.Set(0, 11, 1, CMPal::CrystalGlow); C.Set(0, 11, 2, CMPal::CrystalGlow); C.Set(0, 12, 1, CMPal::Crystal);
	C.Set(12, 12, 5, CMPal::Crystal);
	const FVector Off = FVector(-SX * 0.5f, -SY * 0.5f, 0.f) * V;
	CMVoxelMesher::BuildSection(Stone, 0, G, V, Off, false, Mat);
	CMVoxelMesher::BuildSection(Crystals, 0, C, V, Off, false, Mat);
	UMaterialInterface* Shiny = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Crystal.M_Crystal"));
	GlowMID = Crystals->CreateDynamicMaterialInstance(0, Shiny ? Shiny : Mat);
	if (const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { bUsed = GI->WorldFlags.Contains(Flag); }
	Glow = bUsed ? 0.15f : 1.f;
}

void ACMGuardianStatue::Interact(ACMHero* Hero)
{
	if (bUsed || !Hero) return;
	bUsed = true;
	BlessTime = 0.f;
	Blessed = Hero;
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->WorldFlags.Add(Flag); }
	CMSfx::PlayAt(this, TEXT("StatueChime"), GetActorLocation(), 1.f, 1.f, 0.f);
	CMSfx::DuckMusic(this, 0.4f, 2.5f);
	Hero->bCutsceneLock = true;
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		GM->ShowMessage(NSLOCTEXT("CM", "StatuePray", "The guardian's crystals flare... you feel stronger."), 3.f);
	}
}

void ACMGuardianStatue::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Phase += DeltaSeconds;
	float Target = bUsed ? 0.15f : 0.75f + 0.25f * FMath::Sin(Phase * 1.8f);
	if (BlessTime >= 0.f)
	{
		BlessTime += DeltaSeconds;
		// A bright flare, light pouring down over the hero, then the crystals fade to embers.
		Target = BlessTime < 1.6f ? 3.f : 0.15f;
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this); FX && BlessTime < 1.8f)
		{
			SparkTimer -= DeltaSeconds;
			if (SparkTimer <= 0.f)
			{
				SparkTimer = 0.02f;
				ACMHero* H = Blessed.Get();
				const FVector Base = H ? H->GetActorLocation() - FVector(0, 0, 80.f) : GetActorLocation();
				for (int32 K = 0; K < 3; ++K)
				{
					const float A = FMath::FRandRange(0.f, 2.f * PI);
					FCMVoxelParticle P;
					P.Location = Base + FVector(FMath::Cos(A) * 45.f, FMath::Sin(A) * 45.f, FMath::FRandRange(0.f, 20.f));
					P.Velocity = FVector(-FMath::Sin(A) * 60.f, FMath::Cos(A) * 60.f, FMath::FRandRange(160.f, 260.f));
					P.Color = FMath::RandBool() ? FLinearColor(0.45f, 0.95f, 1.f) : FLinearColor(1.f, 0.95f, 0.7f);
					P.Size = FMath::FRandRange(3.f, 6.f);
					P.Life = 0.9f;
					P.Gravity = 0.f;
					P.Glow = 4.f; P.GlowDecay = 2.f; P.MinGlow = 0.8f;
					FX->Add(P);
				}
			}
		}
		if (BlessTime > 2.f)
		{
			BlessTime = -1.f;
			if (ACMHero* H = Blessed.Get())
			{
				H->bCutsceneLock = false;
				H->GrantAttributeRaise();
				H->LevelUpHoldUntil = 0.f;
			}
		}
	}
	Glow = FMath::FInterpTo(Glow, Target, DeltaSeconds, BlessTime >= 0.f ? 8.f : 2.f);
	// v0.7.1: a dim glow while it waits (it shouldn't give itself away from afar); bright when it blesses.
	const bool bBless = BlessTime >= 0.f;
	Light->SetIntensity((bBless ? 22.f : 7.f) * Glow);
	if (GlowMID)
	{
		GlowMID->SetScalarParameterValue(TEXT("Flash"), bBless ? FMath::Min(0.7f, 0.12f + 0.3f * Glow) : FMath::Min(0.3f, 0.05f + 0.15f * Glow));
		GlowMID->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(0.1f, 0.7f, 1.f));
	}
}
