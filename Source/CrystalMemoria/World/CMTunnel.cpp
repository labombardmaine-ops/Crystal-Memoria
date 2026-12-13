#include "World/CMTunnel.h"
#include "World/CMArea.h"
#include "World/CMDayNight.h"
#include "Voxel/CMVoxelMesher.h"
#include "Voxel/CMVoxelTypes.h"
#include "Game/CMPixelFontData.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/CollisionProfile.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "Engine/World.h"

namespace
{
	constexpr int32 TV = CMWorld::TileVoxels;
	constexpr float VS = CMWorld::VoxelSize;
	constexpr int32 Hc = 22;      // ceiling (underside of the lagging) in voxels above the floor
	constexpr int32 RoofT = 5;    // roof thickness
	constexpr int32 Wall = 3;     // wall thickness
}

ACMTunnel::ACMTunnel()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	auto MakeMesh = [this](const TCHAR* Name)
	{
		UProceduralMeshComponent* M = CreateDefaultSubobject<UProceduralMeshComponent>(Name);
		M->SetupAttachment(Root);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return M;
	};
	Fixed = MakeMesh(TEXT("Fixed"));
	Roof = MakeMesh(TEXT("Roof"));
	NearWall = MakeMesh(TEXT("NearWall"));
	ShadowCaster = MakeMesh(TEXT("ShadowCaster"));
	ShadowCaster->SetRenderInMainPass(false);
	ShadowCaster->SetRenderInDepthPass(false);
	ShadowCaster->bCastHiddenShadow = true;
	Board = MakeMesh(TEXT("Board"));
	Roof->SetCastShadow(false);
	NearWall->SetCastShadow(false);
}

bool ACMTunnel::Contains(const FVector& P, float Margin) const
{
	const FVector L = GetActorTransform().InverseTransformPosition(P);
	return L.X >= XA * VS - Margin && L.X <= XB * VS + Margin && L.Y >= -Margin && L.Y <= WidthTiles * TV * VS + Margin && L.Z > -200.f && L.Z < 500.f;
}

bool ACMTunnel::IsInside(const UObject* WorldContext, const FVector& P)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return false;
	for (TActorIterator<ACMTunnel> It(W); It; ++It) { if (It->Contains(P)) return true; }
	return false;
}

void ACMTunnel::BeginPlay()
{
	Super::BeginPlay();
	Build();
}

void ACMTunnel::Build()
{
	using namespace CMPal;
	// Along X: from the mouth to three tiles past the map edge (the dark far end).
	const int32 Len = LenTiles * TV;
	if (MouthSide < 0) { XA = 0; XB = Len + 3 * TV; } else { XA = -3 * TV; XB = Len; }
	const int32 W = WidthTiles * TV;                      // floor width in voxels
	const int32 Mouth = MouthSide < 0 ? XA : XB - 1;      // the mouth's first column
	const int32 Far = MouthSide < 0 ? XB - 1 : XA;        // the far end column
	const int32 NX = XB - XA + 2, NY = W + 2 * Wall + 6, NZ = Hc + RoofT + 12;
	const int32 OY = Wall + 3;                             // grid Y of floor y=0
	auto GX = [&](int32 X) { return X - XA + 1; };
	FCMVoxelGrid GF(NX, NY, NZ), GR(NX, NY, NZ), GN(NX, NY, NZ);
	auto StoneCol = [&](int32 X, int32 Y, int32 Z)
	{
		// Rough stone blocks with dark mortar lines.
		const bool bCourse = (Z % 4) == 0;
		const bool bJoint = ((X + (Z / 4) * 3) % 7) == 0;
		if (bCourse || bJoint) return (uint8)RockDark;
		const float N = CMHash01(X >> 1, Y, Z >> 1, 521);
		return (uint8)(N < 0.35f ? Stone0 : N < 0.7f ? Stone1 : N < 0.9f ? Stone2 : Rock2);
	};
	const int32 FrameStep = 2 * TV;
	auto IsFrameX = [&](int32 X) { const int32 D = FMath::Abs(X - Mouth); return D % FrameStep == 2 || D % FrameStep == 3; };
	for (int32 X = XA; X < XB; ++X)
	{
		const int32 Gx = GX(X);
		const bool bMouthCol = FMath::Abs(X - Mouth) <= 1;
		// Walls: the far (north, -Y side in the grid is y<0) wall stays; the near (+Y) wall fades.
		for (int32 Z = 0; Z < Hc + 2; ++Z)
			for (int32 T = 0; T < Wall; ++T)
			{
				GF.Set(Gx, OY - 1 - T, Z, StoneCol(X, -1 - T, Z));
				GN.Set(Gx, OY + W + T, Z, StoneCol(X, W + T, Z));
			}
		// Roof slab with a rough mossy top.
		for (int32 Y = -Wall - 2; Y < W + Wall + 2; ++Y)
		{
			const int32 Bump = (int32)(CMHash01(X >> 1, Y >> 1, 3, 523) * 3.f);
			for (int32 Z = Hc; Z < Hc + RoofT + Bump; ++Z)
			{
				const bool bTop = Z == Hc + RoofT + Bump - 1;
				const float N = CMHash01(X, Y, Z, 527);
				GR.Set(Gx, OY + Y, Z, bTop ? (N < 0.55f ? GrassDark0 : N < 0.85f ? Moss0 : Rock1) : StoneCol(X, Y, Z));
			}
		}
		// Plank lagging just under the roof: boards across the tunnel with dark gaps.
		for (int32 Y = 0; Y < W; ++Y) { if ((X % 3) != 0) { GR.Set(Gx, OY + Y, Hc - 1, (X / 3) % 2 ? Wood0 : Wood1); } else { GR.Set(Gx, OY + Y, Hc - 1, WoodDark); } }
		// Timber frames: posts against both walls, a crossbeam and corner braces.
		if (IsFrameX(X) || bMouthCol)
		{
			const int32 PostW = bMouthCol ? 3 : 2;
			for (int32 Z = 0; Z < Hc - 1; ++Z)
				for (int32 T = 0; T < PostW - 1; ++T)
				{
					const uint8 C = (Z + X) % 5 == 0 ? WoodDark : Trunk;
					GF.Set(Gx, OY + T, Z, C);           // north post (stays)
					GN.Set(Gx, OY + W - 1 - T, Z, C);   // south post (fades with its wall)
				}
			for (int32 Y = 0; Y < W; ++Y) { GR.Set(Gx, OY + Y, Hc - 2, Trunk); GR.Set(Gx, OY + Y, Hc - 3, (Y % 6 == 0) ? WoodDark : Trunk); }
			for (int32 K = 1; K <= 4; ++K)
			{
				GR.Set(Gx, OY + K, Hc - 3 - K, Trunk);
				GR.Set(Gx, OY + W - 1 - K, Hc - 3 - K, Trunk);
			}
		}
	}
	// From outside, the frames show through the near wall: timber columns set into the stone,
	// and a long beam along its top.
	for (int32 X = XA; X < XB; ++X)
	{
		const int32 Gx = GX(X);
		const int32 Yo = OY + W + Wall - 1;
		if (IsFrameX(X) || FMath::Abs(X - Mouth) <= 1) { for (int32 Z = 0; Z < Hc; ++Z) { GN.Set(Gx, Yo, Z, (Z + X) % 5 == 0 ? WoodDark : Trunk); } }
		GN.Set(Gx, Yo, Hc, Trunk); GN.Set(Gx, Yo, Hc + 1, (X % 4) ? Trunk : WoodDark);
		GN.Set(Gx, Yo - 1, Hc + 1, Trunk);
	}
	// The dark far end: a black wall past the map edge so the tunnel seems to go on into the dark.
	for (int32 Y = -Wall; Y < W + Wall; ++Y) for (int32 Z = 0; Z < Hc + 2; ++Z) { GF.Set(GX(Far), OY + Y, Z, Black); }
	// The rock face over the mouth, and vines trailing down from it.
	const int32 Out = MouthSide < 0 ? -1 : 1;
	for (int32 Y = -Wall - 4; Y < W + Wall + 4; ++Y)
		for (int32 Z = Hc - 2; Z < Hc + RoofT + 8; ++Z)
		{
			const int32 Top = Hc + RoofT + 4 + (int32)(CMHash01(Y >> 1, 0, 5, 529) * 4.f);
			if (Z > Top) continue;
			if (Z < Hc && Y >= 0 && Y < W) continue; // keep the opening clear
			GR.Set(GX(Mouth), OY + Y, Z, Z >= Top - 1 ? GrassDark1 : StoneCol(Mouth, Y, Z));
		}
	for (int32 Y = -2; Y < W + 2; ++Y)
	{
		if (CMHash01(Y, 0, 7, 531) < 0.45f) continue;
		const int32 L = 3 + (int32)(CMHash01(Y, 1, 7, 533) * 9.f);
		for (int32 K = 0; K < L; ++K)
		{
			const int32 Gx = GX(Mouth) + Out;
			if (Gx < 0 || Gx >= NX) break;
			GR.Set(Gx, OY + Y, Hc + 3 - K, (K + Y) % 3 == 0 ? VineDark : Vine);
		}
	}
	const FVector Origin(-(1 - XA) * VS, -OY * VS, 0.f);
	CMVoxelMesher::BuildSection(Fixed, 0, GF, VS, Origin + FVector(-XA * VS + XA * VS, 0, 0), false, VoxelMat);
	CMVoxelMesher::BuildSection(Roof, 0, GR, VS, Origin, false, VoxelMat);
	CMVoxelMesher::BuildSection(NearWall, 0, GN, VS, Origin, false, VoxelMat);
	// The shadow caster: roof + near wall together.
	{
		FCMVoxelGrid GS = GR;
		for (int32 I = 0; I < GS.Data.Num(); ++I) { if (GN.Data[I]) { GS.Data[I] = GN.Data[I]; } }
		CMVoxelMesher::BuildSection(ShadowCaster, 0, GS, VS, Origin, false, VoxelMat);
	}

	// The name board over the mouth: dark planks with the letters raised in pale wood.
	{
		const float PV = VS * 0.5f;
		const FString Txt = BoardText.ToUpper();
		int32 TextW = 0;
		for (TCHAR Ch : Txt) { const int32 I = FMath::Clamp((int32)Ch - 32, 0, 94); TextW += CMPixelFontData::Advance[I]; }
		const int32 BW = TextW + 6, BH = 12;
		FCMVoxelGrid B(BW, 2, BH);
		for (int32 X = 0; X < BW; ++X) for (int32 Z = 0; Z < BH; ++Z)
		{
			const bool bEdge = X == 0 || Z == 0 || X == BW - 1 || Z == BH - 1;
			B.Set(X, 1, Z, bEdge ? WoodDark : ((Z / 3) % 2 ? Wood0 : Wood1));
		}
		int32 Cx = 3;
		for (TCHAR Ch : Txt)
		{
			const int32 I = FMath::Clamp((int32)Ch - 32, 0, 94);
			for (int32 R = 0; R < 7; ++R)
				for (int32 C = 0; C < 5; ++C)
				{
					if (CMPixelFontData::Rows[I][R] & (0x10 >> C)) { B.Set(BW - 1 - (Cx + C - CMPixelFontData::FirstCol[I]), 0, BH - 3 - R, Bread); } // mirrored: the board is turned round to face the road
				}
			Cx += CMPixelFontData::Advance[I];
		}
		CMVoxelMesher::BuildSection(Board, 0, B, PV, FVector(-BW * 0.5f * PV, -PV, 0.f), false, VoxelMat);
		// On the face of the tunnel by the mouth, facing the road (and the camera).
		const float MX = (MouthSide < 0 ? XA + 1.6f * TV : XB - 1.6f * TV) * VS;
		Board->SetRelativeLocation(FVector(MX, (W + Wall + 0.2f) * VS, (Hc - 8) * VS));
		Board->SetRelativeRotation(FRotator(0, 180.f, 0));
		// Two short chains up to the beam.
		FCMVoxelGrid Chain(1, 1, 12);
		Chain.Box(0, 0, 0, 0, 0, 11, SteelShade);
		for (int32 K = 0; K < 2; ++K)
		{
			UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(this);
			C->SetupAttachment(Board); C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->RegisterComponent();
			CMVoxelMesher::BuildSection(C, 0, Chain, PV, FVector(((K == 0 ? 2 : BW - 3) - BW * 0.5f) * PV, 0.f, BH * PV), false, VoxelMat);
		}
	}

	// Collision: solid walls along both sides (taller than any jump) and the dark far end, and a
	// gate at the mouth that only enemies bump into.
	auto AddBox = [this](const FVector& C, const FVector& Ext, bool bEnemyOnly)
	{
		UBoxComponent* Bx = NewObject<UBoxComponent>(this);
		Bx->SetupAttachment(Root);
		Bx->SetRelativeLocation(C);
		Bx->SetBoxExtent(Ext);
		if (bEnemyOnly)
		{
			// The hero's capsule ignores this object type (deep-water blockers use it too).
			Bx->SetCollisionObjectType(ECC_Vehicle);
			Bx->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Bx->SetCollisionResponseToAllChannels(ECR_Ignore);
			Bx->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		}
		else { Bx->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName); }
		Bx->RegisterComponent();
		Blockers.Add(Bx);
	};
	const float CX = (XA + XB) * 0.5f * VS, HX = (XB - XA) * 0.5f * VS;
	AddBox(FVector(CX, -Wall * 0.5f * VS, 300.f), FVector(HX, Wall * 0.5f * VS, 300.f), false);
	AddBox(FVector(CX, (W + Wall * 0.5f) * VS, 300.f), FVector(HX, Wall * 0.5f * VS, 300.f), false);
	AddBox(FVector((Far + 0.5f) * VS, W * 0.5f * VS, 300.f), FVector(VS, W * 0.5f * VS, 300.f), false);
	AddBox(FVector((Mouth + (MouthSide < 0 ? 2.f : -1.f)) * VS, W * 0.5f * VS, 150.f), FVector(VS * 0.5f, W * 0.5f * VS, 150.f), true);

	// Two lanterns hanging from the frames, lit at night.
	if (VoxelMat) { FlameMID = UMaterialInstanceDynamic::Create(VoxelMat, this); FlameMID->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(1.f, 0.55f, 0.15f)); }
	FCMVoxelGrid LG(5, 5, 9);
	LG.Box(2, 2, 6, 2, 2, 8, SteelShade);
	LG.Box(0, 0, 5, 4, 4, 5, SteelShade);
	LG.Box(0, 0, 0, 4, 4, 0, SteelShade);
	for (int32 Z = 1; Z < 5; ++Z) { LG.Set(0, 0, Z, SteelShade); LG.Set(4, 0, Z, SteelShade); LG.Set(0, 4, Z, SteelShade); LG.Set(4, 4, Z, SteelShade); }
	FCMVoxelGrid FG(3, 3, 3);
	FG.Box(0, 0, 0, 2, 2, 1, FireOrange); FG.Set(1, 1, 2, FireYellow);
	const int32 NL = 2;
	for (int32 I = 0; I < NL; ++I)
	{
		const int32 X = Mouth - MouthSide * (I * 2 + 1) * TV * MouthSide * MouthSide;
		const int32 LX = MouthSide < 0 ? Mouth + (I * 2 + 1) * TV + 2 : Mouth - (I * 2 + 1) * TV - 2;
		const FVector P((LX + 0.5f) * VS, W * 0.5f * VS, (Hc - 4) * VS - 9 * VS * 0.5f);
		UProceduralMeshComponent* LM = NewObject<UProceduralMeshComponent>(this);
		LM->SetupAttachment(Root); LM->SetCollisionEnabled(ECollisionEnabled::NoCollision); LM->RegisterComponent();
		LM->SetRelativeLocation(P);
		CMVoxelMesher::BuildSection(LM, 0, LG, VS * 0.5f, FVector(-2.5f, -2.5f, 0.f) * VS * 0.5f, false, VoxelMat);
		UProceduralMeshComponent* FM = NewObject<UProceduralMeshComponent>(this);
		FM->SetupAttachment(LM); FM->SetCollisionEnabled(ECollisionEnabled::NoCollision); FM->SetCastShadow(false); FM->RegisterComponent();
		CMVoxelMesher::BuildSection(FM, 0, FG, VS * 0.5f, FVector(-1.5f, -1.5f, 1.f) * VS * 0.5f, false, FlameMID ? (UMaterialInterface*)FlameMID : VoxelMat.Get());
		LampFlames.Add(FM);
		UPointLightComponent* L = NewObject<UPointLightComponent>(this);
		L->SetupAttachment(LM); L->SetRelativeLocation(FVector(0, 0, 2.f * VS * 0.5f));
		L->SetLightColor(FLinearColor(1.f, 0.64f, 0.32f));
		L->SetIntensityUnits(ELightUnits::Candelas); L->SetIntensity(0.f);
		L->SetAttenuationRadius(700.f); L->SetCastShadows(false);
		L->RegisterComponent();
		Lamps.Add(L);
		(void)X;
	}
}

void ACMTunnel::SetFade(UProceduralMeshComponent* M, TObjectPtr<UMaterialInstanceDynamic>& MID, float& Cur, float Target, float Dt)
{
	const float New = FMath::FInterpConstantTo(Cur, Target, Dt, 3.f);
	if (New == Cur && Dt > 0.f) return;
	Cur = New;
	M->SetVisibility(New < 0.999f);
	if (New <= 0.001f || !FadeMat) { M->SetMaterial(0, VoxelMat); return; }
	if (!MID) { MID = UMaterialInstanceDynamic::Create(FadeMat, this); }
	MID->SetScalarParameterValue(TEXT("Fade"), New);
	M->SetMaterial(0, MID);
}

void ACMTunnel::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Time += DeltaSeconds;
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	bool bRoofOff = false, bWallOff = false;
	if (Hero)
	{
		const FVector HL = Hero->GetActorLocation();
		const bool bInside = Contains(HL, 60.f);
		// Is the roof (or near wall) between the camera and the hero? Then it gets out of the way.
		FVector Cam = HL + FVector(0, 600.f, 600.f);
		if (const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0)) { if (PC->PlayerCameraManager) { Cam = PC->PlayerCameraManager->GetCameraLocation(); } }
		const FTransform T = GetActorTransform();
		const FVector LC = T.InverseTransformPosition(Cam), LH = T.InverseTransformPosition(HL + FVector(0, 0, 60.f));
		const float W = WidthTiles * TV * VS;
		const FBox RoofBox(FVector(XA * VS, -(Wall + 2) * VS, (Hc - 3) * VS), FVector(XB * VS, W + (Wall + 2) * VS, (Hc + RoofT + 10) * VS));
		const FBox NearBox(FVector(XA * VS, W, -50.f), FVector(XB * VS, W + Wall * VS, (Hc + 2) * VS));
		FVector HitL, HitN; float TimeL;
		bRoofOff = bInside || FMath::LineExtentBoxIntersection(RoofBox, LH, LC, FVector(30.f), HitL, HitN, TimeL);
		bWallOff = (bInside && LC.Y > W * 0.5f) || FMath::LineExtentBoxIntersection(NearBox, LH, LC, FVector(30.f), HitL, HitN, TimeL);
	}
	SetFade(Roof, RoofMID, RoofFade, bRoofOff ? 0.85f : 0.f, DeltaSeconds);
	SetFade(NearWall, WallMID, WallFade, bWallOff ? 0.85f : 0.f, DeltaSeconds);
	// The name board hangs on the near wall: it gets out of the way with it.
	if (Board) { Board->SetVisibility(WallFade < 0.3f, true); }
	// Lanterns: lit from dusk to dawn.
	const float H = ACMDayNight::GetHour(this);
	LampOn = FMath::FInterpConstantTo(LampOn, (H >= 18.f || H < 6.5f) ? 1.f : 0.f, DeltaSeconds, 1.f);
	const float Flicker = 0.86f + 0.08f * FMath::Sin(Time * 9.3f) + 0.06f * FMath::Sin(Time * 22.7f);
	for (UPointLightComponent* L : Lamps) { L->SetIntensity(14.f * Flicker * LampOn); L->SetVisibility(LampOn > 0.01f); }
	for (UProceduralMeshComponent* F : LampFlames) { F->SetVisibility(LampOn > 0.01f); }
	if (FlameMID) { FlameMID->SetScalarParameterValue(TEXT("Flash"), 1.1f * Flicker * LampOn); }
}
