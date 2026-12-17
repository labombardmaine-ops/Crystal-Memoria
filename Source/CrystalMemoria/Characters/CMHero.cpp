#include "Characters/CMHero.h"
#include "Characters/CMSkelBody.h"
#include "Game/CMSfx.h"
#include "Game/CMMenu.h"
#include "World/CMDayNight.h"
#include "Game/CMPlayerController.h"
#include "Characters/CMEnemy.h"
#include "Combat/CMSlashWave.h"
#include "Combat/CMProjectile.h"
#include "CrystalMemoria.h"
#include "Effects/CMVoxelFX.h"
#include "Game/CMGameMode.h"
#include "Game/CMGameInstance.h"
#include "Characters/CMNPC.h"
#include "World/CMMemoryCrystal.h"
#include "World/CMChest.h"
#include "World/CMArea.h"
#include "World/CMProps.h"
#include "World/CMInteractable.h"
#include "Characters/CMSlime.h"
#include "EngineUtils.h"
#include "Voxel/CMVoxelMesher.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Components/CapsuleComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Game/CMItems.h"
#include "Game/CMAnimStage.h"
#include "Characters/CMPuppy.h"
#include "World/CMTunnel.h"
#include "World/CMShardCluster.h"
#include "World/CMDayNight.h"
#include "Components/PointLightComponent.h"
#include "ProceduralMeshComponent.h"
#include "Voxel/CMVoxelMesher.h"
#include "Game/CMPlayerController.h"

ACMHero::ACMHero()
{
	MaxHealth = 40.f;
	HitInvulnerability = 0.9f;
	SetDefaultBinds();
	BodyVoxelSize = 6.f;
	bOwnDeathAnim = true;

	GetCapsuleComponent()->InitCapsuleSize(32.f * HeroScale, 111.f * HeroScale);
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SwooshFinder(TEXT("/Game/Voxel/M_Swoosh.M_Swoosh"));
	if (SwooshFinder.Succeeded()) { SwooshBase = SwooshFinder.Object; }
	// Deep-water blockers keep enemies out of rivers and the sea (object type Vehicle); the hero
	// can wade in, and drowns.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);

	CameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));
	CameraArm->SetupAttachment(GetCapsuleComponent());
	CameraArm->SetUsingAbsoluteRotation(true);
	CameraArm->bDoCollisionTest = false;
	CameraArm->bEnableCameraLag = true;
	CameraArm->CameraLagSpeed = 7.f;
	CameraArm->bInheritPitch = CameraArm->bInheritYaw = CameraArm->bInheritRoll = false;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraArm, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = WalkSpeed;
	Move->MaxAcceleration = 6000.f;
	Move->BrakingDecelerationWalking = 6000.f;
	// Jump: about 80 cm apex, so 50 cm steps and 75 cm fences can be hopped but 1 m ledges cannot.
	Move->JumpZVelocity = 400.f;
	Move->AirControl = 0.45f;
	Move->BrakingDecelerationFalling = 600.f;
	JumpMaxHoldTime = 0.f;

	AutoPossessPlayer = EAutoReceiveInput::Player0;
}

void ACMHero::BeginPlay()
{
	BodyYaw = 90.f; // face screen-down (toward the camera) at start
	Super::BeginPlay();
	ApplyHeroScale(HeroScale);
	MP = MaxMP;
	if (BodyMaterial) { BodyMaterial->SetScalarParameterValue(TEXT("BodyBrightness"), BodyBrightness); }
	if (const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>())
	{
		if (GI->HeroState.bValid) { LoadState(GI->HeroState); }
	}
	if (Inventory.Num() == 0)
	{
		// New journey: starting gear.
		for (int32 I = 0; I < 3; ++I)
		{
			Equipped[I] = CMItems::StartingItem((ECMEquipSlot)I);
			if (!Equipped[I].IsNone()) { Inventory.Add(Equipped[I]); }
		}
	}
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	if (bPreviewModel)
	{
		SetActorTickEnabled(false);
		SetActorEnableCollision(false);
		GetCharacterMovement()->DisableMovement();
		GetCharacterMovement()->SetComponentTickEnabled(false);
		RefreshEquipmentLook();
		return;
	}

	// v0.8.0: -CMStage opens the Hero Animation Stage (development builds only).
	if (ACMAnimStage::Requested() && !ACMAnimStage::Get(GetWorld()))
	{
		GetWorld()->SpawnActor<ACMAnimStage>(FVector(-400000.f, 400000.f, 20000.f), FRotator::ZeroRotator);
	}
	// v0.8.0: the hero's puppy comes along wherever he appears (new game, area change, loaded file).
	ACMPuppy::SpawnFor(this);

#if !UE_BUILD_SHIPPING
	TripTestStep();
#endif

	CameraArm->SetRelativeRotation(FRotator(CameraPitch, CameraYaw, 0));
	CameraArm->TargetArmLength = CameraDistance;
	CameraArm->SetRelativeLocation(FVector(0, 0, 40));
	Camera->SetFieldOfView(CameraFOV);
	FPostProcessSettings& PP = Camera->PostProcessSettings;
	PP.bOverride_DepthOfFieldFocalDistance = true;
	PP.DepthOfFieldFocalDistance = CameraDistance;
	PP.bOverride_DepthOfFieldFstop = true;
	PP.DepthOfFieldFstop = TiltShiftFstop;
	PP.bOverride_DepthOfFieldSensorWidth = true;
	PP.DepthOfFieldSensorWidth = TiltShiftSensorWidth;
	PP.bOverride_VignetteIntensity = true;
	PP.VignetteIntensity = 0.35f;
	PP.bOverride_ColorSaturation = true;
	PP.ColorSaturation = FVector4(1.12f, 1.12f, 1.12f, 1.f);
	// v0.7: the hero's silhouette shows through houses, cliffs and trees that hide him.
	if (UMaterialInterface* Outline = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_HeroOutline.M_HeroOutline")))
	{
		// (A dynamic copy: behind a big creature the silhouette turns gold, to stand out from its
		// blue crystals.)
		UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Outline, this);
		OutlineMaterial = MID ? static_cast<UObject*>(MID) : static_cast<UObject*>(Outline);
		PP.WeightedBlendables.Array.Add(FWeightedBlendable(0.f, OutlineMaterial));
	}
	ApplyHeroOutline();
	// Water reflects the world: Lumen reflections on the front translucent layer (just the water
	// surface uses it), mirror-sharp thanks to the low water roughness.
	PP.bOverride_LumenFrontLayerTranslucencyReflections = true;
	PP.LumenFrontLayerTranslucencyReflections = true;
	PP.bOverride_LumenMaxReflectionBounces = true;
	PP.LumenMaxReflectionBounces = 1;
	ApplyDepthOfField();
	RefreshEquipmentLook();
}

void ACMHero::ApplyHeroOutline()
{
	const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	HiddenBy.Remove(nullptr);
	bOutlineOn = (GI && GI->bHeroOutline) || HiddenBy.Num() > 0;
	if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(OutlineMaterial))
	{
		// Behind a big creature: a bold gold figure with a bright rim (Amount past 1 makes the fill
		// nearly opaque and the rim brighter), to stand out from its blue crystals.
		const bool bBig = HiddenBy.Num() > 0;
		MID->SetVectorParameterValue(TEXT("Tint"), bBig ? FLinearColor(1.f, 0.66f, 0.12f) : FLinearColor(0.45f, 0.85f, 1.f));
		MID->SetScalarParameterValue(TEXT("Amount"), bBig ? 1.35f : 1.f);
	}
	for (FWeightedBlendable& B : Camera->PostProcessSettings.WeightedBlendables.Array)
	{
		if (B.Object == OutlineMaterial) { B.Weight = bOutlineOn ? 1.f : 0.f; }
	}
	MarkOutlineParts();
}

void ACMHero::SetHiddenByBig(const UObject* By, bool bNowHidden)
{
	const int32 Before = HiddenBy.Num();
	if (bNowHidden) { HiddenBy.Add(By); } else { HiddenBy.Remove(By); }
	if (HiddenBy.Num() != Before) { ApplyHeroOutline(); }
}

void ACMHero::ApplyDepthOfField()
{
	const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	const bool bOn = !GI || GI->bDepthOfField;
	// A focal distance of 0 turns depth of field off.
	Camera->PostProcessSettings.DepthOfFieldFocalDistance = bOn ? CameraArm->TargetArmLength : 0.f;
	// v0.8.0: Options > Graphics > Motion blur (off by default; the project's default amount is 0).
	Camera->PostProcessSettings.bOverride_MotionBlurAmount = true;
	Camera->PostProcessSettings.MotionBlurAmount = GI && GI->bMotionBlur ? 0.5f : 0.f;
}

// ---------------------------------------------------------------------------------------------
// Equipment
// ---------------------------------------------------------------------------------------------

FName ACMHero::GetEquipped(ECMEquipSlot Slot) const
{
	const int32 I = (int32)Slot;
	return I >= 0 && I < 3 ? Equipped[I] : NAME_None;
}

bool ACMHero::Equip(FName ItemId)
{
	const FCMItemDef* Def = CMItems::Find(ItemId);
	if (!Def || !Inventory.Contains(ItemId)) return false;
	Equipped[(int32)Def->Slot] = ItemId;
	RefreshEquipmentLook();
	return true;
}

bool ACMHero::AddItem(FName ItemId, bool bEquip)
{
	const FCMItemDef* Def = CMItems::Find(ItemId);
	if (!Def || Inventory.Contains(ItemId)) return false;
	Inventory.Add(ItemId);
	if (bEquip) { Equip(ItemId); }
	return true;
}

void ACMHero::CMSpawn(FName Type, float Distance)
{
	if (Type == TEXT("Residue"))
	{
		const FTransform T(FRotator::ZeroRotator, FeetLocation() + FacingVector() * Distance + FVector(0, 0, 1.5f));
		if (ACMSlimeResidue* R = GetWorld()->SpawnActorDeferred<ACMSlimeResidue>(ACMSlimeResidue::StaticClass(), T)) { R->Life = 30.f; R->FinishSpawning(T); }
		return;
	}
	for (TActorIterator<ACMArea> It(GetWorld()); It; ++It)
	{
		if (const TSubclassOf<ACMEnemy>* Cls = It->EnemyClasses.Find(Type))
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
			const FVector Loc = GetActorLocation() + FacingVector() * Distance + FVector(0, 0, 40.f);
			if (ACMEnemy* E = GetWorld()->SpawnActor<ACMEnemy>(*Cls, Loc, FRotator(0, BodyYaw + 180.f, 0), P)) { E->HomeLocation = Loc; }
		}
		return;
	}
}

void ACMHero::CMHoldAttack(float Seconds)
{
	OnAttackPressed(FInputActionValue(true));
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this]() { OnAttackReleased(FInputActionValue(true)); }), FMath::Max(0.05f, Seconds), false);
}

void ACMHero::CMGiveItem(FName ItemId)
{
	AddItem(ItemId, true);
	Equip(ItemId);
}

FName ACMHero::StepSound() const
{
	// Footsteps by what is underfoot: wood indoors and on bridges and docks, stone on the plaza,
	// dirt on paths and sand, grass elsewhere.
	for (TActorIterator<ACMArea> It(GetWorld()); It; ++It)
	{
		const FVector Feet = FeetLocation();
		if (It->HouseAt(Feet) >= 0) return TEXT("StepWood");
		const FIntPoint T = It->WorldToTile(Feet);
		switch (It->GetMap().TerrainAt(T.X, T.Y))
		{
		case 'w': case 'W': return TEXT("StepWater");
		case 'B': case 'Z':
			// v0.8: the stone arch bridge and the stone stairs ring like the plaza.
			return It->GetMap().FindPropAt(TEXT("ArchBridge"), T) || It->GetMap().FindPropAt(TEXT("Stairs"), T) ? TEXT("StepStone") : TEXT("StepWood");
		case 'K': return TEXT("StepWood");
		case 'P': case 'Y': case 'C': case 'Q': case 'M': return TEXT("StepStone");
		case 'D': case 'U': case 'S': case 'X': case 'N': case 'V': return TEXT("StepDirt");
		default: return TEXT("StepGrass");
		}
	}
	return TEXT("StepGrass");
}

float ACMHero::GetAttackPower() const
{
	const FCMItemDef* W = CMItems::Find(Equipped[(int32)ECMEquipSlot::Weapon]);
	return Attack + (W ? W->Attack : 0);
}

int32 ACMHero::GetDefense() const
{
	int32 D = FMath::Max(0, DefenseBonus);
	for (int32 I = 0; I < 3; ++I)
	{
		if (const FCMItemDef* Def = CMItems::Find(Equipped[I])) { D += Def->Defense; }
	}
	return D;
}

float ACMHero::ModifyDamage(const FCMHit& Hit, float Damage) const
{
	return Damage * 12.f / (12.f + GetDefense());
}

void ACMHero::MarkOutlineParts()
{
	TArray<UPrimitiveComponent*> Prims;
	GetComponents<UPrimitiveComponent>(Prims);
	for (UPrimitiveComponent* P : Prims)
	{
		if (!P || P == GetCapsuleComponent()) continue;
		if (P->GetCollisionEnabled() != ECollisionEnabled::NoCollision && !P->IsA<USkeletalMeshComponent>() && !P->IsA<UProceduralMeshComponent>()) continue;
		P->SetRenderCustomDepth(bOutlineOn);
	}
}

void ACMHero::RefreshEquipmentLook()
{
	if (GetWorld() && !bPreviewModel) { GetWorldTimerManager().SetTimerForNextTick(this, &ACMHero::MarkOutlineParts); }
	if (bPreviewModel)
	{
		// Wear whatever the player wears.
		if (const ACMHero* Player = Cast<ACMHero>(UGameplayStatics::GetPlayerPawn(this, 0)))
		{
			for (int32 I = 0; I < 3; ++I) { Equipped[I] = Player->Equipped[I]; }
		}
	}
	const FCMItemDef* W = CMItems::Find(Equipped[(int32)ECMEquipSlot::Weapon]);
	const FCMItemDef* Sh = CMItems::Find(Equipped[(int32)ECMEquipSlot::Shield]);
	if (DefaultSwingReach < 0.f) { DefaultSwingReach = SwingReach; DefaultSwingDuration = SwingDuration; }
	SwingReach = DefaultSwingReach * (W ? W->ReachScale : 1.f);
	SwingDuration = DefaultSwingDuration * (W ? W->SwingTimeScale : 1.f);
	if (W != BuiltWeapon || !bGearBuilt)
	{
		RebuildPart(Sword, MakeWeaponGrid(W), SwordMaterial);
		RebuildPart(Scabbard, MakeScabbardGrid(W ? W->BladeLength : 15), nullptr);
		BuiltWeapon = W;
	}
	const FCMItemDef* Ar = CMItems::Find(Equipped[(int32)ECMEquipSlot::Armor]);
	const int32 ArmorLook = Ar ? Ar->Look : 0;
	if (ArmorLook != BuiltArmorLook || !bGearBuilt)
	{
		RebuildPart(Torso, MakeTorsoGrid(ArmorLook), nullptr);
		BuiltArmorLook = ArmorLook;
		// The skinned body has a variant per armor look.
		if (SkelBody)
		{
			SkelBody->SwapMesh(ArmorLook == 1
				? TEXT("/Game/Characters/Hero/SK_Hero_Leather/SkeletalMeshes/SK_Hero_Leather.SK_Hero_Leather")
				: TEXT("/Game/Characters/Hero/SK_Hero/SkeletalMeshes/SK_Hero.SK_Hero"));
		}
	}
	if (Sh && (Sh->Look != BuiltShieldLook || !bGearBuilt))
	{
		RebuildPart(ShieldPart, MakeShieldGrid(Sh->Look), nullptr);
		BuiltShieldLook = Sh->Look;
	}
	bGearBuilt = true;
	if (ShieldPart) { ShieldPart->SetVisibility(Sh != nullptr); }
}

// ---------------------------------------------------------------------------------------------
// Gear meshes
// ---------------------------------------------------------------------------------------------

// Gear is built at half the body voxel size (3 cm) and the part scaled by GearScale, so swords
// and shields show the same fine detail as the skinned hero.
static constexpr float GearScale = 0.5f;
// Where the sheathed sword and scabbard sit on the torso (body voxels) and how they lie: the
// grip rises beside the head over the LEFT shoulder, the blade runs down the back to the right
// hip, lying flat against it (thickness along the body's X).
static const FVector SheathOffset(-5.0f, -7.67f, 18.33f);
static const FRotator SheathRot(-52.7f, 91.6f, 90.f);
// The grip sits in the new, wider-set fist.
// v0.7.5: relative to the right wrist (HandR); the grip sits in Hero Test 3's fist.
static const FVector SwordHandOffset(0.7f, 0.f, -1.5f);
// The shield strapped to the outside of the left forearm (body voxels from the elbow).
static const FVector ShieldArmOffset(0.4f, -3.4f, -2.2f);

namespace
{
	uint8 GearCol(uint8 R, uint8 G, uint8 B) { return CMPal::AddColor(FColor(R, G, B)); }
}

FCMVoxelGrid ACMHero::MakeWeaponGrid(const FCMItemDef* Def)
{
	using namespace CMPal;
	// Fine grid, the blade along +X: pommel (2), grip, guard (2), blade, point. Y is the blade's
	// width (centred on 7), Z its thickness (centred on 2). The pivot sits in the grip.
	const int32 Blade = 2 * (Def ? Def->BladeLength : 15);
	const bool bCrystal = Def ? Def->bCrystalFuller : true;
	const bool bDagger = Blade < 20;
	const int32 Grip = bDagger ? 6 : 8;
	const int32 G0 = 2, G1 = G0 + Grip - 1;          // grip
	const int32 Q0 = G1 + 1, Q1 = Q0 + 1;             // guard
	const int32 B0 = Q1 + 1, B1 = B0 + Blade - 1;      // blade
	FCMVoxelGrid S(B1 + 3, 14, 4);
	const uint8 Light = GearCol(226, 232, 238);
	if (bCrystal)
	{
		// Crystal Blade: a faceted crystal blade, a gold square guard set with a crystal and
		// crystal prongs, a teal-wrapped grip and a gold pommel.
		const uint8 Teal = GearCol(84, 186, 190), TealDark = GearCol(52, 132, 146);
		S.Box(0, 5, 0, 1, 8, 3, CMPal::Gold); S.Box(0, 6, 1, 0, 7, 2, Crystal);
		for (int32 X = G0; X <= G1; ++X) { S.Box(X, 6, 1, X, 7, 2, (X % 2) ? Teal : TealDark); }
		S.Box(Q0 - 1, 4, 0, Q1 + 1, 9, 3, CMPal::Gold);
		S.Box(Q0 - 1, 4, 0, Q0 - 1, 9, 0, CMPal::GoldDark); S.Box(Q0 - 1, 4, 3, Q1 + 1, 4, 3, CMPal::GoldDark);
		S.Box(Q0, 6, 0, Q1, 7, 0, Crystal); S.Box(Q0, 6, 3, Q1, 7, 3, CrystalGlow);
		for (int32 K = 0; K < 4; ++K)
		{
			// The prongs sweep up towards the blade.
			S.Box(Q0 + K / 2, 3 - K, 1, Q0 + K / 2 + 1, 3 - K, 2, K < 2 ? Crystal : CrystalGlow);
			S.Box(Q0 + K / 2, 10 + K, 1, Q0 + K / 2 + 1, 10 + K, 2, K < 2 ? Crystal : CrystalGlow);
		}
		for (int32 X = B0; X <= B1 + 2; ++X)
		{
			const int32 Left = B1 + 2 - X;                // voxels left to the point
			const int32 Half = FMath::Min(3, 1 + Left / 2);
			for (int32 Y = 7 - Half; Y < 7 + Half; ++Y)
				for (int32 Z = 1; Z <= 2; ++Z)
				{
					const int32 F = (X + (Y < 7 ? 7 - Y : Y - 6) * 2) % 7; // diagonal facets
					uint8 C = F < 2 ? CrystalGlow : (F < 5 ? Crystal : Mithril);
					if (Y == 6 || Y == 7) { C = Z == 2 ? CrystalGlow : Crystal; } // the ridge
					S.Set(X, Y, Z, C);
				}
		}
		return S;
	}
	if (bDagger)
	{
		// Dagger: a plain steel blade, a silver crossguard with knobbed ends, a brown wrapped grip
		// and a bronze pommel.
		S.Box(0, 5, 0, 1, 8, 3, Bronze); S.Box(0, 5, 0, 0, 8, 3, GearCol(160, 100, 52));
		for (int32 X = G0; X <= G1; ++X) { S.Box(X, 6, 1, X, 7, 2, (X % 2) ? Leather : LeatherDark); }
		S.Box(Q0, 3, 1, Q1, 10, 2, Steel);
		S.Box(Q0, 2, 0, Q1 + 1, 3, 3, Steel); S.Box(Q0, 10, 0, Q1 + 1, 11, 3, Steel);
		S.Box(Q0, 2, 0, Q0, 11, 0, SteelShade);
		S.Box(Q0 - 1, 5, 0, Q1 + 1, 8, 3, Steel); S.Box(Q0 - 1, 5, 0, Q0 - 1, 8, 3, SteelShade);
	}
	else
	{
		// Short Sword: a steel blade with a fuller, a broad bronze T-guard with block ends, a
		// ribbed dark grip and a heavy bronze pommel.
		const uint8 Tan = GearCol(196, 142, 88), TanDark = GearCol(150, 102, 58);
		S.Box(0, 5, 0, 1, 8, 3, Tan); S.Box(0, 5, 0, 0, 8, 3, TanDark);
		for (int32 X = G0; X <= G1; ++X) { S.Box(X, 6, 1, X, 7, 2, (X % 2) ? ClothBrown : WoodDark); }
		S.Box(Q0, 0, 1, Q1, 13, 2, Tan);
		S.Box(Q0, 0, 0, Q1 + 1, 1, 3, Tan); S.Box(Q0, 12, 0, Q1 + 1, 13, 3, Tan);
		S.Box(Q0, 0, 0, Q0, 13, 0, TanDark); S.Box(Q0, 0, 1, Q1, 0, 2, TanDark);
	}
	// Steel blade: a bright edge on one side, a shaded edge on the other, tapering to a point.
	for (int32 X = B0; X <= B1 + 2; ++X)
	{
		const int32 Left = B1 + 2 - X;
		const int32 Half = FMath::Min(2, 1 + Left / 2);
		for (int32 Y = 7 - Half; Y < 7 + Half; ++Y)
		{
			uint8 C = Steel;
			if (Y == 7 - Half) { C = Light; }
			else if (Y == 6 + Half) { C = SteelShade; }
			else if (!bDagger && X >= B0 + 2 && X <= B1 - 4) { C = SteelShade; } // fuller
			S.Set(X, Y, 1, C); S.Set(X, Y, 2, C == Light ? Light : (C == SteelShade && Y != 6 + Half ? SteelShade : Steel));
		}
	}
	return S;
}

FCMVoxelGrid ACMHero::MakeTorsoGrid(int32 ArmorLook)
{
	using namespace CMPal;
	// Torso: rose tunic with lavender trim, leather bandolier across the chest, belt with a
	// silver buckle and a pouch, a lavender yoke across the shoulders.
	FCMVoxelGrid Body(6, 9, 12);
	Body.Box(0, 0, 0, 5, 8, 11, HeroPink);
	Body.Box(0, 0, 0, 5, 8, 0, HeroTrim);           // hem
	Body.Box(0, 0, 4, 0, 8, 9, HeroPinkShade);      // back shading
	Body.Box(0, 0, 3, 5, 8, 3, Leather);            // belt
	Body.Set(5, 4, 3, Steel);                       // buckle
	Body.Box(4, 6, 2, 5, 7, 3, LeatherDark);        // pouch
	for (int32 Z = 5; Z <= 11; ++Z)                 // bandolier, left shoulder to right hip
	{
		const int32 Y = 1 + (11 - Z);
		Body.Set(5, Y, Z, Leather);
		Body.Set(0, 8 - Y, Z, LeatherDark);
	}
	Body.Set(5, 4, 8, CMPal::Gold);
	Body.Box(5, 3, 11, 5, 5, 11, HeroTrim);         // collar
	Body.Set(5, 4, 11, Skin); Body.Set(4, 4, 11, Skin);
	Body.Box(0, 1, 11, 3, 7, 11, HeroTrim);         // shoulder yoke
	Body.Box(0, 2, 6, 0, 6, 9, HeroPink);           // back panel
	Body.Box(0, 4, 4, 0, 4, 10, HeroPinkShade);     // back seam
	if (ArmorLook == 1)
	{
		// Leather armor: a boiled-leather vest over the tunic with laced front, stitched panels
		// and shoulder guards; the tunic's hem and sleeves still show.
		Body.Box(0, 0, 4, 5, 8, 11, Leather);
		Body.Box(0, 0, 4, 0, 8, 10, LeatherDark);
		for (int32 Z = 5; Z <= 10; Z += 2) { Body.Set(5, 3, Z, LeatherDark); Body.Set(5, 5, Z, LeatherDark); Body.Set(5, 4, Z + 1, Wood1); }
		Body.Box(5, 4, 4, 5, 4, 10, LeatherDark);   // lacing seam
		Body.Box(0, 0, 11, 5, 1, 11, LeatherDark); Body.Box(0, 7, 11, 5, 8, 11, LeatherDark); // shoulder guards
		Body.Box(0, 0, 3, 5, 8, 3, LeatherDark);    // wide belt
		Body.Set(5, 4, 3, CMPal::Gold);
		Body.Box(5, 3, 11, 5, 5, 11, HeroTrim);
		Body.Set(5, 4, 11, Skin); Body.Set(4, 4, 11, Skin);
	}
	return Body;
}

FCMVoxelGrid ACMHero::MakeScabbardGrid(int32 BladeLength)
{
	using namespace CMPal;
	// Fine grid: brown leather with darker edges, gold at the mouth and the chape, and two strap
	// bands, sized to the blade.
	const int32 L = FMath::Max(16, 2 * BladeLength + 4);
	FCMVoxelGrid Sc(L, 8, 5);
	for (int32 X = 0; X < L; ++X)
	{
		const int32 Taper = X > L - 4 ? 1 : 0;      // narrows a little at the tip
		Sc.Box(X, 1 + Taper, 0, X, 6 - Taper, 4, Leather);
		Sc.Box(X, 1 + Taper, 0, X, 1 + Taper, 4, LeatherDark);
		Sc.Box(X, 1 + Taper, 4, X, 6 - Taper, 4, (X % 3) ? Leather : GearCol(146, 98, 60));
	}
	Sc.Box(0, 0, 0, 2, 7, 4, CMPal::Gold); Sc.Box(0, 0, 0, 2, 0, 4, CMPal::GoldDark); Sc.Box(0, 2, 1, 0, 5, 3, LeatherDark); // mouth
	Sc.Box(L - 3, 1, 0, L - 1, 6, 4, CMPal::Gold); Sc.Box(L - 1, 2, 1, L - 1, 5, 3, CMPal::GoldDark);                     // chape
	for (const int32 X : { L / 3, (2 * L) / 3 }) { Sc.Box(X, 0, 0, X + 1, 7, 4, LeatherDark); }             // strap bands
	return Sc;
}

FCMVoxelGrid ACMHero::MakeShieldGrid(int32 Look)
{
	using namespace CMPal;
	// Fine grid 18 x 4 x 18: X across, Y from the back (0) to the face (3), Z up.
	FCMVoxelGrid Sh(18, 4, 18);
	if (Look == 1)
	{
		// Steel Shield: a polished heater with a raised rim, a raised inner crest round a crystal
		// shard emblem, a bright diagonal sheen and rivets.
		const uint8 Light = GearCol(226, 232, 238);
		auto HalfW = [](float Z) { return Z >= 9.f ? 8.6f : 1.2f + Z * 0.82f; };
		for (int32 Z = 0; Z < 18; ++Z)
			for (int32 X = 0; X < 18; ++X)
			{
				const float DX = FMath::Abs(X - 8.5f);
				const float W = HalfW(Z + 0.5f);
				if (DX > W) continue;
				const bool bRim = DX > W - 1.4f || Z == 17;
				// The inner crest: the same outline at 55 %, centred a little high.
				const float CZ = (Z + 0.5f - 5.f) / 0.55f;
				const bool bInner = CZ >= 0.f && CZ < 18.f && FMath::Abs(DX / 0.55f) > HalfW(CZ) - 2.2f && FMath::Abs(DX / 0.55f) <= HalfW(CZ);
				const int32 Diag = X + Z;
				uint8 C = Steel;
				if (Diag >= 17 && Diag <= 19) C = Light;
				else if (Diag < 9) C = SteelShade;
				Sh.Box(X, 0, Z, X, 1, Z, SteelShade);
				Sh.Set(X, 2, Z, C);
				if (bRim) { Sh.Set(X, 2, Z, SteelShade); Sh.Set(X, 3, Z, X < 9 ? Steel : Light); }
				else if (bInner) { Sh.Set(X, 3, Z, Steel); }
			}
		// The crystal shard emblem.
		for (int32 Z = 7; Z <= 13; ++Z)
		{
			const int32 H = Z <= 10 ? (Z - 7) / 2 : (13 - Z) / 2 + 0;
			Sh.Box(8 - H, 3, Z, 9 + H, 3, Z, Z >= 11 ? CrystalGlow : Crystal);
		}
		for (const FIntPoint P : { FIntPoint(2, 16), FIntPoint(15, 16), FIntPoint(2, 11), FIntPoint(15, 11), FIntPoint(8, 2) })
		{
			Sh.Set(P.X, 3, P.Y, Light);
		}
		return Sh;
	}
	if (Look == 2)
	{
		// Driftwood Buckler: small and round, sea-grey wood, a rope rim and a crystal stud.
		for (int32 Z = 2; Z < 16; ++Z)
			for (int32 X = 2; X < 16; ++X)
			{
				const float D = FMath::Sqrt(FMath::Square(X - 8.5f) + FMath::Square(Z - 8.5f));
				if (D > 6.8f) continue;
				Sh.Box(X, 0, Z, X, 1, Z, WoodDark);
				if (D > 5.4f) { Sh.Set(X, 2, Z, Rope); Sh.Set(X, 3, Z, ((X + Z) % 2) ? Rope : Wood1); continue; }
				Sh.Set(X, 2, Z, ((X / 2 + Z / 5) % 3) ? RuinStone1 : Stone2);
			}
		Sh.Box(8, 3, 8, 9, 3, 9, Crystal); Sh.Set(8, 3, 9, CrystalGlow);
		return Sh;
	}
	// Wooden Shield: round, vertical planks inside an iron rim with studs, an iron boss.
	const uint8 IronLight = GearCol(112, 114, 122);
	for (int32 Z = 0; Z < 18; ++Z)
		for (int32 X = 0; X < 18; ++X)
		{
			const float DX = X - 8.5f, DZ = Z - 8.5f;
			const float D = FMath::Sqrt(DX * DX + DZ * DZ);
			if (D > 9.f) continue;
			Sh.Box(X, 0, Z, X, 1, Z, WoodDark);
			if (D > 7.4f)
			{
				// Iron rim with a stud every so often.
				const float A = FMath::Atan2(DZ, DX) * 180.f / PI + 180.f;
				const bool bStud = FMath::Fmod(A + 7.f, 30.f) < 9.f && D > 7.9f && D < 8.8f;
				Sh.Set(X, 2, Z, Iron);
				Sh.Set(X, 3, Z, bStud ? IronLight : Iron);
				continue;
			}
			const int32 Plank = X / 3;
			uint8 C = (Plank % 3 == 0) ? Wood0 : ((Plank % 3 == 1) ? Wood1 : ChestWood);
			if (X % 3 == 0) { C = WoodDark; }      // seams
			Sh.Set(X, 2, Z, C);
			if (D < 3.2f) { Sh.Set(X, 3, Z, D < 1.6f ? IronLight : Iron); } // the boss
		}
	return Sh;
}

void ACMHero::RebuildPart(UProceduralMeshComponent* Part, const FCMVoxelGrid& Grid, UMaterialInterface* Mat)
{
	if (!Part) return;
	const int32 I = Parts.IndexOfByKey(Part);
	const FVector Pivot = PartPivots.IsValidIndex(I) ? PartPivots[I] : FVector::ZeroVector;
	if (PartGrids.IsValidIndex(I)) { PartGrids[I] = Grid; }
	CMVoxelMesher::BuildSection(Part, 0, Grid, BodyVoxelSize, -Pivot * BodyVoxelSize, false, Mat ? Mat : BodyMaterial.Get());
}

// ---------------------------------------------------------------------------------------------
// Body
// ---------------------------------------------------------------------------------------------

void ACMHero::BuildBody()
{
	using namespace CMPal;

	// Proportions: about 3.3 heads tall at 6 cm voxels (legs 14, torso 12, head 11).
	// Legs: purple trousers, brown boots with turned-down cuffs. Pivot at hip (top center).
	// Thigh (hip to knee) and shin (knee to sole, boot included), jointed at the knee.
	FCMVoxelGrid Thigh(4, 4, 7);
	Thigh.Box(0, 0, 0, 3, 3, 6, HeroPants);
	Thigh.Box(0, 0, 0, 0, 3, 6, HeroPantsDark);
	FCMVoxelGrid Shin(4, 4, 7);
	Shin.Box(0, 0, 0, 3, 3, 3, HeroBoot);
	Shin.Box(0, 0, 0, 3, 3, 0, LeatherDark);   // sole
	Shin.Box(3, 0, 0, 3, 3, 1, HeroBootLight); // toe cap
	Shin.Box(0, 0, 4, 3, 3, 4, HeroBootLight); // cuff
	Shin.Box(0, 0, 5, 3, 3, 6, HeroPants);
	Shin.Box(0, 0, 5, 0, 3, 6, HeroPantsDark);
	Shin.Box(3, 0, 6, 3, 3, 6, HeroPantsDark);  // knee
	// v0.7.5: the joints sit where Hero Test 3's are (Tools/gen_hero3_skel.py, BONES), given in cm
	// and turned into body voxels here. The skinned body copies each part's pose onto its bone.
	const float U = 1.f / BodyVoxelSize;
	LegL = AddPart(TEXT("LegL"), Thigh, FVector(2, 2, 7), nullptr, FVector(-1, -18.5f, 76) * U);
	LegR = AddPart(TEXT("LegR"), Thigh, FVector(2, 2, 7), nullptr, FVector(-2, 22.5f, 76) * U);
	ShinL = AddPart(TEXT("ShinL"), Shin, FVector(2, 2, 7), LegL, FVector(-1, -7, -31) * U);
	ShinR = AddPart(TEXT("ShinR"), Shin, FVector(2, 2, 7), LegR, FVector(1, 6, -31) * U);
	FootL = AddJoint(TEXT("FootL"), ShinL, FVector(-2, -4.5f, -30));
	FootR = AddJoint(TEXT("FootR"), ShinR, FVector(-2, 4.5f, -30));

	FCMVoxelGrid Body = MakeTorsoGrid(0);
	TorsoRest = FVector(-1, 2, 78);
	Torso = AddPart(TEXT("Torso"), Body, FVector(3, 4.5f, 0), nullptr, TorsoRest * U);

	// Arms: short rose sleeve with a lavender cuff, bare forearm, leather bracer with gold.
	FCMVoxelGrid Upper(3, 3, 6);
	Upper.Box(0, 0, 3, 2, 2, 5, HeroPink);
	Upper.Box(0, 0, 2, 2, 2, 2, HeroTrim);
	Upper.Box(0, 0, 0, 2, 2, 1, Skin);
	FCMVoxelGrid Fore(3, 3, 6);
	Fore.Box(0, 0, 4, 2, 2, 5, Skin);
	Fore.Box(0, 0, 1, 2, 2, 3, Leather);
	Fore.Box(0, 0, 3, 2, 2, 3, LeatherDark);
	Fore.Set(2, 1, 2, Gold);
	Fore.Box(0, 0, 0, 2, 2, 0, Skin);
	ArmL = AddPart(TEXT("ArmL"), Upper, FVector(1.5f, 1.5f, 6), Torso, FVector(-3, -42, 69) * U);
	ArmR = AddPart(TEXT("ArmR"), Upper, FVector(1.5f, 1.5f, 6), Torso, FVector(-3, 41, 69) * U);
	ForearmL = AddPart(TEXT("ForearmL"), Fore, FVector(1.5f, 1.5f, 6), ArmL, FVector(1, -7, -29) * U);
	ForearmR = AddPart(TEXT("ForearmR"), Fore, FVector(1.5f, 1.5f, 6), ArmR, FVector(2, 7, -29) * U);
	HandL = AddJoint(TEXT("HandL"), ForearmL, FVector(7, -6, -22));
	HandR = AddJoint(TEXT("HandR"), ForearmR, FVector(7, 6, -22));

	// Head: chestnut hair with a full fringe,
	// large violet eyes.
	FCMVoxelGrid H(11, 11, 11);
	H.Box(1, 1, 0, 9, 9, 7, Skin);
	H.Box(1, 1, 0, 9, 9, 0, SkinShade);
	H.Box(9, 2, 2, 9, 3, 4, HeroEye); H.Set(9, 3, 4, EyeWhite); H.Set(9, 2, 2, Eye);
	H.Box(9, 7, 2, 9, 8, 4, HeroEye); H.Set(9, 7, 4, EyeWhite); H.Set(9, 8, 2, Eye);
	H.Box(9, 2, 5, 9, 3, 5, HeroHairDark); H.Box(9, 7, 5, 9, 8, 5, HeroHairDark); // brows
	H.Set(9, 5, 1, SkinShade);                     // mouth
	H.Set(5, 0, 3, Skin); H.Set(5, 10, 3, Skin);   // ears
	H.Box(0, 0, 7, 10, 10, 9, HeroHair);           // crown
	H.Box(1, 1, 10, 9, 9, 10, HeroHair);
	H.Box(3, 3, 10, 7, 7, 10, HeroHairDark);
	H.Box(0, 0, 1, 2, 10, 7, HeroHair);            // back
	H.Box(0, 0, 1, 0, 10, 4, HeroHairDark);
	H.Box(0, 0, 2, 4, 0, 7, HeroHair); H.Box(0, 10, 2, 4, 10, 7, HeroHair); // sides
	H.Box(5, 0, 4, 7, 0, 6, HeroHair); H.Box(5, 10, 4, 7, 10, 6, HeroHair); // sideburns
	for (int32 Y : { 1, 2, 3, 4, 6, 7, 8, 9 }) { H.Set(10, Y, 6, HeroHair); } // fringe
	for (int32 Y : { 1, 3, 4, 7, 8, 9 }) { H.Set(10, Y, 5, HeroHair); }
	H.Set(10, 1, 4, HeroHairDark); H.Set(10, 9, 4, HeroHairDark);
	Head = AddPart(TEXT("Head"), H, FVector(5.5f, 5.5f, 0), Torso, FVector(-1, -0.5f, 84) * U);

	// Weapon, scabbard and shield meshes are rebuilt from the worn gear (RefreshEquipmentLook).
	// Gear grids are fine (3 cm): pivots are in fine voxels and the parts are scaled by GearScale.
	Sword = AddPart(TEXT("Sword"), MakeWeaponGrid(nullptr), FVector(3.f, 7.f, 2.f), HandR, SwordHandOffset);
	Sword->SetRelativeScale3D(FVector(GearScale));
	// The scabbard crosses the back with the hilt over the LEFT shoulder (the right hand draws
	// across the body).
	Scabbard = AddPart(TEXT("Scabbard"), MakeScabbardGrid(15), FVector(-7.f, 4.f, 2.5f), Torso, SheathOffset);
	Scabbard->SetRelativeRotation(SheathRot);
	Scabbard->SetRelativeScale3D(FVector(GearScale));
	SetSwordSheathed(true);

	FCMVoxelGrid Sh = MakeShieldGrid(0);
	ShieldPart = AddPart(TEXT("Shield"), Sh, FVector(9.f, 4.f, 9.f), ForearmL, ShieldArmOffset);
	ShieldPart->SetRelativeScale3D(FVector(GearScale));
	BuildBow();
	SetupSkelBody();
	BuildFace();
	BuildBangs();
	BindAnimBones();
	if (UMaterialInterface* Base = BodyMaterial ? BodyMaterial->Parent.Get() : nullptr)
	{
		SwordMaterial = UMaterialInstanceDynamic::Create(Base, this);
		Sword->SetMaterial(0, SwordMaterial);
	}
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
}

// ---------------------------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------------------------

void ACMHero::CreateInput()
{
	if (InputContext) return;
	auto MakeAction = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* A = NewObject<UInputAction>(this, Name);
		A->ValueType = Type;
		return A;
	};
	MoveUpAction = MakeAction(TEXT("IA_MoveUp"), EInputActionValueType::Axis1D);
	MoveRightAction = MakeAction(TEXT("IA_MoveRight"), EInputActionValueType::Axis1D);
	AttackAction = MakeAction(TEXT("IA_Attack"), EInputActionValueType::Boolean);
	DodgeAction = MakeAction(TEXT("IA_Dodge"), EInputActionValueType::Boolean);
	BowAction = MakeAction(TEXT("IA_Bow"), EInputActionValueType::Boolean);
	FireAction = MakeAction(TEXT("IA_Fire"), EInputActionValueType::Boolean);
	PotionAction = MakeAction(TEXT("IA_Potion"), EInputActionValueType::Boolean);
	ContextAction = MakeAction(TEXT("IA_Context"), EInputActionValueType::Boolean);
	JumpAction = MakeAction(TEXT("IA_Jump"), EInputActionValueType::Boolean);
	LookYawAction = MakeAction(TEXT("IA_LookYaw"), EInputActionValueType::Axis1D);
	LookPitchAction = MakeAction(TEXT("IA_LookPitch"), EInputActionValueType::Axis1D);
	OrbitHoldAction = MakeAction(TEXT("IA_OrbitHold"), EInputActionValueType::Boolean);
	MouseXAction = MakeAction(TEXT("IA_MouseX"), EInputActionValueType::Axis1D);
	ZoomToggleAction = MakeAction(TEXT("IA_ZoomToggle"), EInputActionValueType::Boolean);
	RunAction = MakeAction(TEXT("IA_Run"), EInputActionValueType::Boolean);
	DevKillAction = MakeAction(TEXT("IA_DevKill"), EInputActionValueType::Boolean);
	ZoomAction = MakeAction(TEXT("IA_Zoom"), EInputActionValueType::Axis1D);
	InteractAction = MakeAction(TEXT("IA_Interact"), EInputActionValueType::Boolean);
	BlockAction = MakeAction(TEXT("IA_Block"), EInputActionValueType::Boolean);
	LockHoldAction = MakeAction(TEXT("IA_LockHold"), EInputActionValueType::Boolean);

	InputContext = NewObject<UInputMappingContext>(this, TEXT("IMC_Hero"));
	auto Map = [this](UInputAction* A, const FKey& Key, bool bNegate = false, bool bDeadZone = false)
	{
		FEnhancedActionKeyMapping& M = InputContext->MapKey(A, Key);
		if (bNegate) { M.Modifiers.Add(NewObject<UInputModifierNegate>(InputContext)); }
		if (bDeadZone) { M.Modifiers.Add(NewObject<UInputModifierDeadZone>(InputContext)); }
	};
	Map(MoveUpAction, EKeys::W); Map(MoveUpAction, EKeys::Up);
	Map(MoveUpAction, EKeys::S, true); Map(MoveUpAction, EKeys::Down, true);
	Map(MoveUpAction, EKeys::Gamepad_LeftY, false, true);
	Map(MoveRightAction, EKeys::D); Map(MoveRightAction, EKeys::Right);
	Map(MoveRightAction, EKeys::A, true); Map(MoveRightAction, EKeys::Left, true);
	Map(MoveRightAction, EKeys::Gamepad_LeftX, false, true);
	// Matches the HUD's action wheel: Y sword (top), X bow (left), B fire (right), A interact (bottom).
	// The left mouse button always swings the sword (RT / R2 dodges); Y, X, B and the D-pad
	// (J, K, L and 1-4 / Q on the keyboard) use whatever the player put on them (Equipment tab).
	Map(AttackAction, EKeys::LeftMouseButton);
	{
		static const TCHAR* Names[NumBinds] = { TEXT("IA_SlotY"), TEXT("IA_SlotX"), TEXT("IA_SlotB"), TEXT("IA_SlotUp"), TEXT("IA_SlotRight"), TEXT("IA_SlotDown"), TEXT("IA_SlotLeft") };
		for (int32 I = 0; I < NumBinds; ++I) { SlotActions[I] = MakeAction(Names[I], EInputActionValueType::Boolean); }
		Map(SlotActions[BindY], EKeys::Gamepad_FaceButton_Top); Map(SlotActions[BindY], EKeys::J);
		Map(SlotActions[BindX], EKeys::Gamepad_FaceButton_Left); Map(SlotActions[BindX], EKeys::K); Map(SlotActions[BindX], EKeys::RightMouseButton);
		Map(SlotActions[BindB], EKeys::Gamepad_FaceButton_Right); Map(SlotActions[BindB], EKeys::L);
		Map(SlotActions[BindDUp], EKeys::Gamepad_DPad_Up); Map(SlotActions[BindDUp], EKeys::One); Map(SlotActions[BindDUp], EKeys::Q);
		Map(SlotActions[BindDRight], EKeys::Gamepad_DPad_Right); Map(SlotActions[BindDRight], EKeys::Two);
		Map(SlotActions[BindDDown], EKeys::Gamepad_DPad_Down); Map(SlotActions[BindDDown], EKeys::Three);
		Map(SlotActions[BindDLeft], EKeys::Gamepad_DPad_Left); Map(SlotActions[BindDLeft], EKeys::Four);
	}
	Map(ContextAction, EKeys::Gamepad_FaceButton_Bottom);
	Map(DodgeAction, EKeys::LeftShift); Map(DodgeAction, EKeys::Gamepad_RightTrigger); // RT / R2 (RB is free: menu tabs only)
	// Space jumps too, once the Jumping Boots are found.
	Map(JumpAction, EKeys::SpaceBar);
	// Camera: right stick orbits (X) and tilts (Y); Z / C or middle-mouse drag orbit; R3 / V zoom out.
	Map(LookYawAction, EKeys::Gamepad_RightX, false, true);
	Map(LookYawAction, EKeys::Z, true); Map(LookYawAction, EKeys::C);
	Map(LookPitchAction, EKeys::Gamepad_RightY, false, true);
	Map(OrbitHoldAction, EKeys::MiddleMouseButton);
	Map(MouseXAction, EKeys::MouseX);
	Map(ZoomToggleAction, EKeys::Gamepad_RightThumbstick); Map(ZoomToggleAction, EKeys::V);
	// v0.7.8: L3 / R toggles running.
	Map(RunAction, EKeys::Gamepad_LeftThumbstick); Map(RunAction, EKeys::R);
#if !UE_BUILD_SHIPPING
	Map(DevKillAction, EKeys::F9);
#endif
	Map(ZoomAction, EKeys::MouseWheelAxis);
	Map(InteractAction, EKeys::E);
	// Shield: L2 / left trigger, Left Ctrl, or the mouse thumb button (middle mouse orbits the camera).
	Map(BlockAction, EKeys::Gamepad_LeftTrigger); Map(BlockAction, EKeys::LeftControl); Map(BlockAction, EKeys::ThumbMouseButton);
	// Hold-to-lock-on (Options > Lock-on: Hold): L1 / left bumper, Left Alt, or the second thumb button.
	Map(LockHoldAction, EKeys::Gamepad_LeftShoulder); Map(LockHoldAction, EKeys::LeftAlt); Map(LockHoldAction, EKeys::ThumbMouseButton2);
}

void ACMHero::PawnClientRestart()
{
	CreateInput();
	Super::PawnClientRestart();
	if (APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Sub->RemoveMappingContext(InputContext);
			Sub->AddMappingContext(InputContext, 0);
		}
	}
}

void ACMHero::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	CreateInput();
	UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EIC) return;
	EIC->BindAction(MoveUpAction, ETriggerEvent::Triggered, this, &ACMHero::OnMoveUp);
	EIC->BindAction(MoveUpAction, ETriggerEvent::Completed, this, &ACMHero::OnMoveUpDone);
	EIC->BindAction(MoveRightAction, ETriggerEvent::Triggered, this, &ACMHero::OnMoveRight);
	EIC->BindAction(MoveRightAction, ETriggerEvent::Completed, this, &ACMHero::OnMoveRightDone);
	EIC->BindAction(AttackAction, ETriggerEvent::Started, this, &ACMHero::OnAttackPressed);
	EIC->BindAction(AttackAction, ETriggerEvent::Completed, this, &ACMHero::OnAttackReleased);
	EIC->BindAction(DodgeAction, ETriggerEvent::Started, this, &ACMHero::OnDodge);
	for (int32 I = 0; I < NumBinds; ++I)
	{
		EIC->BindActionValueLambda(SlotActions[I], ETriggerEvent::Started, [this, I](const FInputActionValue&) { OnSlot(I, true); });
		EIC->BindActionValueLambda(SlotActions[I], ETriggerEvent::Completed, [this, I](const FInputActionValue&) { OnSlot(I, false); });
	}
	EIC->BindAction(ContextAction, ETriggerEvent::Started, this, &ACMHero::OnContext);
	EIC->BindAction(JumpAction, ETriggerEvent::Started, this, &ACMHero::OnJumpPressed);
	EIC->BindAction(LookYawAction, ETriggerEvent::Triggered, this, &ACMHero::OnLookYaw);
	EIC->BindAction(LookYawAction, ETriggerEvent::Completed, this, &ACMHero::OnLookYawDone);
	// Camera pitch is fixed at the 3/4 angle: the right stick's vertical axis does nothing.
	EIC->BindAction(OrbitHoldAction, ETriggerEvent::Started, this, &ACMHero::OnOrbitHold);
	EIC->BindAction(OrbitHoldAction, ETriggerEvent::Completed, this, &ACMHero::OnOrbitRelease);
	EIC->BindAction(MouseXAction, ETriggerEvent::Triggered, this, &ACMHero::OnMouseX);
	EIC->BindAction(ZoomToggleAction, ETriggerEvent::Started, this, &ACMHero::OnZoomToggle);
	EIC->BindAction(RunAction, ETriggerEvent::Started, this, &ACMHero::OnRunToggle);
#if !UE_BUILD_SHIPPING
	EIC->BindAction(DevKillAction, ETriggerEvent::Started, this, &ACMHero::OnDevKill);
#endif
	EIC->BindAction(ZoomAction, ETriggerEvent::Triggered, this, &ACMHero::OnZoom);
	EIC->BindAction(InteractAction, ETriggerEvent::Started, this, &ACMHero::OnInteract);
	EIC->BindAction(BlockAction, ETriggerEvent::Started, this, &ACMHero::OnBlockPressed);
	EIC->BindAction(BlockAction, ETriggerEvent::Completed, this, &ACMHero::OnBlockReleased);
	EIC->BindActionValueLambda(LockHoldAction, ETriggerEvent::Started, [this](const FInputActionValue&) { bLockHeld = true; });
	EIC->BindActionValueLambda(LockHoldAction, ETriggerEvent::Completed, [this](const FInputActionValue&) { bLockHeld = false; });
}

bool ACMHero::IsInDialogue() const
{
	const ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	return GM && GM->IsDialogueOpen();
}

AActor* ACMHero::FindInteractTarget() const
{
	// The nearest thing in reach that the hero is roughly facing (things behind count as farther).
	AActor* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	const FVector Me = GetActorLocation();
	const FVector Facing = FacingVector();
	auto Consider = [&](AActor* A, const FVector& Point, float Range)
	{
		const FVector To = (Point - Me) * FVector(1, 1, 0);
		const float D = To.Size();
		if (D > Range) return;
		const float Dot = D > 1.f ? FVector::DotProduct(To / D, Facing) : 1.f;
		if (Dot < -0.35f && D > 60.f) return; // well behind you
		const float Score = D * (1.6f - 0.6f * Dot);
		if (Score >= BestScore) return;
		// Never through a wall: the line from the hero's chest to the target must be clear of
		// terrain and buildings (shop counters are lower than this line).
		FCollisionQueryParams Q(SCENE_QUERY_STAT(CMInteractSight), false, this);
		Q.AddIgnoredActor(A);
		const FVector From = Me + FVector(0, 0, 30.f);
		const FVector ToP(Point.X, Point.Y, FMath::Max(Point.Z, Me.Z) + 30.f);
		if (D > 40.f && GetWorld()->LineTraceTestByObjectType(From, ToP, FCollisionObjectQueryParams(ECC_WorldStatic), Q)) return;
		BestScore = Score; Best = A;
	};
	for (TActorIterator<ACMNPC> It(GetWorld()); It; ++It) { if (!It->IsHidden()) { Consider(*It, It->GetActorLocation(), 200.f); } }
	for (TActorIterator<ACMMemoryCrystal> It(GetWorld()); It; ++It) { Consider(*It, It->GetActorLocation(), 300.f); }
	for (TActorIterator<ACMChest> It(GetWorld()); It; ++It) { if (!It->IsOpened()) { Consider(*It, It->GetActorLocation(), 200.f); } }
	ACMPuppy* Pup = nullptr;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (const ICMInteractable* I = Cast<ICMInteractable>(*It))
		{
			if (ACMPuppy* P = Cast<ACMPuppy>(*It)) { Pup = P; continue; }
			if (I->CanInteract(this)) { Consider(*It, I->GetInteractPoint(), I->GetInteractRange()); }
		}
	}
	// Petting the puppy is the lowest priority: only when nothing else is in reach.
	if (!Best && Pup && Pup->CanInteract(this)) { Consider(Pup, Pup->GetInteractPoint(), Pup->GetInteractRange()); }
	return Best;
}

FText ACMHero::GetInteractPrompt() const
{
	if (IsInDialogue() || bDead || DrownTime >= 0.f || bCutsceneLock) return FText::GetEmpty();
	if (const ACMNPC* NPC = Cast<ACMNPC>(InteractTarget.Get())) { return NPC->GetShopKind().IsNone() ? NSLOCTEXT("CM", "PromptTalk", "Talk") : NSLOCTEXT("CM", "PromptBuy", "Buy"); }
	if (Cast<ACMMemoryCrystal>(InteractTarget.Get())) return NSLOCTEXT("CM", "PromptCrystal", "Touch");
	if (Cast<ACMChest>(InteractTarget.Get())) return NSLOCTEXT("CM", "PromptChest", "Open");
	if (const ICMInteractable* I = Cast<ICMInteractable>(InteractTarget.Get())) return I->GetInteractVerb();
	return FText::GetEmpty();
}

FVector ACMHero::GetInteractPromptLocation() const
{
	const AActor* T = InteractTarget.Get();
	if (!T) return FVector::ZeroVector;
	if (Cast<ACMSignpost>(T)) { return T->GetActorLocation() + FVector(0, 0, ACMSignpost::TopHeight + 30.f); }
	FVector Origin, Extent;
	T->GetActorBounds(true, Origin, Extent);
	return FVector(T->GetActorLocation().X, T->GetActorLocation().Y, Origin.Z + Extent.Z + 30.f);
}

void ACMHero::OnInteract(const FInputActionValue& V)
{
	if (NudgeAwake(TEXT("interact"))) return;
	if (bDead) return;
	if (bCutsceneLock) { bSkipCutscene = true; return; }
	ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	if (!GM) return;
	if (GM->IsDialogueOpen())
	{
		GM->AdvanceDialogue();
		return;
	}
	if (ACMNPC* NPC = Cast<ACMNPC>(InteractTarget.Get()))
	{
		// Face the speaker.
		BodyYaw = (NPC->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
		BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
		const FName Shop = NPC->GetShopKind();
		if (!Shop.IsNone())
		{
			// Shop keepers greet you, then offer their wares.
			TWeakObjectPtr<ACMHero> Self(this);
			const FText Title = Shop == TEXT("Item") ? NSLOCTEXT("CM", "ItemShop", "Item Shop") : NSLOCTEXT("CM", "WeaponShop", "Weapons & Armor");
			TArray<FText> Lines = NPC->GetLines();
			if (Shop == TEXT("Item")) { LanternTalk(Lines); }
			GM->StartDialogue(NPC->GetSpeakerName(), Lines,
				{ NSLOCTEXT("CM", "ShopBuy", "Buy"), NSLOCTEXT("CM", "ShopLeave", "Leave") },
				[Self, Shop, Title](int32 Choice)
				{
					if (Self.IsValid()) { Self->OnDialogueChoice(Choice); }
					if (Choice != 0 || !Self.IsValid()) return;
					if (ACMPlayerController* PC = Cast<ACMPlayerController>(Self->GetController()))
					{
						if (UCMMenu* Menu = PC->GetMenu()) { Menu->OpenShop(Shop, Title); }
					}
				}, NPC);
		}
		else
		{
			GM->StartDialogue(NPC->GetSpeakerName(), NPC->GetLines(), TArray<FText>(), nullptr, NPC);
		}
	}
	else if (ACMMemoryCrystal* Crystal = Cast<ACMMemoryCrystal>(InteractTarget.Get()))
	{
		Crystal->Activate(this);
	}
	else if (ACMChest* Chest = Cast<ACMChest>(InteractTarget.Get()))
	{
		const float ChestYaw = (Chest->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
		// v0.8.0: a chest clip by size and by the side he opens it from (the lock is on the front, +X).
		const bool bBig = Chest->bBossChest;
		const FVector ToHero = (GetActorLocation() - Chest->GetActorLocation()).GetSafeNormal2D();
		const float Dot = FVector::DotProduct(ToHero, Chest->GetActorForwardVector().GetSafeNormal2D());
		const FString Base = bBig ? TEXT("ChestOpenBig") : TEXT("ChestOpenSmall");
		const TCHAR* SideName = Dot < -0.5f ? TEXT("from behind") : Dot < 0.5f ? TEXT("from the side") : TEXT("from the front");
		TArray<FString> Try;
		if (Dot < -0.5f) { Try = { Base + TEXT("Back"), Base + TEXT("Side"), Base }; }
		else if (Dot < 0.5f) { Try = { Base + TEXT("Side"), Base }; }
		else { Try = { Base }; }
		FName Picked;
		for (const FString& T : Try) { if (bClipsEnabled && HasClip(FName(*T))) { Picked = FName(*T); break; } }
		const CMAnim::FClip* PC = Picked.IsNone() ? nullptr : CMAnim::FLibrary::Get().Find(TEXT("Hero"), Picked);
		if (PC)
		{
			// The start pose the clip expects: a Side clip starts with the chest on his left and turns
			// him to it (its root yaw, made real by root motion); the others start facing it.
			BodyYaw = FRotator::NormalizeAxis(Picked.ToString().EndsWith(TEXT("Side")) ? ChestYaw + 90.f : ChestYaw);
			BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
			PlayClip(Picked, EClipLayer::Base, *FString::Printf(TEXT("chest, %s"), SideName));
			bOnceNoCancel = bBig; // the boss chest's ceremony holds him still anyway
			float LidAt = -1.f;
			for (const CMAnim::FAnimEvent& E : PC->Events) { if (E.Name == TEXT("LidOpen")) { LidAt = E.T; break; } }
			PendingChest = Chest;
			// The lid and the loot wait for the clip's LidOpen (or a little after it, if the clip is cut short).
			Chest->Open(this, LidAt >= 0.f ? LidAt + 0.6f : -1.f);
			if (LidAt < 0.f) { PendingChest.Reset(); }
		}
		else
		{
			BodyYaw = ChestYaw;
			BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
			UE_LOG(LogCrystal, Log, TEXT("Clip trigger: %s absent (chest, %s)"), *Try[0], SideName);
			StartAct(ActInteract, 0.45f);
			Chest->Open(this);
		}
		if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->React(TEXT("HappyHop"), 10.f, TEXT("chest opened")); }
	}
	else if (ACMPuppy* Pup = Cast<ACMPuppy>(InteractTarget.Get()))
	{
		// v0.8.0: the puppy wheel (or another throw of the ball at his feet).
		BodyYaw = (Pup->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
		BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
		Pup->Interact(this);
	}
	else if (ICMInteractable* I = Cast<ICMInteractable>(InteractTarget.Get()))
	{
		BodyYaw = (I->GetInteractPoint() - GetActorLocation()).Rotation().Yaw;
		BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
		StartAct(ActInteract, 0.45f);
		I->Interact(this);
	}
}

void ACMHero::CMGoto(int32 TileX, int32 TileY)
{
	const ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	if (!GM || !GM->GetArea()) return;
	SetActorLocation(GM->GetArea()->TileToWorld(FIntPoint(TileX, TileY)) + FVector(0, 0, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	BodyYaw = -90.f; // face north, away from the camera
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
}

void ACMHero::TripTestStep()
{
#if !UE_BUILD_SHIPPING
	// -CMTripTest=N walks Tidewell -> Meadow -> Tidewell through the gate tunnel N times (2N legs),
	// with -CMTripOverhead running the overhead capture in town before each leg. Logs "TripTest:".
	UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
	if (!GI || bPreviewModel) return;
	if (GI->TripTestLeft < 0)
	{
		int32 N = 0;
		if (!FParse::Value(FCommandLine::Get(), TEXT("-CMTripTest="), N) || N <= 0) { GI->TripTestLeft = 0; return; }
		GI->TripTestLeft = N * 2; GI->TripTestDone = 0;
		GI->bTripTestOverhead = FParse::Param(FCommandLine::Get(), TEXT("CMTripOverhead"));
		UE_LOG(LogCrystal, Log, TEXT("TripTest: start, %d legs, overhead %d"), N * 2, GI->bTripTestOverhead ? 1 : 0);
	}
	const ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	const FString AreaName = GM && GM->GetArea() ? GM->GetArea()->MapName : FString(TEXT("?"));
	if (GI->TripTestLeft == 0)
	{
		if (GI->TripTestDone > 0) { UE_LOG(LogCrystal, Log, TEXT("TripTest: done, %d legs, now in %s"), GI->TripTestDone, *AreaName); GI->TripTestDone = -1; }
		return;
	}
	UE_LOG(LogCrystal, Log, TEXT("TripTest: arrived in %s after %d legs"), *AreaName, GI->TripTestDone);
	const bool bTown = AreaName == TEXT("Tidewell");
	const bool bOverhead = bTown && GI->bTripTestOverhead;
	if (bOverhead)
	{
		if (APlayerController* PC = Cast<APlayerController>(GetController())) { PC->ConsoleCommand(TEXT("CMOverhead 1500 3 -0.7")); }
	}
	FTimerHandle H;
	TWeakObjectPtr<ACMHero> Self(this);
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([Self, bTown]()
	{
		ACMHero* Me = Self.Get();
		UCMGameInstance* G = Me ? Me->GetGameInstance<UCMGameInstance>() : nullptr;
		if (!G || G->TripTestLeft <= 0) return;
		--G->TripTestLeft; ++G->TripTestDone;
		UE_LOG(LogCrystal, Log, TEXT("TripTest: leg %d leaving %s"), G->TripTestDone, bTown ? TEXT("Tidewell") : TEXT("Meadow"));
		if (bTown) { Me->CMGoto(79, 61); } else { Me->CMGoto(0, 40); }
	}), bOverhead ? 9.f : 5.f, false);
#endif
}

void ACMHero::CMInteract()
{
	InteractTarget = FindInteractTarget();
	OnInteract(FInputActionValue(true));
}

void ACMHero::CMGiveXP(int32 Amount)
{
	AddXP(Amount);
	AddGold(Amount / 2);
}

void ACMHero::CMUse(FName Ability, float Yaw)
{
	if (Yaw > -999.f)
	{
		BodyYaw = Yaw;
		LastMoveDir = FRotator(0, Yaw, 0).Vector();
		BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
	}
	const FInputActionValue V(true);
	if (Ability == TEXT("Bow")) { OnBow(V); }
	else if (Ability == TEXT("Fire")) { OnFireSpell(V); }
	else if (Ability == TEXT("Potion")) { OnPotion(V); }
	else if (Ability == TEXT("Herb")) { OnHerb(V); }
	else if (Ability == TEXT("Sword")) { if (SwingTime < 0.f) { StartSwing(); } }
}

void ACMHero::CMKillLater(float Delay, float Radius)
{
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateUObject(this, &ACMHero::CMKillNear, Radius, 9999.f), FMath::Max(0.01f, Delay), false);
}

void ACMHero::CMKillNear(float Radius, float Damage)
{
	for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It)
	{
		if (It->IsDead() || FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) > Radius) continue;
		FCMHit Hit;
		Hit.Damage = Damage;
		Hit.Source = this;
		Hit.Direction = (It->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		Hit.ChargeLevel = 3;
		It->ReceiveHit(Hit);
	}
}

void ACMHero::CMRepeat(FName Ability, float Interval, float Yaw)
{
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateUObject(this, &ACMHero::CMUse, Ability, Yaw), FMath::Max(0.1f, Interval), true);
}

void ACMHero::SaveState(FCMHeroState& Out) const
{
	Out.bValid = true;
	Out.Level = Level; Out.XP = XP; Out.Gold = Gold;
	Out.Health = Health; Out.MaxHealth = MaxHealth;
	Out.MP = MP; Out.MaxMP = MaxMP;
	Out.Attack = Attack; Out.ChargeSpeed = ChargeSpeed;
	Out.TotalXP = TotalXP; Out.Potions = Potions;
	Out.Inventory = Inventory;
	Out.Weapon = Equipped[0]; Out.Armor = Equipped[1]; Out.Shield = Equipped[2];
	Out.MaxStamina = MaxStamina; Out.DefenseBonus = DefenseBonus; Out.PendingLevelUps = PendingLevelUps;
	Out.Binds.Reset();
	for (int32 I = 0; I < NumBinds; ++I) { Out.Binds.Add(Binds[I]); }
	Out.bHasBoots = bHasBoots;
	Out.Herbs = Herbs; Out.Shards = Shards; Out.LanternStage = LanternStage;
	Out.Arrows = Arrows;
	Out.Bones = Bones; Out.PuppyFood = PuppyFood; Out.bPupTreatsGiven = true; Out.PuppyOrder = PuppyOrder;
}

void ACMHero::LoadState(const FCMHeroState& In)
{
	Level = In.Level; XP = In.XP; Gold = In.Gold;
	MaxHealth = In.MaxHealth; Health = FMath::Clamp(In.Health, 1.f, MaxHealth);
	MaxMP = In.MaxMP; MP = FMath::Clamp(In.MP, 0.f, MaxMP);
	Attack = In.Attack; ChargeSpeed = In.ChargeSpeed;
	TotalXP = In.TotalXP; Potions = In.Potions;
	Herbs = In.Herbs; Shards = In.Shards; LanternStage = In.LanternStage;
	Arrows = In.Arrows >= 0 ? FMath::Min(In.Arrows, MaxArrows) : 20;
	// v0.8.0: older saves get three bones and three tins of food once, to try the puppy wheel.
	Bones = FMath::Clamp(In.Bones + (In.bPupTreatsGiven ? 0 : 3), 0, MaxBones);
	PuppyFood = FMath::Clamp(In.PuppyFood + (In.bPupTreatsGiven ? 0 : 3), 0, MaxPuppyFood);
	// Told to stay somewhere else, it catches up after a trip or a load (it is never left behind);
	// sent home, it stays home in Tidewell.
	PuppyOrder = In.PuppyOrder == 2 ? 2 : 0;
	Inventory = In.Inventory;
	Equipped[0] = In.Weapon; Equipped[1] = In.Armor; Equipped[2] = In.Shield;
	// v0.6 fields; saves from older versions keep their stats and get the default buttons.
	MaxStamina = In.MaxStamina > 0.f ? In.MaxStamina : 40.f;
	Stamina = MaxStamina;
	DefenseBonus = In.DefenseBonus;
	PendingLevelUps = In.PendingLevelUps;
	bHasBoots = In.bHasBoots;
	if (In.Binds.Num() == NumBinds) { for (int32 I = 0; I < NumBinds; ++I) { Binds[I] = In.Binds[I]; } }
	else { SetDefaultBinds(); }
}

void ACMHero::OnAttackPressed(const FInputActionValue& V)
{
	if (NudgeAwake(TEXT("attack"))) return;
	if (bDead || IsInDialogue()) return;
	if (bCutsceneLock) { bSkipCutscene = true; return; }
	bAttackHeld = true;
	ChargeHeldTime = 0.f;
	ChargeProgress = 0.f;
	if (SwingTime < 0.f) { StartSwing(); }
}

void ACMHero::OnAttackReleased(const FInputActionValue& V)
{
	if (!bAttackHeld) return;
	bAttackHeld = false;
	const int32 Stage = FMath::FloorToInt(ChargeProgress);
	ChargeProgress = 0.f;
	ChargeHeldTime = 0.f;
	if (Stage >= 1 && !bDead)
	{
		// The spin costs stamina per stage; a tired hero spins smaller.
		int32 Affordable = FMath::Min(Stage, FMath::FloorToInt(Stamina / SpinStaminaPerStage));
		if (Affordable >= 1)
		{
			UseStamina(Affordable * SpinStaminaPerStage);
			ReleaseCharge(Affordable);
		}
		else { CMSfx::Play(this, TEXT("UIError"), 0.3f, 1.2f, 0.f); }
	}
}

void ACMHero::OnDodge(const FInputActionValue& V)
{
	if (NudgeAwake(TEXT("roll"))) return;
	if (bDead || IsInDialogue() || DodgeTime >= 0.f || DodgeCooldown > 0.f || SpinTime >= 0.f || bCutsceneLock || SlipStage > 0) return;
	if (!UseStamina(DodgeStamina)) { CMSfx::Play(this, TEXT("UIError"), 0.3f, 1.2f, 0.f); return; }
	const FVector Dir = CameraRelative(InputRight, InputUp);
	DodgeDir = Dir.IsNearlyZero() ? FacingVector() : Dir.GetSafeNormal();
	BodyYaw = DodgeDir.Rotation().Yaw; // roll the way he goes
	DodgeTime = 0.f;
	DodgeStartLoc = GetActorLocation();
	bAttackHeld = false;
	ChargeProgress = 0.f;
	CMSfx::Play(this, TEXT("Dodge"), 0.6f);
	LastHitTime = GetWorld()->GetTimeSeconds() - HitInvulnerability + DodgeDuration + 0.05f; // i-frames
}

FVector ACMHero::CameraRelative(float Right, float Up) const
{
	// The default camera (yaw -90) looks north, where screen-up is world -Y.
	return FRotator(0, CameraYaw + 90.f, 0).RotateVector(FVector(Right, -Up, 0));
}

void ACMHero::OnJumpPressed(const FInputActionValue& V)
{
	if (bDead || IsInDialogue() || DodgeTime >= 0.f || !bHasBoots || bCutsceneLock || SlipStage > 0) return;
	if (GetCharacterMovement()->IsMovingOnGround())
	{
		if (!UseStamina(JumpStamina)) return;
		CMSfx::Play(this, TEXT("Jump"), 0.45f);
	}
	Jump();
}

void ACMHero::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	LandSquash = FMath::Clamp(FallSpeed / 500.f, 0.4f, 1.f);
	if (FallSpeed > 150.f) { CMSfx::Play(this, TEXT("Land"), FMath::Clamp(FallSpeed / 700.f, 0.25f, 0.7f)); }
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
	{
		const int32 Count = FMath::Clamp(FMath::RoundToInt(FallSpeed / 45.f), 5, 18);
		FX->DustRing(FeetLocation(), Count, 90.f + FallSpeed * 0.25f, 5.5f, 0.55f);
	}
	FallSpeed = 0.f;
}

void ACMHero::WaterSplash(const FVector& At, int32 Count, float Speed)
{
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!FX) return;
	for (int32 I = 0; I < Count; ++I)
	{
		FCMVoxelParticle P;
		const FVector2D D = FMath::RandPointInCircle(1.f);
		P.Location = At + FVector(D.X * 22.f, D.Y * 22.f, 4.f);
		P.Velocity = FVector(D.X, D.Y, 0.f) * Speed + FVector(0, 0, FMath::FRandRange(Speed * 0.9f, Speed * 1.7f));
		P.Color = I % 3 ? FLinearColor(0.8f, 0.92f, 1.f) : FLinearColor(0.45f, 0.7f, 0.95f);
		P.Size = FMath::FRandRange(3.f, 5.5f);
		P.Life = FMath::FRandRange(0.3f, 0.5f);
		P.Gravity = 1300.f;
		FX->Add(P);
	}
	// A ripple: a ring of flat white flecks spreading over the surface.
	const int32 Ring = 14;
	for (int32 I = 0; I < Ring; ++I)
	{
		const float A = (I + FMath::FRand() * 0.4f) * 2.f * PI / Ring;
		FCMVoxelParticle P;
		P.Location = At + FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * 14.f + FVector(0, 0, 1.f);
		P.Velocity = FVector(FMath::Cos(A), FMath::Sin(A), 0.f) * (60.f + Speed * 0.25f);
		P.Color = FLinearColor(0.85f, 0.95f, 1.f);
		P.Size = 2.5f; P.Life = 0.7f; P.Gravity = 0.f; P.Drag = 2.2f; P.FadeStart = 0.3f;
		FX->Add(P);
	}
}

bool ACMHero::UpdateWater(float DeltaSeconds)
{
	const ACMArea* Area = nullptr;
	Area = ACMArea::Current(this);
	if (!Area) return false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Feet = FeetLocation();
	const FIntPoint Tile = Area->WorldToTile(Feet);
	const TCHAR T = Area->GetMap().TerrainAt(Tile.X, Tile.Y);
	const float GroundZ = Area->TileToWorld(Tile).Z;
	const float SurfaceZ = GroundZ - 12.5f; // water surface sits one voxel below the banks

	// Drowning: sink with bubbles, then come back on the last bank stood on, a little hurt.
	if (DrownTime >= 0.f)
	{
		DrownTime += DeltaSeconds;
		AddActorWorldOffset(FVector(0, 0, -70.f * DeltaSeconds), false);
		BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 8.f * FMath::Sin(DrownTime * 9.f)));
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this); FX && FMath::FRand() < 0.6f)
		{
			FCMVoxelParticle P;
			P.Location = FVector(Feet.X, Feet.Y, SurfaceZ - 10.f) + FVector(FMath::RandPointInCircle(24.f), 0.f);
			P.Velocity = FVector(0, 0, FMath::FRandRange(60.f, 140.f));
			P.Color = FLinearColor(0.85f, 0.95f, 1.f);
			P.Size = FMath::FRandRange(2.5f, 5.f); P.Life = 0.5f; P.Gravity = -150.f; P.Glow = 0.4f;
			FX->Add(P);
		}
		if (DrownTime > 1.6f)
		{
			DrownTime = -1.f;
			UE_LOG(LogTemp, Log, TEXT("Water: back on the bank at %s"), *LastSafeLocation.ToString());
			BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
			SetActorLocation(LastSafeLocation + FVector(0, 0, 10.f), false, nullptr, ETeleportType::TeleportPhysics);
			Move->SetMovementMode(MOVE_Walking);
			Move->Velocity = FVector::ZeroVector;
			GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			const float Loss = FMath::Max(4.f, MaxHealth * 0.1f);
			if (Health - Loss <= 0.f)
			{
				FCMHit H; H.Damage = Loss; H.Direction = FVector::ForwardVector;
				Health = 0.f;
				Die(H);
			}
			else
			{
				Health -= Loss;
				LastHitTime = GetWorld()->GetTimeSeconds(); // a moment of safety
				Flash(0.6f, FLinearColor(0.5f, 0.8f, 1.f));
			}
			WaterSplash(FeetLocation(), 6, 120.f);
		}
		return true;
	}

	const bool bOnGround = Move->IsMovingOnGround();
	const bool bDeep = T == 'W' && !bHasSwim && Feet.Z < SurfaceZ + 5.f;
	const float Now = GetWorld()->GetTimeSeconds();
	if (bDeep && FlounderTime < 0.f)
	{
		// In over your head: flounder for a moment. Get back to the shallows or a bank in time
		// and nothing happens.
		UE_LOG(LogCrystal, Log, TEXT("Water: floundering at tile %d,%d"), Tile.X, Tile.Y);
		FlounderTime = 0.f;
		bAttackHeld = false; ChargeProgress = 0.f;
		WaterSplash(FVector(Feet.X, Feet.Y, SurfaceZ), 20, 220.f);
		CMSfx::Play(this, TEXT("Splash"), 0.7f);
	}
	if (FlounderTime >= 0.f)
	{
		if (bDeep)
		{
			FlounderTime += DeltaSeconds;
			FlounderSafeTime = 0.f;
			// Bob low in the water, arms flailing (a quick wobble), bubbles faster and faster.
			const float Bob = -38.f + 8.f * FMath::Sin(FlounderTime * 11.f);
			BodyRoot->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + Bob));
			BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 10.f * FMath::Sin(FlounderTime * 14.f)));
			const float Urgency = FMath::Clamp(FlounderTime / FlounderGrace, 0.f, 1.f);
			if (Now >= NextFlounderFX)
			{
				NextFlounderFX = Now + FMath::Lerp(0.22f, 0.05f, Urgency);
				WaterSplash(FVector(Feet.X, Feet.Y, SurfaceZ), 3, 140.f);
				if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
				{
					FCMVoxelParticle P;
					P.Location = GetActorLocation() + FVector(FMath::RandPointInCircle(20.f), 40.f);
					P.Velocity = FVector(0, 0, FMath::Lerp(60.f, 160.f, Urgency));
					P.Color = Urgency > 0.7f ? FLinearColor(1.f, 0.6f, 0.6f) : FLinearColor(0.85f, 0.95f, 1.f);
					P.Size = 4.f; P.Life = 0.6f; P.Gravity = -100.f; P.Glow = 0.5f;
					FX->Add(P);
				}
				if (FMath::FRand() < 0.35f) { CMSfx::Play(this, TEXT("Splash"), 0.25f, 1.25f); }
			}
			if (FlounderTime >= FlounderGrace)
			{
				// Out of breath: go under.
				FlounderTime = -1.f;
				BodyRoot->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
				UE_LOG(LogCrystal, Log, TEXT("Water: drowning at tile %d,%d"), Tile.X, Tile.Y);
				DrownTime = 0.f;
				bAttackHeld = false; ChargeProgress = 0.f; SwingTime = -1.f; DodgeTime = -1.f;
				Move->DisableMovement();
				Move->Velocity = FVector::ZeroVector;
				GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				WaterSplash(FVector(Feet.X, Feet.Y, SurfaceZ), 26, 260.f);
				AddCameraShake(0.25f, 0.2f);
				CMSfx::Play(this, TEXT("Drown"), 0.6f, 1.f, 0.f);
				return true;
			}
		}
		else
		{
			// Made it out: a gasp, and the timer resets after a short moment on safe footing.
			if (FlounderSafeTime == 0.f)
			{
				BodyRoot->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
				BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
				CMSfx::Play(this, TEXT("Gasp"), 0.7f);
				UE_LOG(LogCrystal, Log, TEXT("Water: made it out after %.1fs"), FlounderTime);
			}
			FlounderSafeTime += DeltaSeconds;
			if (FlounderSafeTime > 0.6f) { FlounderTime = -1.f; FlounderSafeTime = 0.f; }
		}
	}
	if (false)
	{
		// Fell or walked into deep water.
		UE_LOG(LogCrystal, Log, TEXT("Water: drowning at tile %d,%d"), Tile.X, Tile.Y);
		DrownTime = 0.f;
		bAttackHeld = false; ChargeProgress = 0.f; SwingTime = -1.f; DodgeTime = -1.f;
		Move->DisableMovement();
		Move->Velocity = FVector::ZeroVector;
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		WaterSplash(FVector(Feet.X, Feet.Y, SurfaceZ), 26, 260.f);
		AddCameraShake(0.25f, 0.2f);
		CMSfx::Play(this, TEXT("Splash"), 0.8f);
		CMSfx::Play(this, TEXT("Drown"), 0.6f, 1.f, 0.f);
		return true;
	}

	// Shallows: wade slower, splash with each step, ripple out.
	const bool bShallow = T == 'w' && Feet.Z < SurfaceZ + 8.f;
	if (bShallow && !bWasInShallows) { WaterSplash(FVector(Feet.X, Feet.Y, SurfaceZ), 14, 200.f); CMSfx::Play(this, TEXT("Splash"), 0.45f); }
	bWasInShallows = bShallow;
	if (bShallow && bOnGround && Move->Velocity.Size2D() > 60.f && GetWorld()->GetTimeSeconds() >= NextSplash)
	{
		NextSplash = GetWorld()->GetTimeSeconds() + 0.16f;
		WaterSplash(FVector(Feet.X, Feet.Y, SurfaceZ), 5, 150.f);
	}

	// Remember solid ground to come back to (the middle of the tile, away from the water's edge).
	if (bOnGround && T != 'W' && T != 'w')
	{
		const FVector C = Area->TileToWorld(Tile);
		LastSafeLocation = FVector(C.X, C.Y, GetActorLocation().Z + (C.Z - Feet.Z));
		bHasSafeLocation = true;
	}
	if (!bHasSafeLocation) { LastSafeLocation = GetActorLocation(); bHasSafeLocation = true; }
	return false;
}

bool ACMHero::CanAct() const
{
	return !bDead && !IsInDialogue() && DodgeTime < 0.f && DrownTime < 0.f && SpinTime < 0.f && !bCutsceneLock && SlipStage == 0;
}

void ACMHero::SpawnProjectile(ECMProjectileKind Kind)
{
	// Fire leaves from between the hands, toward the locked target if there is one.
	FVector Loc = GetActorLocation() + FacingVector() * 70.f * HeroScale + FVector(0, 0, 10.f);
	if (HandL && HandR) { Loc = (HandL->GetComponentLocation() + HandR->GetComponentLocation()) * 0.5f + FacingVector() * 30.f; }
	AActor* Target = nullptr;
	const FVector Dir = AimDirection(Loc, Target);
	const FTransform T(Dir.Rotation(), Loc);
	if (ACMProjectile* P = GetWorld()->SpawnActorDeferred<ACMProjectile>(ACMProjectile::StaticClass(), T, this, this,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		P->Setup(Kind, GetAttackPower());
		P->SetHoming(Target);
		UGameplayStatics::FinishSpawningActor(P, T);
	}
}

void ACMHero::FaceLockTarget()
{
	// Lock-on: turn to face the nearest enemy ahead before shooting.
	if (AActor* Target = FindLockTarget())
	{
		const FVector D = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (!D.IsNearlyZero())
		{
			BodyYaw = D.Rotation().Yaw;
			LastMoveDir = D;
			BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
		}
	}
}

void ACMHero::OnBow(const FInputActionValue& V)
{
	if (!CanAct() || BowCooldown > 0.f || bArrowPending) return;
	if (Arrows <= 0)
	{
		if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>()) { GM->ShowMessage(NSLOCTEXT("CM", "NoArrows", "Out of arrows")); }
		CMSfx::Play(this, TEXT("UIError"), 0.5f, 1.f, 0.f);
		return;
	}
	BowCooldown = BowCooldownTime;
	bAttackHeld = false;
	ChargeProgress = 0.f;
	// v0.8.0: a real bow: he turns to the target, draws, and the arrow leaves from the bow at
	// the release (TickBow, 0.3 s in).
	FaceLockTarget();
	--Arrows;
	bArrowPending = true;
	// With a BowShot clip the shot lasts as long as the clip (its Release event fires the arrow).
	const CMAnim::FClip* Shot = bClipsEnabled ? CMAnim::FLibrary::Get().Find(TEXT("Hero"), TEXT("BowShot")) : nullptr;
	StartAct(ActBow, Shot ? FMath::Clamp(Shot->Duration, 0.3f, 2.5f) : 0.62f);
}

void ACMHero::OnFireSpell(const FInputActionValue& V)
{
	if (!CanAct() || FireCooldown > 0.f) return;
	if (MP < FireCost)
	{
		if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>()) { GM->ShowMessage(NSLOCTEXT("CM", "NoMP", "Not enough MP")); }
		CMSfx::Play(this, TEXT("UIError"), 0.5f, 1.f, 0.f);
		return;
	}
	MP -= FireCost;
	MPRegenDelay = 3.f;
	FireCooldown = FireCooldownTime;
	bAttackHeld = false;
	ChargeProgress = 0.f;
	FaceLockTarget();
	SpawnProjectile(ECMProjectileKind::Fireball);
	CMSfx::Play(this, TEXT("FireCast"), 0.7f);
	StartAct(ActCast, 0.5f);
	Flash(0.4f, FLinearColor(1.f, 0.6f, 0.2f));
}

void ACMHero::OnPotion(const FInputActionValue& V)
{
	if (bDead || IsInDialogue() || Potions <= 0 || Health >= MaxHealth) return;
	--Potions;
	Heal(MaxHealth * 0.5f);
	CMSfx::Play(this, TEXT("Potion"), 0.7f, 1.f, 0.02f);
	StartAct(ActPotion, 0.8f);
	Flash(0.5f, FLinearColor(1.f, 0.4f, 0.5f));
}

void ACMHero::OnHerb(const FInputActionValue& V)
{
	if (bDead || IsInDialogue() || Herbs <= 0 || MP >= MaxMP) return;
	--Herbs;
	RestoreMP(MaxMP * 0.4f);
	CMSfx::Play(this, TEXT("Potion"), 0.7f, 1.35f, 0.02f);
	StartAct(ActPotion, 0.8f);
	Flash(0.5f, FLinearColor(0.35f, 0.6f, 1.f));
}

void ACMHero::AddShards(int32 N)
{
	Shards += N;
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
	{
		// Before the lantern offer (stage 0) shards just count up; the x / 15 goal shows once it is known.
		const FText T = LanternStage == 1
			? FText::Format(NSLOCTEXT("CM", "ShardsQuest", "Crystal Shards {0} / {1}"), FText::AsNumber(Shards), FText::AsNumber(ShardsForLantern))
			: FText::Format(NSLOCTEXT("CM", "ShardsCount", "Crystal Shards x{0}"), FText::AsNumber(Shards));
		GM->ShowMessage(T, 2.5f);
	}
}

bool ACMHero::TryLanternTurnIn()
{
	if (LanternStage != 1 || Shards < ShardsForLantern) return false;
	Shards -= ShardsForLantern;
	LanternStage = 2;
	SetupLantern();
	CMSfx::Play(this, TEXT("Fanfare"), 0.6f, 1.f, 0.f);
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>()) { GM->ShowMessage(NSLOCTEXT("CM", "GotLantern", "You got the Lantern!"), 3.5f); }
	return true;
}

void ACMHero::LanternTalk(TArray<FText>& Lines)
{
	if (LanternStage >= 2) return;
	if (TryLanternTurnIn())
	{
		Lines.Add(NSLOCTEXT("CM", "Lantern3", "Fifteen Crystal Shards! Hold on, this won't take a moment..."));
		Lines.Add(NSLOCTEXT("CM", "Lantern4", "*tink* *tink* ... There! A crystal lantern. Hang it on your belt; it lights itself when the sun goes down."));
		return;
	}
	// v0.7.1: no word of the lantern until the hero has tried to buy one (the shop's sold-out row starts it).
	if (LanternStage == 0) { return; }
	Lines.Add(FText::Format(NSLOCTEXT("CM", "Lantern5", "Still after that lantern? You've got {0} of the {1} Crystal Shards I need."), FText::AsNumber(Shards), FText::AsNumber(ShardsForLantern)));
}

void ACMHero::SetupLantern()
{
	if (!HasLantern() || LanternPivot || !Torso) return;
	// Hangs from the belt on the right hip (the pouch is on the left).
	LanternPivot = NewObject<USceneComponent>(this, TEXT("LanternPivot"));
	LanternPivot->SetupAttachment(Torso);
	LanternPivot->SetRelativeLocation(FVector(2.f, 31.f, 22.f)); // on the belt at the right hip
	LanternPivot->RegisterComponent();
	FCMVoxelGrid G(5, 5, 9);
	G.Box(2, 2, 8, 2, 2, 8, CMPal::LeatherDark);            // strap
	G.Box(1, 1, 7, 3, 3, 7, CMPal::Steel);                  // cap
	G.Box(1, 1, 1, 3, 3, 6, CMPal::Gold);                   // glow inside
	for (int32 Z = 1; Z <= 6; ++Z) { G.Set(0, 0, Z, CMPal::SteelShade); G.Set(4, 0, Z, CMPal::SteelShade); G.Set(0, 4, Z, CMPal::SteelShade); G.Set(4, 4, Z, CMPal::SteelShade); }
	G.Box(0, 0, 0, 4, 4, 0, CMPal::SteelShade);             // base
	G.Box(0, 0, 6, 4, 4, 6, CMPal::Steel);
	LanternMesh = NewObject<UProceduralMeshComponent>(this, TEXT("LanternMesh"));
	LanternMesh->SetupAttachment(LanternPivot);
	LanternMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	LanternMesh->RegisterComponent();
	CMVoxelMesher::BuildSection(LanternMesh, 0, G, 2.6f, FVector(-2.5f * 2.6f, -2.5f * 2.6f, -9.f * 2.6f), false, BodyMaterial);
	LanternLight = NewObject<UPointLightComponent>(this, TEXT("LanternLight"));
	LanternLight->SetupAttachment(LanternMesh);
	LanternLight->SetRelativeLocation(FVector(0, 0, -12.f));
	LanternLight->SetLightColor(FLinearColor(1.f, 0.72f, 0.42f));
	LanternLight->SetAttenuationRadius(600.f);
	LanternLight->SetSourceRadius(4.f);
	LanternLight->SetCastShadows(false);
	LanternLight->SetIntensityUnits(ELightUnits::Candelas);
	LanternLight->SetIntensity(0.f);
	LanternLight->RegisterComponent();
	LanternPrevVel = GetVelocity();
}

void ACMHero::TickLantern(float Dt)
{
	if (!LanternPivot) { SetupLantern(); if (!LanternPivot) return; }
	Dt = FMath::Clamp(Dt, 0.001f, 0.05f);
	// Swing: a damped pendulum pushed by the hero's acceleration (in the body's frame) and turns.
	const FVector Vel = GetVelocity();
	const FVector Acc = (Vel - LanternPrevVel) / Dt;
	LanternPrevVel = Vel;
	const FVector LocalAcc = BodyRoot->GetComponentQuat().UnrotateVector(Acc);
	const float W = 2.f * PI * 1.6f;
	const FVector2D Push(-LocalAcc.X * 0.012f, -LocalAcc.Y * 0.012f);
	const FVector2D A = (Push - LanternSwing) * W * W - LanternSwingV * 2.f * 0.18f * W;
	LanternSwingV += A * Dt;
	LanternSwing += LanternSwingV * Dt;
	LanternSwing.X = FMath::Clamp(LanternSwing.X, -40.f, 40.f);
	LanternSwing.Y = FMath::Clamp(LanternSwing.Y, -40.f, 40.f);
	// Undo the torso's own tilt so the lantern keeps hanging down.
	const FRotator TorsoRel = Torso->GetRelativeRotation();
	LanternPivot->SetRelativeRotation(FRotator(-TorsoRel.Pitch + LanternSwing.X, 0.f, -TorsoRel.Roll - LanternSwing.Y));
	// Lit from dusk to dawn. v0.8: a steady light (a flickering one pulsed the stone and grass all around the
	// hero several times a second, which read as shimmer).
	const float H = ACMDayNight::GetHour(this);
	const bool bOn = H >= 18.5f || H < 5.75f || ACMTunnel::IsInside(this, GetActorLocation()); // and in the dark of the gate tunnel
	LanternGlow = FMath::FInterpConstantTo(LanternGlow, bOn ? 1.f : 0.f, Dt, 0.8f);
	LanternLight->SetIntensity(LanternGlow * 9.f * 0.9f);
	LanternLight->SetVisibility(LanternGlow > 0.01f);
}

void ACMHero::OnContext(const FInputActionValue& V)
{
	// A is the interact button only (potions moved to D-pad up / Q).
	OnInteract(V);
}

void ACMHero::OnZoom(const FInputActionValue& V)
{
	CameraDistance = FMath::Clamp(CameraDistance - V.Get<float>() * 300.f, 2000.f, 7000.f);
}

// ---------------------------------------------------------------------------------------------
// Combat
// ---------------------------------------------------------------------------------------------

FVector ACMHero::FacingVector() const
{
	return FRotator(0, BodyYaw, 0).Vector();
}

void ACMHero::StartSwing()
{
	SwingTime = 0.f;
	bSwingHitApplied = false;
	SwingSide = -SwingSide;
	SwingVictims.Reset();
	// The dagger whistles lighter and higher than a sword.
	CMSfx::Play(this, Equipped[(int32)ECMEquipSlot::Weapon] == TEXT("Dagger") ? FName(TEXT("SwingLight")) : FName(TEXT("Swing")), 0.7f);
}

void ACMHero::ApplySwingHits()
{
	const FVector Facing = FacingVector();
	const FVector Center = GetActorLocation() + Facing * SwingReach * 0.5f;
	for (TActorIterator<ACMArea> It(GetWorld()); It; ++It) { if (It->CutGrass(Center, SwingReach * 0.55f) > 0) { CMSfx::PlayAt(this, TEXT("GrassCut"), Center, 0.6f); } }
	for (TActorIterator<ACMShardCluster> It(GetWorld()); It; ++It)
	{
		if (!It->IsGathered() && FVector::Dist2D(It->GetActorLocation(), Center) < SwingReach * 0.7f) { It->Gather(this); }
	}
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HeroSwing), false, this);
	GetWorld()->OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(SwingReach), Params);

	bool bHitAny = false;
	for (const FOverlapResult& O : Overlaps)
	{
		ACMEnemy* Enemy = Cast<ACMEnemy>(O.GetActor());
		if (!Enemy || Enemy->IsDead() || SwingVictims.Contains(Enemy)) continue;
		const FVector To = (Enemy->GetActorLocation() - GetActorLocation());
		if (To.Size2D() > 80.f && FVector::DotProduct(To.GetSafeNormal2D(), Facing) < 0.25f) continue;
		SwingVictims.Add(Enemy);
		FCMHit Hit;
		Hit.Damage = GetAttackPower() * FMath::FRandRange(0.9f, 1.1f);
		Hit.Source = this;
		Hit.Direction = To.GetSafeNormal2D();
		Hit.Knockback = 650.f;
		const ECMHitResult R = Enemy->ReceiveHit(Hit);
		bHitAny |= (R == ECMHitResult::Damaged || R == ECMHitResult::Killed);
	}
	if (bHitAny) { HitStop(0.06f); }
}

void ACMHero::ReleaseCharge(int32 Stage)
{
	// A full 360-degree spin: the more charge, the wider the circle it hits.
	SpinTime = 0.f;
	SpinStage = FMath::Clamp(Stage, 1, 3);
	SpinStartYaw = BodyYaw;
	SpinVictims.Reset();
	SwingTime = -1.f;
	const float Radius = SpinRadius();
	const FVector Feet = FeetLocation();
	for (TActorIterator<ACMArea> It(GetWorld()); It; ++It) { if (It->CutGrass(GetActorLocation(), Radius) > 0) { CMSfx::PlayAt(this, TEXT("GrassCut"), GetActorLocation(), 0.7f); } }
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
	{
		// A ring of blade light sweeping out to the edge of the spin.
		const int32 N = 10 + 4 * SpinStage; // a few sparks flung off the blade; the swoosh does the rest
		for (int32 I = 0; I < N; ++I)
		{
			const float A = 2.f * PI * (I + FMath::FRand()) / N;
			const FVector Dir(FMath::Cos(A), FMath::Sin(A), 0.f);
			FCMVoxelParticle P;
			P.Location = Feet + Dir * 50.f + FVector(0, 0, 60.f);
			P.Velocity = Dir * (Radius - 50.f) / 0.3f;
			P.Color = I % 3 ? FLinearColor(0.55f, 0.92f, 1.f) : FLinearColor(1.f, 1.f, 1.f);
			P.Size = 7.f + SpinStage * 1.5f; P.Life = 0.32f; P.Gravity = 0.f; P.Drag = 2.5f; P.Glow = 3.f; P.GlowDecay = 8.f;
			FX->Add(P);
		}
	}
	Flash(0.6f, FLinearColor(0.5f, 0.9f, 1.f));
	CMSfx::Play(this, TEXT("Spin"), 0.85f, 0.95f + 0.08f * Stage);
	CMSfx::Play(this, TEXT("ChargeRelease"), 0.45f, 0.9f + 0.1f * Stage);
	UE_LOG(LogCrystal, Log, TEXT("Spin attack: stage %d, radius %.0f"), SpinStage, Radius);
}

float ACMHero::SpinRadius() const
{
	return 150.f + 75.f * SpinStage;
}

void ACMHero::UpdateSpin(float DeltaSeconds)
{
	if (SpinTime < 0.f) return;
	SpinTime += DeltaSeconds;
	const float T = FMath::Clamp(SpinTime / SpinDuration, 0.f, 1.f);
	const float Ease = 1.f - FMath::Square(1.f - T);
	BodyYaw = SpinStartYaw + 360.f * Ease;
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
	// Hit whatever the blade has swept past so far.
	const float Radius = SpinRadius();
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(HeroSpin), false, this);
	GetWorld()->OverlapMultiByObjectType(Overlaps, GetActorLocation(), FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Radius), Params);
	bool bHitAny = false;
	for (const FOverlapResult& O : Overlaps)
	{
		ACMEnemy* Enemy = Cast<ACMEnemy>(O.GetActor());
		if (!Enemy || Enemy->IsDead() || SpinVictims.Contains(Enemy)) continue;
		const FVector To = Enemy->GetActorLocation() - GetActorLocation();
		const float Ang = FMath::Fmod(FMath::RadiansToDegrees(FMath::Atan2(To.Y, To.X)) - SpinStartYaw + 720.f, 360.f);
		if (Ang > 360.f * Ease + 20.f && T < 1.f) continue; // not reached yet
		SpinVictims.Add(Enemy);
		FCMHit Hit;
		Hit.Damage = GetAttackPower() * (1.f + SpinStage * 0.9f) * FMath::FRandRange(0.95f, 1.05f);
		Hit.Source = this;
		Hit.Direction = To.GetSafeNormal2D();
		Hit.Knockback = 500.f + SpinStage * 200.f;
		Hit.ChargeLevel = SpinStage;
		const ECMHitResult R = Enemy->ReceiveHit(Hit);
		bHitAny |= (R == ECMHitResult::Damaged || R == ECMHitResult::Killed);
	}
	if (bHitAny) { CMSfx::Play(this, TEXT("Hit"), 0.6f); }
	SwooshHead = SpinStartYaw + 360.f * Ease;
	SwooshArc = FMath::Min(360.f * Ease, 250.f);
	DrawSwoosh(SwooshHead, SwooshArc, Radius, 0.85f);
	if (T >= 1.f) { SpinTime = -1.f; SwooshFade = 0.f; }
}

void ACMHero::DrawSwoosh(float HeadYaw, float Arc, float Radius, float Alpha)
{
	if (!Swoosh)
	{
		Swoosh = NewObject<UProceduralMeshComponent>(this, TEXT("Swoosh"));
		Swoosh->SetupAttachment(RootComponent);
		Swoosh->SetUsingAbsoluteRotation(true);
		Swoosh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Swoosh->SetCastShadow(false);
		Swoosh->RegisterComponent();
		if (SwooshBase) { SwooshMat = UMaterialInstanceDynamic::Create(SwooshBase, this); }
	}
	Swoosh->SetWorldRotation(FRotator::ZeroRotator);
	Swoosh->SetVisibility(Arc > 1.f && Alpha > 0.01f);
	if (Arc <= 1.f || Alpha <= 0.01f) return;
	// A flat band from just outside the hero to the edge of the spin at blade height, plus a short
	// upright lip along its outer edge, brightest at the head and fading to nothing at the tail.
	const int32 N = FMath::Max(4, FMath::RoundToInt(Arc / 8.f));
	const float Inner = 45.f, Outer = FMath::Max(Radius * 0.92f, 90.f);
	const float Z = -GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 62.f;
	TArray<FVector> V; TArray<int32> Tri; TArray<FVector> Nrm; TArray<FVector2D> UV; TArray<FLinearColor> Col; TArray<FProcMeshTangent> Tan;
	for (int32 I = 0; I <= N; ++I)
	{
		const float K = (float)I / N; // 0 tail .. 1 head
		const float A = FMath::DegreesToRadians(HeadYaw - Arc * (1.f - K));
		const FVector D(FMath::Cos(A), FMath::Sin(A), 0.f);
		const float Fa = FMath::Pow(K, 1.6f) * Alpha;
		const float R0 = FMath::Lerp(Outer * 0.75f, Inner, K); // the band widens toward the head
		V.Add(D * R0 + FVector(0, 0, Z));               Col.Add(FLinearColor(0.35f, 0.75f, 1.f, Fa * 0.15f));
		V.Add(D * Outer + FVector(0, 0, Z + 4.f));      Col.Add(FLinearColor(0.7f, 0.93f, 1.f, Fa * 0.8f));
		V.Add(D * Outer + FVector(0, 0, Z + 4.f + 26.f * K)); Col.Add(FLinearColor(0.6f, 0.92f, 1.f, Fa * 0.35f));
		for (int32 J = 0; J < 3; ++J) { Nrm.Add(FVector::UpVector); UV.Add(FVector2D(K, J * 0.5f)); }
		if (I > 0)
		{
			const int32 B = (I - 1) * 3, C = I * 3;
			Tri.Append({ B, C, B + 1, B + 1, C, C + 1 });
			Tri.Append({ B + 1, C + 1, B + 2, B + 2, C + 1, C + 2 });
		}
	}
	Swoosh->CreateMeshSection_LinearColor(0, V, Tri, Nrm, UV, Col, Tan, false);
	// Bright enough to read against sunlit grass, gentler at night when the eye has adapted.
	if (SwooshMat) { Swoosh->SetMaterial(0, SwooshMat); SwooshMat->SetScalarParameterValue(TEXT("Glow"), FMath::Lerp(7.f, 2.2f, ACMDayNight::GetNight(this))); }
}

void ACMHero::UpdateSwoosh(float DeltaSeconds)
{
	if (SwooshFade < 0.f) return;
	// After the spin the ribbon's tail catches up with its head as it fades.
	SwooshFade += DeltaSeconds / 0.22f;
	if (SwooshFade >= 1.f) { SwooshFade = -1.f; if (Swoosh) { Swoosh->SetVisibility(false); } return; }
	DrawSwoosh(SwooshHead + 40.f * SwooshFade, SwooshArc * (1.f - SwooshFade), SpinRadius(), 0.85f * (1.f - SwooshFade));
}

void ACMHero::ChargeBurst()
{
	// A charge stage is reached: a flash of motes and a pulse in the ring at the feet.
	if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
	{
		const FVector Feet = FeetLocation();
		for (int32 I = 0; I < 16; ++I)
		{
			const float A = 2.f * PI * I / 16;
			FCMVoxelParticle P;
			P.Location = Feet + FVector(FMath::Cos(A), FMath::Sin(A), 0) * 30.f + FVector(0, 0, 8.f);
			P.Velocity = FVector(FMath::Cos(A), FMath::Sin(A), 0) * 260.f + FVector(0, 0, 60.f);
			P.Color = FLinearColor(0.6f, 0.95f, 1.f); P.Size = 6.f; P.Life = 0.35f; P.Gravity = 0.f; P.Drag = 4.f; P.Glow = 3.f;
			FX->Add(P);
		}
	}
}

void ACMHero::ChargeMotes(float DeltaSeconds)
{
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	if (!FX) return;
	const float K = FMath::Clamp(ChargeProgress / 3.f, 0.f, 1.f);
	const FVector Feet = FeetLocation();
	// Motes drifting in toward the blade.
	ChargeMoteAcc += DeltaSeconds * (10.f + 30.f * K);
	while (ChargeMoteAcc >= 1.f)
	{
		ChargeMoteAcc -= 1.f;
		const FVector Target = Sword ? Sword->GetComponentLocation() : GetActorLocation();
		const FVector From = Target + FMath::VRand() * FMath::FRandRange(70.f, 120.f);
		FCMVoxelParticle P;
		P.Location = From; P.Velocity = (Target - From) / 0.35f;
		P.Color = FLinearColor::LerpUsingHSV(FLinearColor(0.5f, 0.85f, 1.f), FLinearColor(1.f, 1.f, 1.f), K);
		P.Size = 3.5f + 2.f * K; P.Life = 0.35f; P.Gravity = 0.f; P.Glow = 2.f + 2.f * K; P.GlowDecay = 2.f;
		FX->Add(P);
	}
	// A glowing ring at the feet that grows with the charge (and shows how far the spin will reach).
	ChargeRingAcc += DeltaSeconds * 40.f;
	const float Radius = 150.f + 75.f * FMath::Clamp(ChargeProgress, 1.f, 3.f);
	while (ChargeRingAcc >= 1.f)
	{
		ChargeRingAcc -= 1.f;
		const float A = FMath::FRand() * 2.f * PI;
		FCMVoxelParticle P;
		P.Location = Feet + FVector(FMath::Cos(A), FMath::Sin(A), 0) * Radius * FMath::Lerp(0.35f, 1.f, FMath::Frac(ChargeProgress) * 0.5f + 0.5f * (ChargeProgress >= 1.f)) + FVector(0, 0, 6.f);
		P.Velocity = FVector(0, 0, 25.f);
		P.Color = ChargeProgress >= 1.f ? FLinearColor(0.5f, 0.9f, 1.f) : FLinearColor(0.4f, 0.6f, 0.8f);
		P.Size = 5.f; P.Life = 0.3f; P.Gravity = 0.f; P.Glow = ChargeProgress >= 1.f ? 2.5f : 0.8f; P.GlowDecay = 3.f;
		FX->Add(P);
	}
}

void ACMHero::HitStop(float RealSeconds)
{
	UGameplayStatics::SetGlobalTimeDilation(this, 0.05f);
	FTimerHandle H;
	TWeakObjectPtr<ACMHero> Self(this);
	GetWorldTimerManager().SetTimer(H, [Self]()
	{
		if (Self.IsValid()) { UGameplayStatics::SetGlobalTimeDilation(Self.Get(), 1.f); }
	}, RealSeconds * 0.05f, false);
}

bool ACMHero::IsBlocking() const
{
	return bBlockHeld && !bDead && DodgeTime < 0.f && SwingTime < 0.f && !IsInDialogue() && !bCutsceneLock && SlipStage == 0
		&& CMItems::Find(Equipped[(int32)ECMEquipSlot::Shield]) != nullptr;
}

void ACMHero::OnBlockPressed(const FInputActionValue&) { bBlockHeld = true; }
void ACMHero::OnBlockReleased(const FInputActionValue&) { bBlockHeld = false; }

void ACMHero::CMBlock(float Seconds)
{
	bBlockHeld = true;
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this]() { bBlockHeld = false; }), FMath::Max(0.05f, Seconds), false);
}

ECMHitResult ACMHero::ReceiveHit(const FCMHit& Hit)
{
	NudgeAwake(TEXT("hit"));
#if !UE_BUILD_SHIPPING
	if (const UCMGameInstance* DevGI = GetGameInstance<UCMGameInstance>(); DevGI && DevGI->bDevGod) { return ECMHitResult::Ignored; } // Options > Dev > Invincible
#endif
	// Shield block: a hit from the front (within about 70 degrees) loses the shield's share of
	// its damage and most of its push. Heavy blows (a goring boar, a slam) still shove you back a bit.
	const FCMItemDef* Shield = CMItems::Find(Equipped[(int32)ECMEquipSlot::Shield]);
	if (Shield && IsBlocking() && !IsInvulnerable())
	{
		FVector From = -Hit.Direction.GetSafeNormal2D();
		if (From.IsNearlyZero() && Hit.Source) { From = (Hit.Source->GetActorLocation() - GetActorLocation()).GetSafeNormal2D(); }
		// Each block costs stamina; with none left the guard breaks and the hit lands in full.
		if (FVector::DotProduct(From, FacingVector()) > 0.34f && UseStamina(BlockStamina))
		{
			FCMHit Blocked = Hit;
			Blocked.Damage = Hit.Damage * (1.f - Shield->BlockPct);
			Blocked.Knockback = Hit.bHeavy ? Hit.Knockback * 0.6f : Hit.Knockback * 0.1f;
			bLastHitBlocked = true;
			if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
			{
				const FVector P = GetActorLocation() + FacingVector() * 34.f + FVector(0, 0, 8.f);
				for (int32 I = 0; I < 14; ++I)
				{
					FCMVoxelParticle Pt;
					Pt.Location = P + FMath::VRand() * 4.f;
					Pt.Velocity = (FacingVector() * 0.6f + FMath::VRand()).GetSafeNormal() * FMath::FRandRange(260.f, 520.f) + FVector(0, 0, 160.f);
					Pt.Color = I % 3 == 0 ? FLinearColor(1.f, 1.f, 0.85f) : FLinearColor(1.f, 0.75f, 0.25f);
					Pt.Size = FMath::FRandRange(2.5f, 4.5f);
					Pt.Life = FMath::FRandRange(0.18f, 0.35f);
					Pt.Gravity = 900.f;
					Pt.Glow = 6.f; Pt.GlowDecay = 10.f;
					FX->Add(Pt);
				}
				// A quick ring of light bursting out flat from the shield face.
				const FVector F = FacingVector();
				const FVector R = FVector::CrossProduct(F, FVector::UpVector);
				for (int32 I = 0; I < 20; ++I)
				{
					const float A = 2.f * PI * I / 20;
					const FVector Dir = R * FMath::Cos(A) + FVector::UpVector * FMath::Sin(A);
					FCMVoxelParticle Pt;
					Pt.Location = P + Dir * 8.f;
					Pt.Velocity = Dir * 330.f + F * 60.f;
					Pt.Color = FLinearColor(1.f, 0.95f, 0.8f);
					Pt.Size = 3.5f; Pt.Life = 0.22f; Pt.Gravity = 0.f; Pt.Drag = 6.f; Pt.Glow = 4.f; Pt.GlowDecay = 12.f;
					FX->Add(Pt);
				}
			}
			BlockFlash = 1.f;
			AddCameraShake(0.25f, 0.12f);
			CMSfx::Play(this, TEXT("Block"), 0.6f);
			CMSfx::Play(this, TEXT("Thud"), 0.8f);
			const float Before = Health;
			const ECMHitResult R = Super::ReceiveHit(Blocked);
			UE_LOG(LogCrystal, Verbose, TEXT("Block: %s hit for %.1f, blocked to %.1f, HP %.1f -> %.1f"), *Shield->Id.ToString(), Hit.Damage, Blocked.Damage, Before, Health);
			Flash(0.6f, FLinearColor(1.f, 0.85f, 0.5f));
			return R;
		}
	}
	bLastHitBlocked = false;
	const float HPBefore = Health;
	const ECMHitResult R = Super::ReceiveHit(Hit);
	if (R == ECMHitResult::Damaged || R == ECMHitResult::Killed)
	{
		UE_LOG(LogCrystal, Verbose, TEXT("Hurt: hit for %.1f, HP %.1f -> %.1f"), Hit.Damage, HPBefore, Health);
		CMSfx::Play(this, TEXT("Hit"), 0.6f);
		if (R == ECMHitResult::Damaged) { CMSfx::Play(this, TEXT("HeroHurt"), 0.55f); }
		if (Hit.Damage >= 8.f) { CMSfx::DuckMusic(this, 0.55f, 0.5f); }
	}
	if (R == ECMHitResult::Damaged)
	{
		bAttackHeld = false;
		ChargeProgress = 0.f;
		Flash(1.f, FLinearColor(1.f, 0.3f, 0.3f));
		HurtFrom = (-Hit.Direction).GetSafeNormal2D();
		StartAct(ActHurt, 0.34f);
		if (ACMPuppy* P = ACMPuppy::Get(GetWorld()))
		{
			if (Health < MaxHealth * 0.25f) { P->React(TEXT("Whimper"), 25.f, TEXT("hero low on HP")); }
			else if (HPBefore - Health >= MaxHealth * 0.25f) { P->React(TEXT("Cower"), 20.f, TEXT("hero badly hurt")); }
		}
	}
	return R;
}

int32 ACMHero::XPToNextLevel() const
{
	return FMath::RoundToInt(20.f * FMath::Pow((float)Level, 1.6f));
}

ACMHero::FAbilityStatus ACMHero::GetAbilityStatus(FName Ability) const
{
	FAbilityStatus S;
	const bool bFree = !bDead && !IsInDialogue();
	if (Ability == TEXT("Sword"))
	{
		S.bKnown = true;
		S.bUsable = bFree;
		S.Cooldown = SwingTime >= 0.f ? 1.f - FMath::Clamp(SwingTime / SwingDuration, 0.f, 1.f) : 0.f;
	}
	else if (Ability == TEXT("Bow"))
	{
		S.bKnown = true;
		S.Count = Arrows;
		S.bUsable = bFree && Arrows > 0;
		S.Cooldown = BowCooldown / BowCooldownTime;
	}
	else if (Ability == TEXT("Fire"))
	{
		S.bKnown = true;
		S.bUsable = bFree && MP >= FireCost;
		S.Cooldown = FireCooldown / FireCooldownTime;
	}
	else if (Ability == TEXT("Dodge"))
	{
		S.bKnown = true;
		S.bUsable = bFree && DodgeTime < 0.f;
		S.Cooldown = FMath::Clamp(DodgeCooldown / 0.25f, 0.f, 1.f);
	}
	else if (Ability == TEXT("Interact"))
	{
		S.bKnown = true;
		S.bUsable = !bDead && (IsInDialogue() || InteractTarget.IsValid());
	}
	else if (Ability == TEXT("Potion"))
	{
		S.bKnown = true;
		S.Count = Potions;
		S.bUsable = bFree && Potions > 0 && Health < MaxHealth;
	}
	else if (Ability == TEXT("Herb"))
	{
		S.bKnown = true;
		S.Count = Herbs;
		S.bUsable = bFree && Herbs > 0 && MP < MaxMP;
	}
	else if (Ability == TEXT("Boots"))
	{
		S.bKnown = bHasBoots;
		S.bUsable = bFree && bHasBoots && Stamina >= JumpStamina;
	}
	return S;
}

bool ACMHero::EnemyNear(float Radius) const
{
	for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead() && FVector::DistSquared2D(It->GetActorLocation(), GetActorLocation()) < Radius * Radius) return true;
	}
	return false;
}

bool ACMHero::UseStamina(float Amount)
{
	if (Stamina + 0.01f < Amount) return false;
	Stamina = FMath::Max(0.f, Stamina - Amount);
	StaminaRegenDelay = 0.9f;
	return true;
}

void ACMHero::ApplyLevelChoice(int32 Choice)
{
	if (PendingLevelUps <= 0) return;
	--PendingLevelUps;
	switch (Choice)
	{
	case 0: Attack += 2.f; break;
	case 1: DefenseBonus += 1; break;
	case 2: MaxHealth += 10.f; Health = FMath::Min(MaxHealth, Health + 10.f); break;
	case 3: MaxMP += 6.f; MP = FMath::Min(MaxMP, MP + 6.f); break;
	default: MaxStamina += 6.f; Stamina = MaxStamina; break;
	}
	UE_LOG(LogCrystal, Log, TEXT("Level choice %d: ATK %.0f DEF+%d HP %.0f MP %.0f ST %.0f (%d left)"), Choice, Attack, DefenseBonus, MaxHealth, MaxMP, MaxStamina, PendingLevelUps);
	CMSfx::Play(this, TEXT("LevelChoice"), 0.6f, 1.f, 0.f);
	Flash(0.6f, FLinearColor(1.f, 0.9f, 0.4f));
}

const TArray<FName>& ACMHero::BindableAbilities()
{
	static const TArray<FName> L = { TEXT("Sword"), TEXT("Bow"), TEXT("Fire"), TEXT("Potion"), TEXT("Herb"), TEXT("Boots") };
	return L;
}

FString ACMHero::BindButtonName(int32 Slot, bool bPad)
{
	static const TCHAR* Pad[NumBinds] = { TEXT("Y"), TEXT("X"), TEXT("B"), TEXT("Up"), TEXT("Right"), TEXT("Down"), TEXT("Left") };
	static const TCHAR* Keys[NumBinds] = { TEXT("J"), TEXT("K"), TEXT("L"), TEXT("1"), TEXT("2"), TEXT("3"), TEXT("4") };
	return (Slot >= 0 && Slot < NumBinds) ? (bPad ? Pad[Slot] : Keys[Slot]) : FString();
}

int32 ACMHero::FindBinding(FName Ability) const
{
	for (int32 I = 0; I < NumBinds; ++I) { if (Binds[I] == Ability) return I; }
	return -1;
}

static TAutoConsoleVariable<float> CVarHairFreq(TEXT("cm.Hair.Freq"), 4.f, TEXT("v0.7.8: the crown hair spring's frequency (Hz; read when the body is built; was 3.2)."));
static TAutoConsoleVariable<float> CVarHairDamp(TEXT("cm.Hair.Damp"), 0.85f, TEXT("v0.7.8: the crown hair spring's damping (1 = no overshoot; was 0.3, a jelly wobble)."));
static TAutoConsoleVariable<float> CVarHairMaxDeg(TEXT("cm.Hair.MaxDeg"), 7.f, TEXT("v0.7.8: the most the crown hair tilts (degrees; was 18)."));
static TAutoConsoleVariable<int32> CVarCameraCollide(TEXT("cm.Camera.Collide"), 1, TEXT("v0.7.8: pull the camera in front of walls, cliffs and buildings that would hide the hero (0 = off)."));

void ACMHero::UpdateCameraCollision(float DeltaSeconds)
{
	const float Want = ZoomArmLen > 0.f ? ZoomArmLen : CameraArm->TargetArmLength;
	if (CollideArmLen < 0.f) { CollideArmLen = Want; }
	float Clear = Want, Lift = 0.f;
	const ACMArea* Area = nullptr;
	Area = ACMArea::Current(this);
	if (CVarCameraCollide.GetValueOnGameThread() != 0 && Area)
	{
		const FVector Pivot = CameraArm->GetComponentLocation();
		const float Radius = 16.f, Start = 40.f;
		const int32 InHouse = Area->HouseAt(GetActorLocation());
		const FCMTileMap& Map = Area->GetMap();
		// How far the camera can be along the arm at this pitch: a sphere swept from just behind
		// the hero's head out to where the camera wants to be; the first wall, cliff, big rock,
		// building or tunnel in the way decides.
		auto ClearAt = [&](float Pitch) -> float
		{
			const FVector Back = -FRotator(Pitch, CameraYaw, 0.f).Vector();
			FCollisionQueryParams Q(SCENE_QUERY_STAT(CMCameraCollide), false, this);
			TArray<FHitResult> Hits;
			GetWorld()->SweepMultiByObjectType(Hits, Pivot + Back * Start, Pivot + Back * Want, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(Radius), Q);
			for (const FHitResult& H : Hits)
			{
				if (!H.bBlockingHit || H.bStartPenetrating) continue;
				const AActor* HitOwner = H.GetActor();
				bool bSolid = false;
				if (HitOwner && HitOwner != Area && HitOwner->GetClass()->GetName().Contains(TEXT("Tunnel"))) { bSolid = true; }
				else if (HitOwner == Area)
				{
					// Judged by the tile just inside the surface: cliffs, rock, town walls and houses
					// count; fences, posts, trees and the like don't.
					const FVector In = H.ImpactPoint - H.ImpactNormal * 12.f;
					const FIntPoint T = Area->WorldToTile(In);
					const int32 House = Area->HouseAt(In);
					if (House >= 0) { bSolid = House != InHouse; } // the house he is inside opens up instead
					else
					{
						const TCHAR C = Map.TerrainAt(T.X, T.Y);
						bSolid = C == 'R' || C == 'C' || C == 'Q' || C == 'M' || C == 'N';
						// Raised ground above his level (a step he stands below) counts too.
						const float GroundZ = Area->GetActorLocation().Z + Map.HeightAt(T.X, T.Y) * CMWorld::LevelHeight;
						bSolid |= C != 'F' && C != 'T' && C != 'E' && In.Z < GroundZ - 5.f && GroundZ > GetActorLocation().Z;
					}
				}
				if (bSolid) { return FMath::Max(Start, H.Distance + Start - 4.f); } // hits come sorted
			}
			return Want;
		};
		// First try tilting the camera up over the obstacle (a steeper, more top-down look keeps
		// most of the distance); only what tilting can't clear pulls the camera in.
		Clear = ClearAt(CameraPitch);
		if (Clear < Want * 0.7f)
		{
			float BestClear = Clear;
			for (float L = 10.f; L <= 58.f; L += 8.f)
			{
				const float Pt = FMath::Max(-87.f, CameraPitch - L);
				const float C = ClearAt(Pt);
				if (C > BestClear + 20.f) { BestClear = C; Lift = CameraPitch - Pt; }
				if (C >= Want * 0.7f) break;
			}
			Clear = BestClear;
		}
		Clear = FMath::Max(Clear, 90.f); // never into the hero himself
	}
	// Tilt and pull in fast, ease back out slowly; hysteresis against jitter when skimming a wall.
	CamLift = Lift > CamLift ? FMath::FInterpTo(CamLift, Lift, DeltaSeconds, 14.f) : FMath::FInterpTo(CamLift, Lift, DeltaSeconds, 4.f);
	if (CamLift > 0.05f) { CameraArm->SetRelativeRotation(FRotator(CameraPitch - CamLift, CameraYaw, 0)); }
	// In fast (never behind the wall), out slowly; a little hysteresis against skimming jitter.
	if (Clear < CollideArmLen) { CollideArmLen = Clear; }
	else if (Clear > CollideArmLen + 12.f) { CollideArmLen = FMath::FInterpTo(CollideArmLen, Clear, DeltaSeconds, 5.f); }
	CollideArmLen = FMath::Min(CollideArmLen, Want);
	CameraArm->TargetArmLength = CollideArmLen;
}

void ACMHero::BindAbility(FName Ability, int32 Slot)
{
	if (Slot < 0 || Slot >= NumBinds) return;
	const int32 Old = FindBinding(Ability);
	if (Old == Slot) return;
	const FName Displaced = Binds[Slot];
	Binds[Slot] = Ability;
	if (Old >= 0) { Binds[Old] = Displaced; }
	UE_LOG(LogCrystal, Log, TEXT("Bind: %s -> %s"), *Ability.ToString(), *BindButtonName(Slot, true));
}

void ACMHero::SetDefaultBinds()
{
	for (FName& B : Binds) { B = NAME_None; }
	Binds[BindY] = TEXT("Sword");
	Binds[BindX] = TEXT("Bow");
	Binds[BindB] = TEXT("Fire");
	Binds[BindDUp] = TEXT("Potion");
	Binds[BindDRight] = TEXT("Herb");
}

void ACMHero::GiveBoots()
{
	// Owned, not equipped: the player puts them on a button in Menu > Equipment. Space (keyboard)
	// jumps whenever the boots are owned. A binding an older save already has is left as it is.
	bHasBoots = true;
}

void ACMHero::OnSlot(int32 Slot, bool bPressed)
{
	if (bPressed && NudgeAwake(TEXT("tool"))) return;
	if (Slot < 0 || Slot >= NumBinds) return;
	if (bCutsceneLock) { if (bPressed) { bSkipCutscene = true; } return; }
	const FName A = Binds[Slot];
	const FInputActionValue V(true);
	if (A == TEXT("Sword")) { if (bPressed) { OnAttackPressed(V); } else { OnAttackReleased(V); } return; }
	if (!bPressed) return;
	if (A == TEXT("Bow")) { OnBow(V); }
	else if (A == TEXT("Fire")) { OnFireSpell(V); }
	else if (A == TEXT("Potion")) { OnPotion(V); }
	else if (A == TEXT("Herb")) { OnHerb(V); }
	else if (A == TEXT("Boots")) { OnJumpPressed(V); }
}

void ACMHero::AddXP(int32 Amount)
{
	XP += Amount;
	TotalXP += Amount;
	while (XP >= XPToNextLevel())
	{
		XP -= XPToNextLevel();
		++Level;
		// The player picks what to raise (ApplyLevelChoice, opened from Tick when it is calm).
		++PendingLevelUps;
		ChargeSpeed += 0.06f;
		Health = MaxHealth;
		MP = MaxMP;
		Flash(1.f, FLinearColor(1.f, 0.9f, 0.4f));
		CMSfx::Play(this, TEXT("LevelUp"), 0.7f, 1.f, 0.f);
		if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>())
		{
			GM->ShowMessage(FText::Format(NSLOCTEXT("CM", "LevelUp", "Level up! Now level {0}"), Level));
		}
	}
}

void ACMHero::Die(const FCMHit& Hit)
{
	Super::Die(Hit);
	bAttackHeld = false;
	OnceBase = NAME_None; ReqOver = NAME_None;
	UE_LOG(LogCrystal, Log, TEXT("Clip trigger: Death %s (defeat)"), (bClipsEnabled && HasClip(TEXT("Death"))) ? TEXT("played on base") : TEXT("absent"));
	if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->React(TEXT("Whimper"), 0.f, TEXT("hero down")); }
	CMSfx::Play(this, TEXT("HeroDeath"), 0.8f, 1.f, 0.f);
	CMSfx::DuckMusic(this, 0.3f, 2.5f);
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>()) { GM->OnHeroDied(this); }
}

void ACMHero::CMDie()
{
	if (bDead) return;
	FCMHit H; H.Damage = 9999.f; H.Source = this; H.Direction = FVector::ForwardVector;
	Health = 0.f;
	Die(H);
}

void ACMHero::Revive(const FVector& Location)
{
	bDead = false;
	Health = MaxHealth;
	MP = MaxMP;
	BodyRoot->SetRelativeScale3D(FVector(HeroScale));
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
	BodyRoot->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	ActKind = 0; ActTime = -1.f;
	if (BodyMaterial) { BodyMaterial->SetScalarParameterValue(TEXT("Flash"), 0.f); }
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	LastHitTime = GetWorld()->GetTimeSeconds() + 1.f; // grace period
}

// ---------------------------------------------------------------------------------------------
// Tick
// ---------------------------------------------------------------------------------------------

void ACMHero::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
#if !UE_BUILD_SHIPPING
	// Options > Dev.
	if (const UCMGameInstance* DevGI = GetGameInstance<UCMGameInstance>())
	{
		if (DevGI->bDevGod) { Health = MaxHealth; }
		if (DevGI->bDevInfiniteMP) { MP = MaxMP; }
		if (DevGI->bDevInfiniteStamina) { Stamina = MaxStamina; }
		if (DevGI->bDevNoClip && GetCharacterMovement() && GetCharacterMovement()->MovementMode != MOVE_Flying) { ApplyDevNoClip(); }
	}
	// A slow frame (a hitch) in the log, so what ran just before it can be found.
	if (const float RealDt = FApp::GetDeltaTime(); RealDt > 0.06f && GetWorld()->GetTimeSeconds() > 3.f) { UE_LOG(LogCrystal, Log, TEXT("Hitch: %.0f ms frame"), RealDt * 1000.f); }
#endif
	if (HasLantern()) { TickLantern(DeltaSeconds); }

	// Camera orbit: right stick / Z-C at up to 120 deg/s, or middle-mouse drag; tilt on right stick Y.
	// The title screen slowly circles the town.
	const ACMPlayerController* PC = Cast<ACMPlayerController>(GetController());
	const float TitleSpin = (PC && PC->IsTitleOpen()) ? 5.f : 0.f;
	CameraYaw = FMath::UnwindDegrees(CameraYaw + LookYawInput * 120.f * DeltaSeconds + MouseOrbitDelta * 0.4f + TitleSpin * DeltaSeconds);
	MouseOrbitDelta = 0.f;
	// Hear the world from the hero (the camera is far above), turned the way the camera looks so
	// sounds pan with the screen.
	if (APlayerController* LPC = Cast<APlayerController>(GetController()))
	{
		LPC->SetAudioListenerOverride(nullptr, GetActorLocation() + FVector(0, 0, 150.f), FRotator(0, CameraYaw, 0));
	}
	// Low health: a soft heartbeat.
	if (!bDead && Health > 0.f && Health <= MaxHealth * 0.25f && GetWorld()->GetTimeSeconds() >= NextHeartbeat && !(PC && PC->IsTitleOpen()))
	{
		NextHeartbeat = GetWorld()->GetTimeSeconds() + 1.1f;
		CMSfx::Play(this, TEXT("Heartbeat"), 0.5f, 1.f, 0.f);
	}
	// Three zoom levels: zoomed out (the classic high view), normal (tilted a little more toward
	// the horizon) and close (low, looking out over the land with the sky above). Each has its
	// own tilt-shift strength: the lower the camera, the gentler the blur.
	{
		struct FZoom { float Pitch, DistMul, FOV, Fstop, Sensor; };
		static const FZoom Zooms[3] = {
			{ -55.f, 1.7f, 35.f, 1.2f, 350.f },
			{ -40.f, 1.0f, 35.f, 1.8f, 300.f },
			{ -22.f, 0.55f, 55.f, 4.f, 150.f }, // close: still a little top-down, sky at the top
		};
		const int32 Zi = FMath::Clamp(ZoomLevel, 0, 2);
		const FZoom& Z = Zooms[Zi];
		// Options > Dev > Camera positioner: while R1 (or P) is held, the sticks push this zoom level
		// past its preset: right stick Y (PageUp / PageDown) tilts, left stick Y (W / S) moves the
		// camera in and out, left stick X (A / D) changes the field of view. The hero stands still.
		float DevPitch = 0.f, DevDist = 1.f, DevFov = 0.f;
#if !UE_BUILD_SHIPPING
		{
			const UCMGameInstance* CamGI = GetGameInstance<UCMGameInstance>();
			const bool bPos = CamGI && CamGI->bDevCamPositioner;
			const APlayerController* CamPC = Cast<APlayerController>(GetController());
			const bool bWasHeld = bDevCamHeld;
			bDevCamHeld = bPos && CamPC && (CamPC->IsInputKeyDown(EKeys::Gamepad_RightShoulder) || CamPC->IsInputKeyDown(EKeys::P));
			if (bDevCamHeld)
			{
				const float PitchIn = LookPitchInput + (CamPC->IsInputKeyDown(EKeys::PageUp) ? 1.f : 0.f) - (CamPC->IsInputKeyDown(EKeys::PageDown) ? 1.f : 0.f);
				DevCamPitch[Zi] = FMath::Clamp(DevCamPitch[Zi] + PitchIn * 30.f * DeltaSeconds, -89.f - Z.Pitch, -1.f - Z.Pitch);
				DevCamDist[Zi] = FMath::Clamp(DevCamDist[Zi] * (1.f - InputUp * 0.6f * DeltaSeconds), 0.1f, 4.f);
				DevCamFov[Zi] = FMath::Clamp(DevCamFov[Zi] + InputRight * 15.f * DeltaSeconds, 10.f - Z.FOV, 110.f - Z.FOV);
			}
			if (bWasHeld && !bDevCamHeld) { UE_LOG(LogCrystal, Log, TEXT("Camera positioner: %s"), *DevCameraReadout()); }
			if (bPos) { DevPitch = DevCamPitch[Zi]; DevDist = DevCamDist[Zi]; DevFov = DevCamFov[Zi]; }
		}
#endif
		if (LookPitchInput != 0.f && !bDevCamHeld) { PitchOffset = FMath::Clamp(PitchOffset + LookPitchInput * 50.f * DeltaSeconds, ZoomLevel == 2 ? -8.f : -13.f, ZoomLevel == 2 ? 5.f : 10.f); }
		if (ZoomLevel == 2) { PitchOffset = FMath::Clamp(PitchOffset, -8.f, 5.f); }
		CurPitch = FMath::FInterpTo(CurPitch, CinePitch != 0.f ? CinePitch : Z.Pitch + PitchOffset + DevPitch, DeltaSeconds, bDevCamHeld ? 12.f : 3.f);
		CurFOV = FMath::FInterpTo(CurFOV, Z.FOV + DevFov, DeltaSeconds, 5.f);
		CameraPitch = CurPitch;
		Camera->SetFieldOfView(CurFOV);
		if (ZoomArmLen < 0.f) { ZoomArmLen = CameraArm->TargetArmLength; }
		ZoomArmLen = FMath::FInterpTo(ZoomArmLen, CameraDistance * Z.DistMul * DevDist * CineDistMul, DeltaSeconds, bDevCamHeld ? 12.f : 3.f);
		DevZoomPreset = FVector(Z.Pitch, Z.DistMul, Z.FOV);
		CameraArm->TargetArmLength = ZoomArmLen;
		Camera->PostProcessSettings.DepthOfFieldFstop = FMath::FInterpTo(Camera->PostProcessSettings.DepthOfFieldFstop, Z.Fstop, DeltaSeconds, 5.f);
		Camera->PostProcessSettings.DepthOfFieldSensorWidth = FMath::FInterpTo(Camera->PostProcessSettings.DepthOfFieldSensorWidth, Z.Sensor, DeltaSeconds, 5.f);
	}
	CameraArm->SetRelativeRotation(FRotator(CameraPitch, CameraYaw, 0));
	if (!WatchActor.IsValid()) { UpdateCameraCollision(DeltaSeconds); }
	if (AActor* W = WatchActor.Get())
	{
		CameraArm->SetWorldLocation(W->GetActorLocation() + FVector(0, 0, 60.f));
		const float WYaw = W == this ? BodyYaw : W->GetActorRotation().Yaw;
		CameraArm->SetWorldRotation(FRotator(WatchPitch, WYaw + 180.f - WatchYaw, 0));
		CameraArm->TargetArmLength = WatchDistance;
		Camera->PostProcessSettings.DepthOfFieldFstop = 32.f;
	}
	else if (WatchDistance > 0.f) { CameraArm->SetRelativeLocation(FVector(0, 0, 40)); WatchDistance = 0.f; }
	if (ShakeTime > 0.f)
	{
		ShakeTime = FMath::Max(0.f, ShakeTime - FApp::GetDeltaTime());
		const UCMGameInstance* ShakeGI = GetGameInstance<UCMGameInstance>();
		const float A = ShakeStrength * 35.f * (ShakeTime / ShakeDuration) * (ShakeGI ? ShakeGI->CameraShakeScale() : 1.f); // Options > Accessibility
		CameraArm->SocketOffset = FVector(0, FMath::FRandRange(-A, A), FMath::FRandRange(-A, A));
		if (ShakeTime <= 0.f) { CameraArm->SocketOffset = FVector::ZeroVector; ShakeStrength = 0.f; }
	}

	// Jump feel: lighter gravity near the apex for a short hang, and a squash on landing.
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->GravityScale = (Move->IsFalling() && FMath::Abs(Move->Velocity.Z) < 90.f) ? 0.55f : 1.f;
		if (Move->IsFalling()) { FallSpeed = FMath::Max(FallSpeed, -Move->Velocity.Z); }
	}
	if (LandSquash > 0.f && !bDead)
	{
		LandSquash = FMath::Max(0.f, LandSquash - DeltaSeconds / 0.16f);
		const float Sq = FMath::Sin(LandSquash * PI) * 0.18f;
		BodyRoot->SetRelativeScale3D(FVector(1.f + Sq, 1.f + Sq, 1.f - Sq) * HeroScale);
	}
	ApplyDepthOfField();
	if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->PlayTime += DeltaSeconds; }

	if (bDead)
	{
		// v0.8.0: a Death clip, when the Studio made one, replaces the procedural fall.
		if (bClipsEnabled && HasClip(TEXT("Death"))) { ApplyClips(DeltaSeconds, 0.f); }
		else { AnimateDeath(DeltaSeconds); }
		return;
	}
	if (UpdateWater(DeltaSeconds)) return;

	// MP regen.
	MPRegenDelay -= DeltaSeconds;
	if (MPRegenDelay <= 0.f) { RestoreMP(DeltaSeconds * 1.f); }
	// Stamina comes back quickly after a short rest.
	StaminaRegenDelay -= DeltaSeconds;
	if (StaminaRegenDelay <= 0.f) { Stamina = FMath::Min(MaxStamina, Stamina + DeltaSeconds * 16.f); }
	// Attribute raises waiting: open the choice panel once nothing else is going on.
	// Waits for a calm moment: no monster close by and nothing hit you for a couple of seconds.
	LevelUpCalm = (IsInvulnerable() || bAttackHeld) ? 0.f : LevelUpCalm + DeltaSeconds;
	if (PendingLevelUps > 0 && LevelUpCalm > 1.2f && !IsInDialogue() && DrownTime < 0.f && SpinTime < 0.f && !bCutsceneLock && !EnemyNear(700.f) && GetWorld()->GetTimeSeconds() > LevelUpHoldUntil)
	{
		if (ACMPlayerController* LvPC = Cast<ACMPlayerController>(GetController()))
		{
			if (UCMMenu* LvMenu = LvPC->GetMenu(); LvMenu && !LvMenu->IsOpen() && !LvMenu->IsTransitioning()) { LvMenu->OpenLevelUp(); }
		}
	}

	// Charge.
	if (bAttackHeld)
	{
		ChargeHeldTime += DeltaSeconds;
		const float Prev = ChargeProgress;
		const int32 OldStage = FMath::FloorToInt(ChargeProgress);
		ChargeProgress = FMath::Clamp((ChargeHeldTime - 0.2f) * ChargeSpeed / ChargeStageTime, 0.f, 3.f);
		if (FMath::FloorToInt(ChargeProgress) > OldStage) { CMSfx::Play(this, TEXT("ChargeStage"), 0.45f, 0.85f + 0.2f * FMath::FloorToInt(ChargeProgress), 0.f); }
		if (FMath::FloorToInt(ChargeProgress) > FMath::FloorToInt(Prev)) { ChargeBurst(); }
		if (ChargeHeldTime > 0.2f) { ChargeMotes(DeltaSeconds); }
	}
	if (SwordMaterial)
	{
		const float Glow = (bAttackHeld || SpinTime >= 0.f) ? 0.25f + 0.35f * FMath::Clamp(ChargeProgress / 3.f, 0.f, 1.f) : 0.f; // steady, no blinking
		SwordMaterial->SetScalarParameterValue(TEXT("Flash"), FMath::Max(Glow, FlashAmount));
		SwordMaterial->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(0.4f, 0.9f, 1.f));
	}

	// Interaction target (NPCs, Memory Crystal) for the prompt and the interact key.
	InteractTarget = FindInteractTarget();

	// Movement (frozen while a dialogue box is open).
	DodgeCooldown = FMath::Max(0.f, DodgeCooldown - DeltaSeconds);
	BowCooldown = FMath::Max(0.f, BowCooldown - DeltaSeconds);
	FireCooldown = FMath::Max(0.f, FireCooldown - DeltaSeconds);
	FVector MoveDir = (IsInDialogue() || bCutsceneLock || SlipStage > 0 || (IsWaking() && WakeClock < 0.9f)) ? FVector::ZeroVector : CameraRelative(InputRight, InputUp);
	if (MoveDir.SizeSquared() > 1.f) { MoveDir.Normalize(); }

	if (DodgeTime >= 0.f)
	{
		DodgeTime += DeltaSeconds;
		const FVector V = DodgeDir * DodgeSpeed;
		GetCharacterMovement()->Velocity = FVector(V.X, V.Y, GetCharacterMovement()->Velocity.Z);
		if (DodgeTime >= DodgeDuration)
		{
			DodgeTime = -1.f;
			DodgeCooldown = 0.25f;
		}
		else if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
		{
			if (GetCharacterMovement()->IsMovingOnGround()) { FX->Dust(FeetLocation(), 1, 30.f, 6.f, 0.5f, -DodgeDir * 130.f); }
		}
	}
	else if (!MoveDir.IsNearlyZero() && !bDevCamHeld) // the camera positioner uses the stick
	{
		const bool bBlocking = IsBlocking();
		const float SpeedScale = bBlocking ? 0.4f : ((bAttackHeld && ChargeHeldTime > 0.2f) ? 0.55f : (SwingTime >= 0.f ? 0.35f : 1.f));
		const float Slow = (GetWorld()->GetTimeSeconds() < SlowUntil ? SlowMul : 1.f) * (bWasInShallows ? 0.68f : 1.f) * (FlounderTime >= 0.f && FlounderSafeTime == 0.f ? 0.45f : 1.f);
		AddMovementInput(MoveDir, SpeedScale * Slow);
		LastMoveDir = MoveDir.GetSafeNormal();
		if (!bBlocking && SpinTime < 0.f && (SwingTime < 0.f || SwingTime > SwingDuration * 0.7f))
		{
			FaceYaw(LastMoveDir.Rotation().Yaw, DeltaSeconds, 1440.f, true);
		}
	}

	UpdateSpin(DeltaSeconds);
	UpdateSwoosh(DeltaSeconds);

	// Swing timing.
	if (SwingTime >= 0.f)
	{
		SwingTime += DeltaSeconds;
		if (!bSwingHitApplied && SwingTime >= SwingDuration * 0.35f)
		{
			bSwingHitApplied = true;
			ApplySwingHits();
		}
		if (SwingTime >= SwingDuration) { SwingTime = -1.f; }
	}

	TickRun(DeltaSeconds);
	Animate(DeltaSeconds, GetVelocity().Size2D());
}

static TAutoConsoleVariable<float> CVarRunSpeed(TEXT("cm.Run.Speed"), 1.45f, TEXT("v0.7.8: running pace (L3 / R toggle), times the usual full-stick pace."));

void ACMHero::OnRunToggle(const FInputActionValue&)
{
	if (bCutsceneLock || IsInDialogue() || IsDead()) { bRunToggle = false; return; }
	bRunToggle = !bRunToggle;
	RunIdle = 0.f;
	UE_LOG(LogCrystal, Log, TEXT("Run: %s"), bRunToggle ? TEXT("on") : TEXT("off"));
}

float ACMHero::RunSpeedNow() const
{
	// Lock-on strafes and the shield walk keep the usual pace.
	const bool bFast = bRunToggle && !LockTarget.IsValid() && !IsBlocking();
	return WalkSpeed * (bFast ? CVarRunSpeed.GetValueOnGameThread() : 1.f);
}

void ACMHero::TickRun(float DeltaSeconds)
{
	const double Now = FPlatformTime::Seconds();
	if (bRunToggle)
	{
		bool bClear = false;
		// The stick back at rest for a moment.
		const float In = FVector2D(InputRight, InputUp).Size();
		RunIdle = In < 0.2f ? RunIdle + DeltaSeconds : 0.f;
		if (RunIdle > 0.35f) { bClear = true; }
		// Hit, a scene, dialogue, a boss card, or the game was paused (a menu, a shop) since last frame.
		if (RunLastHealth >= 0.f && Health < RunLastHealth) { bClear = true; }
		if (bCutsceneLock || IsInDialogue() || IsDead()) { bClear = true; }
		if (const ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>(); GM && GM->GetTitleCardAlpha() >= 0.f) { bClear = true; }
		if (RunLastReal > 0.0 && Now - RunLastReal > 0.3) { bClear = true; }
		if (bClear) { bRunToggle = false; UE_LOG(LogCrystal, Log, TEXT("Run: off (cleared)")); }
	}
	RunLastHealth = Health;
	RunLastReal = Now;
	if (UCharacterMovementComponent* M = GetCharacterMovement()) { M->MaxWalkSpeed = RunSpeedNow(); }
}

void ACMHero::Animate(float DeltaSeconds, float Speed)
{
	if (!Torso) return;
	const float Moving = FMath::Clamp(Speed / WalkSpeed, 0.f, 1.f);
	WalkPhase += DeltaSeconds * (4.f + 8.f * Moving);
	const float S = FMath::Sin(WalkPhase);
	const float Leg = 38.f * S * Moving;

	// A small puff from each footstep when running.
	const float StepSign = FMath::Sign(S);
	if (StepSign != LastStepSign && Moving > 0.6f && GetCharacterMovement()->IsMovingOnGround() && DodgeTime < 0.f && !bClipFootsteps)
	{
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this))
		{
			const FVector Side = FRotator(0, BodyYaw, 0).RotateVector(FVector(0, StepSign * 12.f, 0));
			FX->Dust(FeetLocation() + Side, 3, 45.f, 5.f, 0.5f, -GetVelocity() * 0.12f);
		}
		CMSfx::Play(this, StepSound(), 0.32f, 1.f, 0.1f);
		if (ACMTunnel::IsInside(this, GetActorLocation()))
		{
			// In the tunnel each step comes back off the stone, twice, fainter each time.
			const FName Step = StepSound();
			TWeakObjectPtr<ACMHero> Self(this);
			for (int32 K = 1; K <= 2; ++K)
			{
				FTimerHandle TH;
				GetWorldTimerManager().SetTimer(TH, [Self, Step, K]() { if (Self.IsValid()) { CMSfx::Play(Self.Get(), Step, 0.16f / K, 0.93f, 0.04f); } }, 0.13f * K, false);
			}
		}
	}
	LastStepSign = StepSign;

	// Knees: bend as each leg swings forward (the shin trails), a soft breathing bend at idle,
	// a tuck at the top of a jump, a bend on landing and a deep tuck into the dodge roll.
	const float C = FMath::Cos(WalkPhase);
	float KneeL = Moving * (6.f + 55.f * FMath::Max(0.f, C));
	float KneeR = Moving * (6.f + 55.f * FMath::Max(0.f, -C));
	float HipBend = 0.f;
	const float Breath = (1.f - Moving) * (3.f + 2.5f * FMath::Sin(WalkPhase * 0.5f));
	KneeL += Breath; KneeR += Breath; HipBend += Breath * 0.5f;
	const UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (MoveComp && MoveComp->IsFalling())
	{
		const float Tuck = FMath::Clamp(1.f - FMath::Abs(MoveComp->Velocity.Z) / 700.f, 0.25f, 1.f);
		KneeL += 70.f * Tuck; KneeR += 55.f * Tuck; HipBend += 35.f * Tuck;
	}
	if (LandSquash > 0.f)
	{
		const float L = FMath::Clamp(LandSquash, 0.f, 1.f);
		KneeL += 45.f * L; KneeR += 45.f * L; HipBend += 22.f * L;
	}
	if (DodgeTime >= 0.f) { KneeL += 90.f; KneeR += 90.f; HipBend += 50.f; }
	if (bAttackHeld && ChargeHeldTime > 0.2f && SwingTime < 0.f) { KneeL += 22.f; KneeR += 22.f; HipBend += 12.f; } // a ready crouch while charging
	// Sword cuts step into a lunge (the attack sheet's frame 2): left foot forward, right back.
	float LungeL = 0.f, LungeR = 0.f;
	if (SwingTime >= 0.f && Equipped[(int32)ECMEquipSlot::Weapon] != TEXT("Dagger"))
	{
		const float L = FMath::Sin(FMath::Clamp(SwingTime / SwingDuration, 0.f, 1.f) * PI);
		LungeL = 28.f * L; LungeR = -18.f * L;
		KneeL += 25.f * L; KneeR += 12.f * L;
	}
	const FRotator ThighLT(Leg + HipBend + LungeL, 0, 0), ThighRT(-Leg + HipBend + LungeR, 0, 0);
	// (eased from their own last values: see the arms below)
	ProcLegL = FMath::RInterpTo(ProcLegL, ThighLT, DeltaSeconds, 30.f);
	ProcLegR = FMath::RInterpTo(ProcLegR, ThighRT, DeltaSeconds, 30.f);
	ProcShinL = FMath::RInterpTo(ProcShinL, FRotator(-KneeL, 0, 0), DeltaSeconds, 30.f);
	ProcShinR = FMath::RInterpTo(ProcShinR, FRotator(-KneeR, 0, 0), DeltaSeconds, 30.f);
	LegL->SetRelativeRotation(ProcLegL);
	LegR->SetRelativeRotation(ProcLegR);
	ShinL->SetRelativeRotation(ProcShinL);
	ShinR->SetRelativeRotation(ProcShinR);

	const float Bob = (Moving > 0.05f ? FMath::Abs(FMath::Cos(WalkPhase)) * 0.8f : FMath::Sin(WalkPhase * 0.5f) * 0.15f) * BodyVoxelSize;
	Torso->SetRelativeLocation(TorsoRest + FVector(0, 0, Bob));

	// Sheathing: attacking or charging draws the sword at once; ~3 s idle puts it away
	// with a quick reach over the right shoulder.
	const bool bUsingSword = SwingTime >= 0.f || bAttackHeld;
	if (bUsingSword)
	{
		SwordIdleTime = 0.f;
		SheatheAnim = -1.f;
		if (bSwordSheathed) { SetSwordSheathed(false); }
	}
	else if (!bSwordSheathed)
	{
		SwordIdleTime += DeltaSeconds;
		if (SheatheAnim < 0.f && SwordIdleTime > 3.f) { SheatheAnim = 0.f; }
	}
	if (SheatheAnim >= 0.f)
	{
		SheatheAnim += DeltaSeconds;
		if (!bSwordSheathed && SheatheAnim >= 0.18f) { SetSwordSheathed(true); }
		if (SheatheAnim >= 0.4f) { SheatheAnim = -1.f; }
	}

	// Arms.
	FRotator LeftArm(-30.f * S * Moving, 0, 0);
	FRotator RightArm(30.f * S * Moving + 10.f, 0, 0);
	FRotator SwordRot(-10.f, 0, 0);
	// Elbows: a light bend that grows with the forward arm swing; the shield arm stays bent.
	float ElbowL = 30.f + 25.f * Moving * FMath::Max(0.f, -S);
	float ElbowR = 12.f + 30.f * Moving * FMath::Max(0.f, S);
	if (SwingTime >= 0.f)
	{
		const float T = FMath::Clamp(SwingTime / SwingDuration, 0.f, 1.f);
		const float Ease = 1.f - FMath::Square(1.f - T);
		if (Equipped[(int32)ECMEquipSlot::Weapon] == TEXT("Dagger"))
		{
			const float Yaw = FMath::Lerp(75.f, -75.f, Ease) * SwingSide;
			RightArm = FRotator(85.f, Yaw, 0);
			SwordRot = FRotator(-90.f, 0, 0);
			ElbowR = FMath::Lerp(70.f, 0.f, Ease); // the elbow straightens through the slash
		}
		else
		{
			// Swords: a diagonal slash from high over the right shoulder down to the lower left.
			RightArm = FRotator(FMath::Lerp(165.f, 35.f, Ease), FMath::Lerp(55.f, -60.f, Ease), FMath::Lerp(-25.f, 20.f, Ease));
			SwordRot = FRotator(-90.f, 0, FMath::Lerp(-20.f, 25.f, Ease));
			ElbowR = FMath::Lerp(60.f, 0.f, Ease);
		}
	}
	else if (bAttackHeld && ChargeHeldTime > 0.2f)
	{
		// Wind up for the spin: the sword arm raised with the elbow bent, the hand up by the
		// head and the blade laid back over the shoulder behind it. It eases in, and the hand
		// trembles a little more as the charge builds.
		const float In = FMath::Clamp((ChargeHeldTime - 0.2f) / 0.15f, 0.f, 1.f);
		const float K = FMath::Clamp(ChargeProgress / 3.f, 0.f, 1.f);
		const float Tremble = (0.6f + 2.2f * K) * FMath::Sin(ChargeHeldTime * 47.f);
		const FRotator Wind(150.f + 6.f * K + Tremble, 18.f + 8.f * K, -10.f);
		RightArm = FMath::Lerp(RightArm, Wind, In);
		SwordRot = FMath::Lerp(SwordRot, FRotator(-235.f, 0, 0), In); // blade back and down behind the head
		ElbowR = FMath::Lerp(ElbowR, 115.f, In);
		ElbowL = FMath::Lerp(ElbowL, 70.f, In); // the off hand (or shield) forward for balance
		LeftArm = FMath::Lerp(LeftArm, FRotator(45.f, -15.f, 0), In);
	}
	if (SpinTime >= 0.f)
	{
		// Arm straight out to the side while the body turns.
		RightArm = FRotator(85.f, 80.f, 0);
		SwordRot = FRotator(-90.f, 0, 0);
		ElbowR = 0.f;
	}
	if (SheatheAnim >= 0.f)
	{
		// Reach up and across to the hilt over the left shoulder, then drop the hand.
		const float K = FMath::Sin(FMath::Clamp(SheatheAnim / 0.4f, 0.f, 1.f) * PI);
		RightArm = FRotator(FMath::Lerp(RightArm.Pitch, 145.f, K), FMath::Lerp(0.f, -38.f, K), 0.f);
		ElbowR = FMath::Lerp(ElbowR, 120.f, K); // the hand reaches over the far shoulder
	}
	if (bSwordSheathed) { SwordRot = SheathRot; }
	if (DodgeTime >= 0.f) { ElbowL = 80.f; ElbowR = FMath::Max(ElbowR, 80.f); }
	// Block: the shield arm comes up across the chest, the shield facing forward.
	BlockPose = FMath::FInterpTo(BlockPose, IsBlocking() ? 1.f : 0.f, DeltaSeconds, 18.f);
	BlockFlash = FMath::Max(0.f, BlockFlash - DeltaSeconds * 5.f);
	if (BlockPose > 0.01f)
	{
		LeftArm = FMath::Lerp(LeftArm, FRotator(62.f + 8.f * BlockFlash, 30.f, 0.f), BlockPose);
		ElbowL = FMath::Lerp(ElbowL, 95.f, BlockPose);
	}
	// Raised, the shield turns its face forward and spins upright in its own plane (a kite
	// shield's point hangs down instead of poking across the chest).
	if (ShieldPart) { ShieldPart->SetRelativeRotation(FRotator(-80.f * BlockPose, -75.f * BlockPose, 0.f)); }

	// Wrists: cocked back as the blade winds up and snapped through the cut.
	float WristR = 0.f, WristL = 0.f;
	if (SwingTime >= 0.f)
	{
		const float T = FMath::Clamp(SwingTime / SwingDuration, 0.f, 1.f);
		WristR = FMath::Lerp(30.f, -25.f, 1.f - FMath::Square(1.f - T));
	}
	else if (bAttackHeld && ChargeHeldTime > 0.2f) { WristR = 18.f; }

	// One-shot actions over the arms: bow, spell, potion, reaching out, a flinch when hurt.
	const float AW = ActWeight();
	if (AW > 0.f && SwingTime < 0.f && SpinTime < 0.f && DodgeTime < 0.f && !bActClip)
	{
		switch (ActKind)
		{
		case ActBow: // bow arm out at the target, the string hand drawn back past the cheek
			LeftArm = FMath::Lerp(LeftArm, FRotator(95.f, 14.f, 0.f), AW); ElbowL = FMath::Lerp(ElbowL, 0.f, AW);
			RightArm = FMath::Lerp(RightArm, FRotator(95.f, -45.f, 0.f), AW); ElbowR = FMath::Lerp(ElbowR, 140.f, AW);
			break;
		case ActCast: // both palms thrust forward
			LeftArm = FMath::Lerp(LeftArm, FRotator(98.f, -4.f, 0.f), AW); ElbowL = FMath::Lerp(ElbowL, 8.f, AW);
			RightArm = FMath::Lerp(RightArm, FRotator(98.f, 4.f, 0.f), AW); ElbowR = FMath::Lerp(ElbowR, 8.f, AW);
			WristL = WristR = 40.f * AW;
			break;
		case ActPotion: // the bottle tipped up to the mouth
			RightArm = FMath::Lerp(RightArm, FRotator(70.f, -40.f, 0.f), AW); ElbowR = FMath::Lerp(ElbowR, 140.f, AW);
			WristR = 25.f * AW;
			break;
		case ActInteract: // a hand out to the thing in front
			RightArm = FMath::Lerp(RightArm, FRotator(60.f, -12.f, 0.f), AW); ElbowR = FMath::Lerp(ElbowR, 22.f, AW);
			WristR = 20.f * AW;
			break;
		case ActHurt: // arms flung back by the blow
			LeftArm = FMath::Lerp(LeftArm, FRotator(-28.f, 0.f, 0.f), AW); RightArm = FMath::Lerp(RightArm, FRotator(-28.f, 0.f, 0.f), AW);
			ElbowL = FMath::Lerp(ElbowL, 40.f, AW); ElbowR = FMath::Lerp(ElbowR, 40.f, AW);
			break;
		default: break;
		}
	}
	// The procedural joints ease from their own last values (kept here), never from the part's
	// rotation read back: a clip that turns a part past 90 degrees of pitch (Sleeping's arms at 188)
	// leaves it stored as the same turn in other angles (yaw 180, roll 180), and easing from that
	// shook the right arm from frame to frame while he slept.
	ProcHandL = FMath::RInterpTo(ProcHandL, FRotator(WristL, 0, 0), DeltaSeconds, 25.f);
	ProcHandR = FMath::RInterpTo(ProcHandR, FRotator(WristR, 0, 0), DeltaSeconds, 35.f);
	if (HandL) { HandL->SetRelativeRotation(ProcHandL); }
	if (HandR) { HandR->SetRelativeRotation(ProcHandR); }

	// Feet: kept near flat to the ground through the stride, toes pointed in the air and tucked
	// in the roll.
	{
		const bool bAir = MoveComp && MoveComp->IsFalling();
		auto FootPitch = [&](float Thigh, float Knee)
		{
			float P = 0.8f * (Knee - Thigh);
			if (bAir) { P -= 18.f; }
			return FMath::Clamp(P, -50.f, 50.f);
		};
		ProcFootL = FMath::RInterpTo(ProcFootL, FRotator(FootPitch(ThighLT.Pitch, KneeL), 0, 0), DeltaSeconds, 25.f);
		ProcFootR = FMath::RInterpTo(ProcFootR, FRotator(FootPitch(ThighRT.Pitch, KneeR), 0, 0), DeltaSeconds, 25.f);
		if (FootL) { FootL->SetRelativeRotation(ProcFootL); }
		if (FootR) { FootR->SetRelativeRotation(ProcFootR); }
	}
	ArmL->SetRelativeRotation(LeftArm);
	ProcArmR = FMath::RInterpTo(ProcArmR, RightArm, DeltaSeconds, 40.f);
	ProcForearmL = FMath::RInterpTo(ProcForearmL, FRotator(ElbowL, 0, 0), DeltaSeconds, 30.f);
	ProcForearmR = FMath::RInterpTo(ProcForearmR, FRotator(ElbowR, 0, 0), DeltaSeconds, 40.f);
	ProcSword = bSwordSheathed ? SwordRot : FMath::RInterpTo(ProcSword, SwordRot, DeltaSeconds, 40.f);
	ArmR->SetRelativeRotation(ProcArmR);
	ForearmL->SetRelativeRotation(ProcForearmL);
	ForearmR->SetRelativeRotation(ProcForearmR);
	Sword->SetRelativeRotation(ProcSword);

	if (ActTime >= 0.f)
	{
		ActTime += DeltaSeconds;
		if (ActTime >= ActDuration) { ActTime = -1.f; ActKind = 0; }
	}
	if (LandSquash <= 0.f) { BodyRoot->SetRelativeScale3D(FMath::VInterpTo(BodyRoot->GetRelativeScale3D(), FVector(HeroScale), DeltaSeconds, 25.f)); }
	PoseRoll(DeltaSeconds);

	AnimateFollowThrough(DeltaSeconds, Moving, WalkPhase);
	// v0.8.0: clips over the procedural pose, then the bow string follows the hands.
	ApplyClips(DeltaSeconds, Speed);
	TickBow(DeltaSeconds);
	// After the clips: the capture then sees every part (face and gear included) in the clip's pose.
	TickAnimPreview();
	LockTarget = (bDead || bCutsceneLock) ? nullptr : FindLockTarget();
}

void ACMHero::AnimateFollowThrough(float DeltaSeconds, float Moving, float Phase)
{
	if (!Torso || !Head || DeltaSeconds <= 0.f) { return; }
	const float Dt = FMath::Min(DeltaSeconds, 1.f / 30.f);

	// Motion in the body's own frame: forward/side acceleration and how fast it is turning.
	const FVector Vel = GetVelocity();
	const FVector Acc = (Vel - PrevVelocity) / DeltaSeconds;
	PrevVelocity = Vel;
	const FRotator Facing(0, BodyYaw, 0);
	const float AccFwd = FVector::DotProduct(Acc, Facing.Vector());
	const float YawRate = FMath::FindDeltaAngleDegrees(PrevBodyYaw, BodyYaw) / DeltaSeconds;
	PrevBodyYaw = BodyYaw;
	const float Turn = FMath::IsFinite(YawRate) ? FMath::Clamp(YawRate / 500.f, -1.f, 1.f) : 0.f;
	const float S = FMath::Sin(Phase);
	const bool bGround = GetCharacterMovement() && GetCharacterMovement()->IsMovingOnGround();

	// Torso: lean into speed and acceleration, bank into turns, shift weight over the standing
	// leg, and twist the shoulders against the hips.
	float TP = -6.f * Moving - 7.f * (FMath::IsFinite(AccFwd) ? FMath::Clamp(AccFwd / 2500.f, -1.f, 1.f) : 0.f);
	float TR = 7.f * Turn * Moving + 2.5f * S * Moving;
	float TY = -7.f * S * Moving;
	// Breathing and a slow weight shift at rest.
	const float Idle = 1.f - Moving;
	const float T = GetWorld()->GetTimeSeconds();
	TP += Idle * 1.4f * FMath::Sin(T * 1.7f);
	TR += Idle * 1.2f * FMath::Sin(T * 0.6f);

	// The whole upper body joins the swing: wound up toward the blade, then carried through.
	if (SwingTime >= 0.f)
	{
		const float K = FMath::Clamp(SwingTime / SwingDuration, 0.f, 1.f);
		const float Ease = 1.f - FMath::Square(1.f - K);
		TY += FMath::Lerp(28.f, -32.f, Ease) * (Equipped[(int32)ECMEquipSlot::Weapon] == TEXT("Dagger") ? SwingSide * 0.6f : 1.f);
		TP += -10.f * FMath::Sin(K * PI);
	}
	else if (bAttackHeld && ChargeHeldTime > 0.2f)
	{
		TY += 22.f; // shoulders turned back, coiled for the spin
		TP += -5.f;
	}
	if (BlockPose > 0.01f) { TP += -6.f * BlockPose; TY += -10.f * BlockPose; }
	const float AW = ActWeight();
	float ActHeadPitch = 0.f;
	if (AW > 0.f)
	{
		if (ActKind == ActBow) { TY += 55.f * AW; }                       // side-on to the target, like an archer
		else if (ActKind == ActCast) { TP += -8.f * AW; }                 // leaning into the spell
		else if (ActKind == ActPotion) { TP += 6.f * AW; ActHeadPitch = 22.f * AW; } // head tipped back to drink
		else if (ActKind == ActInteract) { TP += -10.f * AW; ActHeadPitch = -10.f * AW; }
		else if (ActKind == ActHurt)
		{
			// Rocked away from the blow.
			const FVector Away = FRotator(0, -BodyYaw, 0).RotateVector(-HurtFrom);
			TP += 16.f * AW * FMath::Clamp(-Away.X, -1.f, 1.f) + 8.f * AW;
			TR += 12.f * AW * FMath::Clamp(Away.Y, -1.f, 1.f);
			ActHeadPitch = 12.f * AW;
		}
	}
	if (DodgeTime >= 0.f || !bGround) { TY *= 0.3f; TR *= 0.3f; }

	const float TPx = SpTorsoPitch.Step(TP, Dt, 6.f, 0.55f);
	const float TRx = SpTorsoRoll.Step(TR, Dt, 5.f, 0.5f);
	const float TYx = SpTorsoYaw.Step(TY, Dt, 6.5f, 0.6f);
	Torso->SetRelativeRotation(FRotator(TPx, TYx, TRx));

	// Head: keeps the eyes level against the lean, looks into turns, glances around when idle,
	// and trails the body a little so it settles after each move.
	if (Moving < 0.05f && SwingTime < 0.f && !bAttackHeld)
	{
		IdleLookTime += DeltaSeconds;
		if (IdleLookTime > IdleLookNext)
		{
			IdleLookTime = 0.f;
			IdleLookNext = FMath::FRandRange(3.5f, 7.f);
			IdleLookYaw = FMath::Abs(IdleLookYaw) > 1.f ? 0.f : FMath::FRandRange(-28.f, 28.f);
		}
	}
	else { IdleLookTime = 0.f; IdleLookYaw = 0.f; }
	const float HP = -0.7f * TPx + (SwingTime >= 0.f ? 4.f : 0.f) + ActHeadPitch;
	const float HY = 14.f * Turn - 0.6f * TYx + IdleLookYaw;
	const float HR = -0.6f * TRx;
	Head->SetRelativeRotation(FRotator(SpHeadPitch.Step(HP, Dt, 4.5f, 0.45f), SpHeadYaw.Step(HY, Dt, 3.5f, 0.55f),
		SpHeadRoll.Step(HR, Dt, 4.f, 0.4f)));
}

USceneComponent* ACMHero::AddJoint(FName Name, USceneComponent* Parent, const FVector& OffsetCm)
{
	USceneComponent* J = NewObject<USceneComponent>(this, Name);
	J->SetupAttachment(Parent);
	J->SetRelativeLocation(OffsetCm);
	J->RegisterComponent();
	return J;
}

void ACMHero::StartAct(uint8 Kind, float Duration)
{
	ActKind = Kind;
	ActTime = 0.f;
	ActDuration = FMath::Max(0.05f, Duration);
	// v0.8.0: a Hurt, Potion or Cast clip replaces the procedural move when the Studio made one.
	bActClip = false;
	const FName Clip = ActClipName();
	if (bClipsEnabled && !Clip.IsNone()) { bActClip = PlayClip(Clip, EClipLayer::Overlay, TEXT("act")); }
	if (Kind == ActHurt && bClipsEnabled) { PlayClip(TEXT("FacePain"), EClipLayer::Face, TEXT("hurt")); }
	UE_LOG(LogCrystal, Verbose, TEXT("Hero act %d for %.2fs (swing %.2f spin %.2f dodge %.2f)"), Kind, ActDuration, SwingTime, SpinTime, DodgeTime);
}

float ACMHero::ActWeight() const
{
	if (ActKind == 0 || ActTime < 0.f) { return 0.f; }
	const float K = FMath::Clamp(ActTime / ActDuration, 0.f, 1.f);
	const float In = FMath::SmoothStep(0.f, 0.22f, K);
	const float Out = 1.f - FMath::SmoothStep(0.62f, 1.f, K);
	return In * Out;
}

void ACMHero::PoseRoll(float DeltaSeconds)
{
	const float Base = -GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	if (DodgeTime >= 0.f && bClipsEnabled && HasClip(TEXT("Dodge")))
	{
		// The Dodge clip poses the roll (ApplyClips); the body starts upright on its feet.
		BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
		BodyRoot->SetRelativeLocation(FVector(0, 0, Base));
		bRollPosed = true;
	}
	else if (DodgeTime >= 0.f)
	{
		// A forward roll round the tucked body's middle: one full turn over the dodge.
		const float K = FMath::Clamp(DodgeTime / DodgeDuration, 0.f, 1.f);
		const float E = K * K * (3.f - 2.f * K);
		const FQuat Q = FQuat(FVector::UpVector, FMath::DegreesToRadians(BodyYaw)) * FQuat(FVector::RightVector, FMath::DegreesToRadians(360.f * E));
		const FVector C(0, 0, 72.f * HeroScale);
		BodyRoot->SetRelativeRotation(Q);
		BodyRoot->SetRelativeLocation(FVector(0, 0, Base) + C - Q.RotateVector(C));
		bRollPosed = true;
	}
	else if (bRollPosed)
	{
		bRollPosed = false;
		BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
		BodyRoot->SetRelativeLocation(FVector(0, 0, Base));
	}
}

void ACMHero::AnimateDeath(float DeltaSeconds)
{
	if (!Torso || !LegL) { return; }
	// Knees buckle, then he pitches forward onto the ground, arms out ahead.
	const float T = GetWorld()->GetTimeSeconds() - DeathTime;
	const float Buckle = FMath::SmoothStep(0.f, 0.35f, T);
	const float Fall = FMath::SmoothStep(0.3f, 0.9f, T);
	const float Knee = 80.f * Buckle * (1.f - 0.85f * Fall);
	const float Hip = 40.f * Buckle * (1.f - Fall);
	LegL->SetRelativeRotation(FRotator(Hip, 0, 0));
	LegR->SetRelativeRotation(FRotator(Hip * 0.8f, 0, 0));
	ShinL->SetRelativeRotation(FRotator(-Knee, 0, 0));
	ShinR->SetRelativeRotation(FRotator(-Knee * 0.9f, 0, 0));
	if (FootL) { FootL->SetRelativeRotation(FRotator(0.6f * (Knee - Hip) - 30.f * Fall, 0, 0)); }
	if (FootR) { FootR->SetRelativeRotation(FRotator(0.6f * (Knee - Hip) - 30.f * Fall, 0, 0)); }
	Torso->SetRelativeLocation(TorsoRest);
	Torso->SetRelativeRotation(FRotator(-28.f * Buckle * (1.f - Fall), 0, 0));
	Head->SetRelativeRotation(FRotator(-25.f * Buckle + 30.f * Fall, 0, 8.f * Fall));
	const FRotator Arm = FMath::Lerp(FRotator(15.f, 0, 0), FRotator(150.f, 0, 0), Fall);
	ArmL->SetRelativeRotation(FRotator(Arm.Pitch, 12.f * Fall, 0));
	ArmR->SetRelativeRotation(FRotator(Arm.Pitch * 0.9f, -12.f * Fall, 0));
	ForearmL->SetRelativeRotation(FRotator(25.f, 0, 0));
	ForearmR->SetRelativeRotation(FRotator(25.f, 0, 0));
	const float Base = -GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	BodyRoot->SetRelativeScale3D(FVector(HeroScale));
	BodyRoot->SetRelativeRotation(FRotator(-84.f * Fall, BodyYaw, 0));
	BodyRoot->SetRelativeLocation(FVector(0, 0, Base + (-22.f * Buckle * (1.f - Fall) + 20.f * Fall) * HeroScale));
	// Then he fades to crystal light before the Memory Crystal brings him back.
	if (BodyMaterial) { BodyMaterial->SetScalarParameterValue(TEXT("Flash"), 0.85f * FMath::SmoothStep(1.3f, 2.4f, T)); }
}

void ACMHero::SetSwordSheathed(bool bSheathed)
{
	if (!Sword || !Torso || !ForearmR) return;
	bSwordSheathed = bSheathed;
	if (bSheathed)
	{
		// Grip sits above the right shoulder; the blade runs down inside the scabbard.
		Sword->AttachToComponent(Torso, FAttachmentTransformRules::KeepRelativeTransform);
		Sword->SetRelativeLocationAndRotation(SheathOffset * BodyVoxelSize, SheathRot);
	}
	else
	{
		Sword->AttachToComponent(HandR ? HandR.Get() : ForearmR.Get(), FAttachmentTransformRules::KeepRelativeTransform);
		Sword->SetRelativeLocationAndRotation(SwordHandOffset * BodyVoxelSize, FRotator(-10.f, 0, 0));
	}
}

void ACMHero::CMWalkWorld(float East, float South, float Seconds)
{
	// v0.7.9 (tests): walks in a world direction whatever way the camera is turned, and logs the way.
	const FVector Want = FVector(East, South, 0.f).GetSafeNormal();
	const float End = GetWorld()->GetTimeSeconds() + FMath::Max(0.05f, Seconds);
	TSharedRef<FTimerHandle> H = MakeShared<FTimerHandle>();
	TSharedRef<float> NextLog = MakeShared<float>(0.f);
	GetWorldTimerManager().SetTimer(*H, FTimerDelegate::CreateWeakLambda(this, [this, Want, End, H, NextLog]()
	{
		const float Now = GetWorld()->GetTimeSeconds();
		const FVector In = FRotator(0, -(CameraYaw + 90.f), 0).RotateVector(Want);
		const bool bDone = Now >= End;
		InputRight = bDone ? 0.f : In.X;
		InputUp = bDone ? 0.f : -In.Y;
		if (bDone || Now >= *NextLog)
		{
			*NextLog = Now + 2.f;
			const FVector L = GetActorLocation();
			const ACMArea* A = ACMArea::Current(this);
			UE_LOG(LogCrystal, Log, TEXT("CMWalkWorld%s: hero at world tile %.1f %.1f, z %.0f, in %s"), bDone ? TEXT(" done") : TEXT(""), L.X / 100.f, L.Y / 100.f, L.Z, A ? *A->GetMapName() : TEXT("?"));
		}
		if (bDone) { GetWorldTimerManager().ClearTimer(*H); }
	}), 0.05f, true);
}

void ACMHero::CMWalk(float Right, float Up, float Seconds)
{
	InputRight = Right;
	InputUp = Up;
	FTimerHandle H;
	GetWorldTimerManager().SetTimer(H, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		InputRight = 0.f; InputUp = 0.f;
		const FVector L = GetActorLocation();
		UE_LOG(LogCrystal, Log, TEXT("CMWalk done: hero at tile %.1f %.1f, z %.0f"), L.X / 100.f, L.Y / 100.f, L.Z);
	}), FMath::Max(0.05f, Seconds), false);
}

FString ACMHero::DevCameraReadout() const
{
	static const TCHAR* Names[3] = { TEXT("far"), TEXT("normal"), TEXT("close") };
	const int32 Zi = FMath::Clamp(ZoomLevel, 0, 2);
	const float Pitch = DevZoomPreset.X + DevCamPitch[Zi] + PitchOffset;
	const float DistMul = DevZoomPreset.Y * DevCamDist[Zi];
	const float Fov = DevZoomPreset.Z + DevCamFov[Zi];
	return FString::Printf(TEXT("zoom %d (%s): pitch %.1f  distance %.0f cm (x%.2f)  FOV %.1f  yaw %.0f  |  preset pitch %.0f, x%.2f, FOV %.0f  |  stick tilt %.1f"),
		Zi, Names[Zi], Pitch, CameraDistance * DistMul, DistMul, Fov, CameraYaw, DevZoomPreset.X, DevZoomPreset.Y, DevZoomPreset.Z, PitchOffset);
}

void ACMHero::DevResetCamera()
{
	for (int32 I = 0; I < 3; ++I) { DevCamPitch[I] = 0.f; DevCamDist[I] = 1.f; DevCamFov[I] = 0.f; }
}

void ACMHero::ApplyDevNoClip()
{
	const UCMGameInstance* G = GetGameInstance<UCMGameInstance>();
	const bool bOn = G && G->bDevNoClip;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (!Move) return;
	Move->SetMovementMode(bOn ? MOVE_Flying : MOVE_Walking);
	Move->Velocity = FVector::ZeroVector;
	GetCapsuleComponent()->SetCollisionEnabled(bOn ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
}

void ACMHero::CMHour(float Hour)
{
	ACMDayNight::SetHour(this, Hour);
}

void ACMHero::CMTiltShift(float Fstop, float SensorWidth)
{
	TiltShiftFstop = Fstop;
	TiltShiftSensorWidth = SensorWidth;
	Camera->PostProcessSettings.DepthOfFieldFstop = Fstop;
	Camera->PostProcessSettings.DepthOfFieldSensorWidth = SensorWidth;
}

// ---------------------------------------------------------------------------------------------
// v0.7: skinned body

void ACMHero::SetupSkelBody()
{
	SkelBody = UCMSkelBody::Create(this, BodyRoot, TEXT("/Game/Characters/Hero/SK_Hero/SkeletalMeshes/SK_Hero.SK_Hero"), BodyMaterial);
	if (!SkelBody) { return; }
	SkelBody->Bind(TEXT("Torso"), Torso);
	SkelBody->Bind(TEXT("Head"), Head);
	SkelBody->Bind(TEXT("ArmL"), ArmL); SkelBody->Bind(TEXT("ForearmL"), ForearmL);
	SkelBody->Bind(TEXT("ArmR"), ArmR); SkelBody->Bind(TEXT("ForearmR"), ForearmR);
	SkelBody->Bind(TEXT("LegL"), LegL); SkelBody->Bind(TEXT("ShinL"), ShinL);
	SkelBody->Bind(TEXT("LegR"), LegR); SkelBody->Bind(TEXT("ShinR"), ShinR);
	SkelBody->Bind(TEXT("HandL"), HandL); SkelBody->Bind(TEXT("HandR"), HandR);
	SkelBody->Bind(TEXT("FootL"), FootL); SkelBody->Bind(TEXT("FootR"), FootR);
	// v0.7.8: the crown hair. It was 3.2 Hz, damping 0.3, up to 18 degrees: it wobbled like jelly
	// for a second or more after every stop, turn and roll (Matt). Now it lags a little and settles.
	SkelBody->AddSpring(TEXT("Hair"), Head, 70.f, CVarHairFreq.GetValueOnGameThread(), CVarHairDamp.GetValueOnGameThread(), CVarHairMaxDeg.GetValueOnGameThread());
	SkelBody->AddSpring(TEXT("Hem"), Torso, -30.f, 3.6f, 0.35f, 16.f);
	SkelBody->Sync();
}

void ACMHero::CMWatch(FName Type, float Yaw, float Pitch, float Distance)
{
	WatchActor = nullptr;
	if (Type == NAME_None || Type == TEXT("None")) { return; }
	if (Type == TEXT("Self")) { WatchActor = this; WatchYaw = Yaw; WatchPitch = Pitch; WatchDistance = Distance; return; }
	float Best = TNumericLimits<float>::Max();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (*It == this || !It->GetClass()->GetName().Contains(Type.ToString())) continue;
		const float D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
		if (D < Best) { Best = D; WatchActor = *It; }
	}
	WatchYaw = Yaw; WatchPitch = Pitch; WatchDistance = Distance;
	UE_LOG(LogCrystal, Log, TEXT("CMWatch %s: %s"), *Type.ToString(), WatchActor.IsValid() ? *WatchActor->GetName() : TEXT("none found"));
}

void ACMHero::CMSkelHero(int32 On)
{
	if (SkelBody) { SkelBody->SetShown(On != 0); }
}

void ACMHero::CMShop()
{
	if (ACMPlayerController* PC = Cast<ACMPlayerController>(GetController()))
	{
		if (UCMMenu* Menu = PC->GetMenu()) { Menu->OpenShop(TEXT("Item"), NSLOCTEXT("CM", "ItemShop", "Item Shop")); }
	}
}

void ACMHero::CMNearestCrystal()
{
	ACMShardCluster* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	int32 N = 0;
	for (TActorIterator<ACMShardCluster> It(GetWorld()); It; ++It)
	{
		++N;
		const float D = FVector::DistSquared(It->GetActorLocation(), GetActorLocation());
		if (!It->IsGathered() && D < BestD) { BestD = D; Best = *It; }
	}
	UE_LOG(LogTemp, Log, TEXT("CMNearestCrystal: %d clusters"), N);
	if (Best) { SetActorLocation(Best->GetActorLocation() + FVector(-70.f, 0, 100.f), false, nullptr, ETeleportType::TeleportPhysics); BodyYaw = 0.f; BodyRoot->SetRelativeRotation(FRotator::ZeroRotator); }
}

void ACMHero::ApplyHeroScale(float S)
{
	// v0.8.0: the whole hero (body, gear, capsule) at one scale; the camera keeps its framing.
	HeroScale = FMath::Clamp(S, 0.5f, 1.5f);
	GetCapsuleComponent()->SetCapsuleSize(32.f * HeroScale, 111.f * HeroScale, true);
	BodyRoot->SetRelativeScale3D(FVector(HeroScale));
	BodyRoot->SetRelativeLocation(FVector(0, 0, -GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	UE_LOG(LogCrystal, Log, TEXT("Hero scale %.2f: capsule %.1f x %.1f"), HeroScale, 32.f * HeroScale, 111.f * HeroScale);
}
