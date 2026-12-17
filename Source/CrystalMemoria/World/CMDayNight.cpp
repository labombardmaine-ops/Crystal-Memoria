#include "World/CMDayNight.h"
#include "World/CMArea.h"
#include "Characters/CMHero.h"
#include "Game/CMGameInstance.h"
#include "Game/CMGameMode.h"
#include "Game/CMSfx.h"
#include "Voxel/CMVoxelMesher.h"
#include "Voxel/CMVoxelLook.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "CrystalMemoria.h"
#include "Engine/PostProcessVolume.h"
#include "Materials/MaterialParameterCollection.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Engine/CollisionProfile.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

using namespace CMWorld;

namespace
{
	UMaterialInterface* DayVoxelMat() { return LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel")); }
	float DaySmooth(float E0, float E1, float X) { const float T = FMath::Clamp((X - E0) / (E1 - E0), 0.f, 1.f); return T * T * (3.f - 2.f * T); }

	/** Adds an axis-aligned cube (all six faces) to raw mesh arrays. */
	void AddCube(FCMMeshData& M, const FVector& C, float Half, const FLinearColor& Col)
	{
		static const FVector N[6] = { FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0), FVector(0, 0, 1), FVector(0, 0, -1) };
		for (int32 F = 0; F < 6; ++F)
		{
			const FVector Nn = N[F];
			const FVector U = FMath::Abs(Nn.Z) > 0.5f ? FVector(1, 0, 0) : FVector(0, 0, 1);
			const FVector V = FVector::CrossProduct(Nn, U);
			const int32 B = M.Vertices.Num();
			const FVector P = C + Nn * Half;
			M.Vertices.Add(P - U * Half - V * Half); M.Vertices.Add(P + U * Half - V * Half);
			M.Vertices.Add(P + U * Half + V * Half); M.Vertices.Add(P - U * Half + V * Half);
			for (int32 K = 0; K < 4; ++K) { M.Normals.Add(Nn); M.Colors.Add(Col); M.UVs.Add(FVector2D(0, 0)); }
			M.Triangles.Append({ B, B + 2, B + 1, B, B + 3, B + 2 });
		}
	}

	void MeshToSection(UProceduralMeshComponent* Comp, int32 Section, const FCMMeshData& M, UMaterialInterface* Mat)
	{
		CMVoxelMesher::CreateSection(Comp, Section, M, false);
		if (Mat) { Comp->SetMaterial(Section, Mat); }
	}
}

// =============================================================================================
// Time helpers
// =============================================================================================

float ACMDayNight::GetHour(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UCMGameInstance* GI = W ? W->GetGameInstance<UCMGameInstance>() : nullptr;
	return GI ? GI->TimeOfDay : 12.f;
}

void ACMDayNight::SetHour(const UObject* WorldContext, float Hour)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (UCMGameInstance* GI = W ? W->GetGameInstance<UCMGameInstance>() : nullptr)
	{
		GI->TimeOfDay = FMath::Fmod(FMath::Fmod(Hour, 24.f) + 24.f, 24.f);
	}
}

float ACMDayNight::GetNight(const UObject* WorldContext)
{
	const float H = GetHour(WorldContext);
	// Dusk from 18:00 to 20:00, dawn from 4:30 to 6:30.
	return FMath::Max(DaySmooth(18.9f, 20.2f, H), 1.f - DaySmooth(4.4f, 5.6f, H));
}

float ACMDayNight::LampAmount(const UObject* WorldContext, float Offset)
{
	const float H = GetHour(WorldContext);
	return FMath::Max(DaySmooth(18.8f + Offset, 19.1f + Offset, H), 1.f - DaySmooth(5.6f + Offset, 5.9f + Offset, H));
}

bool ACMDayNight::AreShopsOpen(const UObject* WorldContext)
{
	const float H = GetHour(WorldContext);
	return H >= ShopsOpen && H < ShopsClose;
}

FString ACMDayNight::FormatHour(float Hour)
{
	const int32 Total = FMath::FloorToInt(FMath::Fmod(Hour, 24.f) * 60.f);
	int32 Hh = Total / 60;
	const int32 Mm = (Total % 60) / 10 * 10; // a clock that ticks in ten-minute steps
	const bool bPM = Hh >= 12;
	Hh %= 12;
	if (Hh == 0) { Hh = 12; }
	return FString::Printf(TEXT("%d:%02d %s"), Hh, Mm, bPM ? TEXT("PM") : TEXT("AM"));
}

// =============================================================================================
// The sky
// =============================================================================================

ACMDayNight::ACMDayNight()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	SkyDome = CreateDefaultSubobject<USceneComponent>(TEXT("SkyDome"));
	SkyDome->SetupAttachment(Root);
	SkyDome->SetUsingAbsoluteLocation(true);
	SkyDome->SetUsingAbsoluteRotation(true);
	Stars = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Stars"));
	Stars->SetupAttachment(SkyDome);
	MoonDisc = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("MoonDisc"));
	MoonDisc->SetupAttachment(SkyDome);
	Mountains = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mountains"));
	Mountains->SetupAttachment(Root);
	for (UProceduralMeshComponent* C : { Stars.Get(), MoonDisc.Get(), Mountains.Get() })
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->bAffectDistanceFieldLighting = false;
	}
}

void ACMDayNight::BeginPlay()
{
	Super::BeginPlay();
	FindLights();
	BuildSky();
	Apply(GetHour(this));
}

void ACMDayNight::FindLights()
{
	UWorld* W = GetWorld();
	for (TActorIterator<ADirectionalLight> It(W); It; ++It)
	{
		UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (L && !Sun) { Sun = L; }
	}
	for (TActorIterator<ASkyLight> It(W); It; ++It) { SkyLight = It->GetLightComponent(); break; }
	for (TActorIterator<AExponentialHeightFog> It(W); It; ++It) { Fog = It->GetComponent(); break; }
	for (TActorIterator<APostProcessVolume> It(W); It; ++It)
	{
		if (It->bUnbound) { Post = *It; BaseExposure = It->Settings.AutoExposureBias; break; }
	}
	if (Sun) { Sun->SetMobility(EComponentMobility::Movable); Sun->SetForwardShadingPriority(1); }
	// Moonlight: a second, cool directional light that takes over at night.
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADirectionalLight* MoonActor = W->SpawnActor<ADirectionalLight>(FVector::ZeroVector, FRotator(-50.f, 140.f, 0.f), P))
	{
		Moon = Cast<UDirectionalLightComponent>(MoonActor->GetLightComponent());
		if (Moon)
		{
			Moon->SetMobility(EComponentMobility::Movable);
			Moon->SetLightColor(FLinearColor(0.55f, 0.68f, 1.f));
			Moon->SetIntensity(0.f);
			Moon->SetAtmosphereSunLight(false);
			Moon->SetDynamicShadowCascades(2);
			Moon->SetForwardShadingPriority(0);
		}
	}
}

void ACMDayNight::BuildSky()
{
	UMaterialInterface* Mat = DayVoxelMat();
	FRandomStream R(1234);

	// Where the area is: the sky's features ring it.
	if (const ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		if (const ACMArea* Area = GM->GetArea())
		{
			const FCMTileMap& Map = Area->GetMap();
			const FVector A = Area->TileToWorld(FIntPoint(0, 0)), B = Area->TileToWorld(FIntPoint(Map.Width - 1, Map.Height - 1));
			MapCenter = (A + B) * 0.5f;
			MapCenter.Z = Area->GetActorLocation().Z;
			MapRadius = FMath::Max(FMath::Abs(B.X - A.X), FMath::Abs(B.Y - A.Y)) * 0.5f;
		}
	}

	// Stars: small glowing cubes scattered over the upper sky, a few brighter and tinted.
	{
		FCMMeshData M;
		const float Radius = 60000.f;
		for (int32 I = 0; I < 700; ++I)
		{
			const float Az = R.FRandRange(0.f, 2.f * PI);
			const float El = FMath::Asin(R.FRandRange(0.02f, 1.f));
			const FVector Dir(FMath::Cos(El) * FMath::Cos(Az), FMath::Cos(El) * FMath::Sin(Az), FMath::Sin(El));
			const float Big = R.FRand() < 0.08f ? 2.f : 1.f;
			const float Tint = R.FRand();
			const FLinearColor C = Tint < 0.15f ? FLinearColor(1.f, 0.85f, 0.7f) : (Tint < 0.3f ? FLinearColor(0.75f, 0.85f, 1.f) : FLinearColor(1.f, 1.f, 1.f));
			AddCube(M, Dir * Radius, 70.f * Big * R.FRandRange(0.8f, 1.2f), C);
		}
		if (Mat)
		{
			StarMID = UMaterialInstanceDynamic::Create(Mat, this);
			StarMID->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(1.f, 1.f, 1.f));
			StarMID->SetScalarParameterValue(TEXT("Flash"), 0.f);
		}
		MeshToSection(Stars, 0, M, StarMID ? static_cast<UMaterialInterface*>(StarMID) : Mat);
	}

	// The moon: a pale voxel disc with grey seas, glowing softly.
	{
		const int32 D = 15;
		FCMVoxelGrid G(D, 2, D);
		for (int32 Z = 0; Z < D; ++Z)
			for (int32 X = 0; X < D; ++X)
			{
				const float DX = X - (D - 1) * 0.5f, DZ = Z - (D - 1) * 0.5f;
				if (DX * DX + DZ * DZ > (D * 0.5f) * (D * 0.5f)) continue;
				const bool bSea = (FMath::Square(DX + 2.f) + FMath::Square(DZ - 2.f) < 6.f) || (FMath::Square(DX - 3.f) + FMath::Square(DZ + 2.5f) < 4.f) || (FMath::Square(DX + 1.f) + FMath::Square(DZ + 4.f) < 2.f);
				G.Set(X, 0, Z, bSea ? CMPal::CloudShade : CMPal::CloudWhite);
				G.Set(X, 1, Z, CMPal::CloudShade);
			}
		if (Mat)
		{
			MoonMID = UMaterialInstanceDynamic::Create(Mat, this);
			MoonMID->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(0.85f, 0.9f, 1.f));
			MoonMID->SetScalarParameterValue(TEXT("Flash"), 1.f);
		}
		const float VS = 150.f;
		CMVoxelMesher::BuildSection(MoonDisc, 0, G, VS, FVector(-D * 0.5f, -1.f, -D * 0.5f) * VS, false, MoonMID ? static_cast<UMaterialInterface*>(MoonMID) : Mat);
	}

	// Mountains: a ring of purple peaks with snow caps, far beyond the edges of the area.
	{
		const float VS = 300.f;
		const int32 N = 26;
		for (int32 I = 0; I < N; ++I)
		{
			const int32 Rad = R.RandRange(16, 26);
			const int32 H = R.RandRange(12, 22);
			FCMVoxelGrid G(2 * Rad + 1, 2 * Rad + 1, H + 1);
			const float Lean = R.FRandRange(-0.25f, 0.25f);
			for (int32 Y = 0; Y <= 2 * Rad; ++Y)
				for (int32 X = 0; X <= 2 * Rad; ++X)
				{
					const float DX = (X - Rad) / (float)Rad, DY = (Y - Rad) / (float)Rad;
					const float Dist = FMath::Sqrt(DX * DX + DY * DY);
					// A craggy cone: ridges from a few angular waves and blocky noise.
					const float Ang = FMath::Atan2(DY, DX);
					const float Ridge = 0.12f * FMath::Sin(Ang * 3.f + I) + 0.08f * FMath::Sin(Ang * 7.f + I * 2.f);
					const float Top = H * FMath::Clamp(1.f - Dist + Ridge + Lean * DX * 0.5f, 0.f, 1.f) + (CMHash01(X / 2, Y / 2, I, 91) - 0.5f) * 2.f;
					const int32 TopZ = FMath::Clamp(FMath::RoundToInt(Top), 0, H);
					for (int32 Z = 0; Z < TopZ; ++Z)
					{
						const float F = Z / (float)H;
						uint8 Col = CMHash01(X, Y, Z, 93) < 0.5f ? CMPal::Mountain0 : CMPal::Mountain1;
						if (F > 0.68f + 0.08f * CMHash01(X, Y, 0, 95) && Z >= TopZ - 3) { Col = Z == TopZ - 1 ? CMPal::CloudWhite : CMPal::CloudShade; }
						G.Set(X, Y, Z, Col);
					}
				}
			const float Ang = (I + R.FRandRange(-0.3f, 0.3f)) / N * 2.f * PI;
			const float Dist = MapRadius + R.FRandRange(26000.f, 36000.f);
			const FVector Base = MapCenter + FVector(FMath::Cos(Ang) * Dist, FMath::Sin(Ang) * Dist, -1500.f);
			CMVoxelMesher::BuildSection(Mountains, I, G, VS, Base - FVector(Rad + 0.5f, Rad + 0.5f, 0) * VS, false, Mat);
		}
	}

	// Clouds: puffy voxel clumps drifting slowly on the wind, high above the camera.
	for (int32 I = 0; I < 26; ++I)
	{
		UProceduralMeshComponent* C = NewObject<UProceduralMeshComponent>(this);
		C->SetupAttachment(Root);
		C->SetUsingAbsoluteLocation(true);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(true);
		C->RegisterComponent();
		const int32 SX = R.RandRange(10, 20), SY = R.RandRange(6, 12), SZ = R.RandRange(3, 5);
		FCMVoxelGrid G(SX, SY, SZ);
		// Three or four overlapping blobs, flat on the bottom, shaded underneath.
		const int32 NB = R.RandRange(3, 4);
		for (int32 B = 0; B < NB; ++B)
		{
			const float CX = R.FRandRange(SX * 0.25f, SX * 0.75f), CY = R.FRandRange(SY * 0.3f, SY * 0.7f);
			const float RX = R.FRandRange(SX * 0.22f, SX * 0.4f), RY = R.FRandRange(SY * 0.3f, SY * 0.5f), RZ = R.FRandRange(SZ * 0.6f, SZ * 1.f);
			for (int32 Z = 0; Z < SZ; ++Z)
				for (int32 Y = 0; Y < SY; ++Y)
					for (int32 X = 0; X < SX; ++X)
					{
						const float Q = FMath::Square((X + 0.5f - CX) / RX) + FMath::Square((Y + 0.5f - CY) / RY) + FMath::Square((Z + 0.5f) / RZ);
						if (Q <= 1.f) { G.Set(X, Y, Z, Z == 0 ? CMPal::CloudShade : CMPal::CloudWhite); }
					}
		}
		// A few drift right over the area, high above the camera (their shadows slide across the
		// ground); most hang far out toward the horizon, where the close view looks.
		const bool bOverhead = I < 8;
		const float VS = bOverhead ? 110.f : 260.f;
		CMVoxelMesher::BuildSection(C, 0, G, VS, FVector(-SX * 0.5f, -SY * 0.5f, 0) * VS, false, Mat);
		FVector L;
		if (bOverhead)
		{
			const float Spread = MapRadius + 6000.f;
			L = MapCenter + FVector(R.FRandRange(-Spread, Spread), R.FRandRange(-Spread, Spread), R.FRandRange(10000.f, 12500.f));
		}
		else
		{
			const float Ang = R.FRandRange(0.f, 2.f * PI), Dist = MapRadius + R.FRandRange(16000.f, 42000.f);
			L = MapCenter + FVector(FMath::Cos(Ang) * Dist, FMath::Sin(Ang) * Dist, R.FRandRange(3500.f, 6500.f));
			C->SetCastShadow(false);
		}
		C->SetWorldLocation(L);
		Clouds.Add(C);
		CloudVel.Add(FVector(R.FRandRange(35.f, 60.f), R.FRandRange(8.f, 16.f), 0.f) * (bOverhead ? 1.f : 2.5f));
	}
}

void ACMDayNight::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	if (GI)
	{
		GI->TimeOfDay = FMath::Fmod(GI->TimeOfDay + DeltaSeconds * 24.f / (RealMinutesPerDay * 60.f), 24.f);
	}
	const float Hour = GetHour(this);

	// Tell the materials how bright the sky is (the reflected sky in water and crystals dims at night).
	if (!WorldMPC) { WorldMPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Voxel/MPC_World.MPC_World")); }
	if (UMaterialParameterCollection* MPC = WorldMPC)
	{
		const float Daylight = FMath::Clamp(FMath::Min(Hour - 5.f, 20.f - Hour) / 1.5f, 0.f, 1.f);
		UKismetMaterialLibrary::SetScalarParameterValue(this, MPC, TEXT("Daylight"), Daylight);
		static float LoggedDaylight = -1.f;
		if (FMath::Abs(LoggedDaylight - Daylight) > 0.3f) { LoggedDaylight = Daylight; UE_LOG(LogCrystal, Log, TEXT("Daylight %.2f (hour %.1f)"), Daylight, Hour); }
	}
	// v0.8.0 voxel look: the Graphics tab's material switches (edge highlights, detail, glow).
	CMVoxelLook::Apply(this);

	// The dome of stars and the moon follow the camera so they always sit at the horizon's distance.
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager) { SkyDome->SetWorldLocation(PC->PlayerCameraManager->GetCameraLocation()); }
	}
	// Clouds drift and wrap around.
	for (int32 I = 0; I < Clouds.Num(); ++I)
	{
		const float Spread = MapRadius + (I < 8 ? 6000.f : 42000.f);
		FVector L = Clouds[I]->GetComponentLocation() + CloudVel[I] * DeltaSeconds;
		if (L.X > MapCenter.X + Spread) { L.X -= 2.f * Spread; }
		if (L.Y > MapCenter.Y + Spread) { L.Y -= 2.f * Spread; }
		Clouds[I]->SetWorldLocation(L);
	}
	Apply(Hour);
}

void ACMDayNight::Apply(float Hour)
{
	const float Night = GetNight(this);
	// The sun rises in the east at 6, is highest at noon and sets in the west at 18. Unreal's
	// directional light points the way light travels, so its pitch is the negative elevation.
	const float DayT = (Hour - 5.5f) / 14.f;                 // 0 sunrise (5:30) .. 1 sunset (19:30)
	const float SunEl = 62.f * FMath::Sin(PI * DayT);         // below zero at night
	const float SunAz = -100.f + 160.f * DayT;                // sweeps south of overhead
	const float Twilight = 1.f - DaySmooth(0.f, 18.f, FMath::Abs(SunEl)); // 1 near the horizon
	if (Sun)
	{
		// Keep the sun light a touch above the horizon while it shines so shadows stay sane.
		Sun->SetWorldRotation(FRotator(-FMath::Max(SunEl, 4.f), SunAz, 0.f));
		const float Up = DaySmooth(-4.f, 8.f, SunEl);
		Sun->SetIntensity(7.f * Up);
		const FLinearColor Noon(1.f, 0.93f, 0.82f), Low(1.f, 0.55f, 0.28f);
		Sun->SetLightColor(FMath::Lerp(Noon, Low, Twilight));
		Sun->SetVisibility(Up > 0.001f);
	}
	// The moon runs opposite the sun.
	// The moon hangs low over the north, where the close view looks, drifting west to east.
	const float MoonT = FMath::Fmod(Hour + 5.f, 24.f) / 10.f; // 0 moonrise (19:00) .. 1 moonset (5:00)
	const float MoonEl = (MoonT <= 1.f ? 1.f : -1.f) * (5.f + 6.f * FMath::Sin(PI * FMath::Clamp(MoonT, 0.f, 1.f)));
	const float MoonYaw = -140.f + 100.f * FMath::Clamp(MoonT, 0.f, 1.f); // direction toward the moon
	if (Moon)
	{
		// Moonlight comes from higher than the disc so the town keeps readable shadows.
		Moon->SetWorldRotation(FRotator(-40.f, MoonYaw + 180.f + 20.f, 0.f));
		Moon->SetIntensity(1.5f * Night);
		Moon->SetVisibility(Night > 0.001f);
	}
	const FVector MoonDir = FRotator(MoonEl, MoonYaw, 0.f).Vector();
	MoonDisc->SetRelativeLocation(MoonDir * 52000.f);
	MoonDisc->SetRelativeRotation(FRotator(0.f, MoonYaw + 90.f, 0.f));
	MoonDisc->SetVisibility(Night > 0.02f && MoonEl > -2.f);
	if (MoonMID) { MoonMID->SetScalarParameterValue(TEXT("Flash"), 1.6f * Night); }
	Stars->SetVisibility(Night > 0.05f);
	if (StarMID) { StarMID->SetScalarParameterValue(TEXT("Flash"), 3.f * DaySmooth(0.3f, 1.f, Night)); }

	if (Fog)
	{
		const FLinearColor DayFog(0.16f, 0.4f, 0.66f), DuskFog(0.75f, 0.42f, 0.3f), NightFog(0.03f, 0.05f, 0.12f); // close to the sky at the horizon
		FLinearColor C = FMath::Lerp(DayFog, DuskFog, Twilight * (1.f - Night));
		C = FMath::Lerp(C, NightFog, Night);
		Fog->SetFogInscatteringColor(C);
	}
	if (SkyLight)
	{
		SkyLight->SetIntensity(FMath::Lerp(1.2f, 0.9f, Night));
		SkyLight->SetLightColor(FMath::Lerp(FLinearColor::White, FLinearColor(0.5f, 0.6f, 1.f), Night));
	}
	if (Post)
	{
		// Brighten the exposure at night so it stays readable: blue, not black.
		Post->Settings.AutoExposureBias = BaseExposure + 0.7f * Night;
		Post->Settings.bOverride_WhiteTemp = true;
		Post->Settings.WhiteTemp = FMath::Lerp(6100.f, 4200.f, Night); // a cool, blue night
		Post->Settings.bOverride_ColorSaturation = true;
		const float Sat = FMath::Lerp(1.f, 0.72f, Night);
		Post->Settings.ColorSaturation = FVector4(Sat, Sat, Sat, 1.f);
	}
}

// =============================================================================================
// House doors
// =============================================================================================

ACMHouseDoor::ACMHouseDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Root);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Blocker = CreateDefaultSubobject<UBoxComponent>(TEXT("Blocker"));
	Blocker->SetupAttachment(Root);
	Blocker->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
}

void ACMHouseDoor::BeginPlay()
{
	Super::BeginPlay();
	// The door is built along local Y (the wall) with its face toward local +X (outside).
	const float VS = 6.25f;
	const int32 W = FMath::RoundToInt(Width / VS), H = FMath::RoundToInt(Height / VS);
	FCMVoxelGrid G(3, W, H);
	for (int32 Z = 0; Z < H; ++Z)
		for (int32 Y = 0; Y < W; ++Y)
		{
			const bool bEdge = Y == 0 || Y == W - 1 || Z == H - 1;
			const bool bBand = Z == 4 || Z == H - 6;
			uint8 C = (Y / 3) % 2 ? CMPal::Wood0 : CMPal::Wood1;
			if (bEdge || bBand || Y % 3 == 2) { C = CMPal::WoodDark; }
			G.Set(1, Y, Z, C);
			if (bBand) { G.Set(2, Y, Z, CMPal::SteelShade); }
		}
	// Handle and lock.
	G.Set(2, W - 4, H / 2, CMPal::Gold); G.Set(2, W - 4, H / 2 - 1, CMPal::Gold);
	if (bShop)
	{
		// A red "Closed" board hanging on the door.
		const int32 BW = FMath::Min(W - 4, 12), BY0 = (W - BW) / 2, BZ0 = H * 3 / 5;
		for (int32 Z = BZ0; Z < BZ0 + 6; ++Z)
			for (int32 Y = BY0; Y < BY0 + BW; ++Y)
			{
				const bool bRim = Z == BZ0 || Z == BZ0 + 5 || Y == BY0 || Y == BY0 + BW - 1;
				G.Set(2, Y, Z, bRim ? CMPal::WoodDark : ((Z == BZ0 + 2 || Z == BZ0 + 3) && Y % 2 == 0 && Y > BY0 + 1 && Y < BY0 + BW - 2 ? CMPal::CloudWhite : CMPal::ClothRed));
			}
	}
	CMVoxelMesher::BuildSection(Mesh, 0, G, VS, FVector(-1.5f, -W * 0.5f, 0) * VS, false, DayVoxelMat());
	Blocker->SetBoxExtent(FVector(14.f, Width * 0.5f, Height * 0.5f));
	Blocker->SetRelativeLocation(FVector(0, 0, Height * 0.5f));
	Mesh->SetVisibility(false);
}

void ACMHouseDoor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float H = ACMDayNight::GetHour(this);
	// Shops lock at 10 PM; homes a little earlier, when their owners turn in. All open at 6 AM.
	const bool bWantShut = bShop ? !ACMDayNight::AreShopsOpen(this) : (H >= 21.f || H < ACMDayNight::ShopsOpen);
	bool bHeroInside = false;
	if (const APawn* P = GetWorld()->GetFirstPlayerController() ? GetWorld()->GetFirstPlayerController()->GetPawn() : nullptr)
	{
		const FVector L = P->GetActorLocation();
		bHeroInside = Inside.IsInside(FVector2D(L.X, L.Y));
	}
	const bool bShutNow = bWantShut && !bHeroInside;
	if (bShutNow != bShut)
	{
		bShut = bShutNow;
		Blocker->SetCollisionProfileName(bShut ? UCollisionProfile::BlockAll_ProfileName : UCollisionProfile::NoCollision_ProfileName);
		if (bShut) { Mesh->SetVisibility(true); }
	}
	// Swing shut or open over a moment.
	Swing = FMath::FInterpConstantTo(Swing, bShut ? 1.f : 0.f, DeltaSeconds, 2.f);
	Mesh->SetRelativeRotation(FRotator(0, (1.f - Swing) * 80.f, 0));
	if (!bShut && Swing <= 0.f) { Mesh->SetVisibility(false); }
}

FText ACMHouseDoor::GetInteractVerb() const
{
	if (bShop) { return NSLOCTEXT("CM", "DoorShopClosed", "Closed - opens at 6 AM"); }
	return NSLOCTEXT("CM", "DoorLocked", "Locked - they're asleep");
}

void ACMHouseDoor::Interact(ACMHero* Hero)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextShake) return;
	NextShake = Now + 0.6f;
	CMSfx::Play(this, TEXT("Locked"), 0.7f, 1.f, 0.05f);
	if (Hero) { Hero->OnDoorLocked(); }
}

void ACMDayNight::SetCloudsHidden(bool bHide)
{
	for (UProceduralMeshComponent* C : Clouds) { if (C) { C->SetVisibility(!bHide); C->SetCastShadow(!bHide); } }
}
