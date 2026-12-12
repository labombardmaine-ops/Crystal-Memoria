#include "Characters/CMHero.h"
#include "Characters/CMEnemy.h"
#include "Combat/CMSlashWave.h"
#include "Game/CMGameMode.h"
#include "Game/CMGameInstance.h"
#include "Characters/CMNPC.h"
#include "World/CMMemoryCrystal.h"
#include "World/CMArea.h"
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

ACMHero::ACMHero()
{
	MaxHealth = 40.f;
	HitInvulnerability = 0.9f;
	BodyVoxelSize = 7.5f;

	GetCapsuleComponent()->InitCapsuleSize(34.f, 90.f);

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

	AutoPossessPlayer = EAutoReceiveInput::Player0;
}

void ACMHero::BeginPlay()
{
	BodyYaw = 90.f; // face screen-down (toward the camera) at start
	Super::BeginPlay();
	MP = MaxMP;
	if (BodyMaterial) { BodyMaterial->SetScalarParameterValue(TEXT("BodyBrightness"), BodyBrightness); }
	if (const UCMGameInstance* GI = GetGameInstance<UCMGameInstance>())
	{
		if (GI->HeroState.bValid) { LoadState(GI->HeroState); }
	}
	GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;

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
}

// ---------------------------------------------------------------------------------------------
// Body
// ---------------------------------------------------------------------------------------------

void ACMHero::BuildBody()
{
	using namespace CMPal;

	// Legs: trousers + boots. Pivot at hip (top center).
	FCMVoxelGrid Leg(4, 4, 6);
	Leg.Box(0, 0, 0, 3, 3, 0, LeatherDark);
	Leg.Box(0, 0, 1, 3, 3, 2, Leather);
	Leg.Box(3, 0, 0, 3, 3, 1, Leather); // toe cap
	Leg.Box(0, 0, 3, 3, 3, 5, HairTealDark);
	LegL = AddPart(TEXT("LegL"), Leg, FVector(2, 2, 6), nullptr, FVector(0, -2.f, 6));
	LegR = AddPart(TEXT("LegR"), Leg, FVector(2, 2, 6), nullptr, FVector(0, 2.f, 6));

	// Torso: cream tunic, leather belt, red scarf at the collar.
	FCMVoxelGrid Body(6, 10, 7);
	Body.Box(0, 0, 0, 5, 9, 6, Tunic);
	Body.Box(0, 0, 0, 5, 9, 0, TunicShade);
	Body.Box(0, 0, 2, 5, 9, 2, Leather);
	Body.Set(5, 4, 2, Gold); Body.Set(5, 5, 2, Gold); // buckle
	Body.Box(0, 0, 6, 5, 9, 6, Scarf);
	Body.Box(5, 3, 5, 5, 6, 5, Scarf);
	Body.Box(0, 0, 3, 0, 9, 5, TunicShade); // back shading
	// Shoulder guards.
	Body.Box(1, 0, 5, 4, 0, 6, Steel);
	Body.Box(1, 9, 5, 4, 9, 6, Steel);
	Torso = AddPart(TEXT("Torso"), Body, FVector(3, 5, 0), nullptr, FVector(0, 0, 6));

	// Arms: sleeve, bare forearm, glove. Pivot at shoulder (top center).
	FCMVoxelGrid Arm(3, 3, 7);
	Arm.Box(0, 0, 4, 2, 2, 6, Tunic);
	Arm.Box(0, 0, 2, 2, 2, 3, Skin);
	Arm.Box(0, 0, 0, 2, 2, 1, Leather);
	ArmL = AddPart(TEXT("ArmL"), Arm, FVector(1.5f, 1.5f, 7), Torso, FVector(0, -6.5f, 7));
	ArmR = AddPart(TEXT("ArmR"), Arm, FVector(1.5f, 1.5f, 7), Torso, FVector(0, 6.5f, 7));

	// Head: big chibi head with teal hair swept back and up.
	FCMVoxelGrid H(11, 11, 11);
	H.Box(1, 1, 0, 9, 9, 7, Skin);
	H.Box(1, 1, 0, 9, 9, 0, SkinShade);
	// Eyes and brows on the front face (+X).
	H.Box(9, 2, 3, 9, 3, 4, Eye); H.Set(9, 3, 4, EyeWhite);
	H.Box(9, 7, 3, 9, 8, 4, Eye); H.Set(9, 7, 4, EyeWhite);
	H.Set(9, 5, 2, SkinShade); // nose hint
	// Hair: cap, back, sides, fringe.
	H.Box(0, 0, 6, 10, 10, 8, HairTeal);
	H.Box(0, 0, 1, 2, 10, 7, HairTeal);
	H.Box(0, 0, 3, 7, 0, 7, HairTeal);
	H.Box(0, 10, 3, 7, 10, 7, HairTeal);
	H.Box(9, 0, 6, 10, 10, 6, HairTealDark);
	H.Box(10, 1, 5, 10, 2, 6, HairTeal);
	H.Box(10, 5, 5, 10, 6, 6, HairTeal);
	// Spikes swept back.
	H.Box(2, 2, 9, 5, 4, 9, HairTeal); H.Box(1, 2, 10, 3, 3, 10, HairTealDark);
	H.Box(3, 6, 9, 6, 8, 9, HairTeal); H.Box(2, 7, 10, 4, 8, 10, HairTealDark);
	H.Box(6, 4, 9, 8, 6, 9, HairTeal);
	H.Box(0, 4, 2, 0, 6, 5, HairTealDark); // tail at the back
	// Crystal circlet.
	H.Box(9, 4, 6, 9, 6, 6, Crystal);
	Head = AddPart(TEXT("Head"), H, FVector(5.5f, 5.5f, 0), Torso, FVector(0, 0, 7));

	// Scarf tail fluttering behind.
	FCMVoxelGrid Tail(2, 2, 5);
	Tail.Box(0, 0, 0, 1, 1, 4, Scarf);
	Tail.Box(0, 0, 0, 1, 1, 0, ScarfShade);
	ScarfTail = AddPart(TEXT("ScarfTail"), Tail, FVector(2, 1, 5), Torso, FVector(-3, -2, 6.5f));

	// Crystal sword. Pivot at the grip; blade along +X.
	FCMVoxelGrid S(16, 3, 3);
	S.Box(0, 1, 1, 2, 1, 1, Leather);
	S.Set(0, 1, 1, Gold);
	S.Box(3, 0, 0, 3, 2, 2, Steel);
	S.Box(4, 0, 1, 14, 2, 1, Crystal);
	S.Box(4, 1, 1, 13, 1, 1, CrystalGlow);
	S.Set(15, 1, 1, CrystalGlow);
	Sword = AddPart(TEXT("Sword"), S, FVector(1, 1.5f, 1.5f), ArmR, FVector(0.5f, 0, -6));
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
	HealAction = MakeAction(TEXT("IA_Heal"), EInputActionValueType::Boolean);
	ZoomAction = MakeAction(TEXT("IA_Zoom"), EInputActionValueType::Axis1D);
	InteractAction = MakeAction(TEXT("IA_Interact"), EInputActionValueType::Boolean);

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
	Map(AttackAction, EKeys::J); Map(AttackAction, EKeys::LeftMouseButton); Map(AttackAction, EKeys::SpaceBar);
	Map(AttackAction, EKeys::Gamepad_FaceButton_Left); Map(AttackAction, EKeys::Gamepad_RightTrigger);
	Map(DodgeAction, EKeys::K); Map(DodgeAction, EKeys::LeftShift); Map(DodgeAction, EKeys::RightMouseButton);
	Map(DodgeAction, EKeys::Gamepad_FaceButton_Bottom);
	Map(HealAction, EKeys::Q); Map(HealAction, EKeys::Gamepad_FaceButton_Top);
	Map(ZoomAction, EKeys::MouseWheelAxis);
	Map(InteractAction, EKeys::E); Map(InteractAction, EKeys::Gamepad_FaceButton_Right);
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
	EIC->BindAction(HealAction, ETriggerEvent::Started, this, &ACMHero::OnHealSpell);
	EIC->BindAction(ZoomAction, ETriggerEvent::Triggered, this, &ACMHero::OnZoom);
	EIC->BindAction(InteractAction, ETriggerEvent::Started, this, &ACMHero::OnInteract);
}

bool ACMHero::IsInDialogue() const
{
	const ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	return GM && GM->IsDialogueOpen();
}

AActor* ACMHero::FindInteractTarget() const
{
	AActor* Best = nullptr;
	float BestDist = TNumericLimits<float>::Max();
	const FVector Me = GetActorLocation();
	for (TActorIterator<ACMNPC> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist2D(It->GetActorLocation(), Me);
		if (D < 200.f && D < BestDist) { Best = *It; BestDist = D; }
	}
	for (TActorIterator<ACMMemoryCrystal> It(GetWorld()); It; ++It)
	{
		const float D = FVector::Dist2D(It->GetActorLocation(), Me) - 100.f; // pedestal radius
		if (D < 200.f && D < BestDist) { Best = *It; BestDist = D; }
	}
	return Best;
}

FText ACMHero::GetInteractPrompt() const
{
	if (IsInDialogue()) return FText::GetEmpty();
	if (Cast<ACMNPC>(InteractTarget.Get())) return NSLOCTEXT("CM", "PromptTalk", "E / (B)  Talk");
	if (Cast<ACMMemoryCrystal>(InteractTarget.Get())) return NSLOCTEXT("CM", "PromptCrystal", "E / (B)  Touch the crystal");
	return FText::GetEmpty();
}

void ACMHero::OnInteract(const FInputActionValue& V)
{
	if (bDead) return;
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
		GM->StartDialogue(NPC->GetSpeakerName(), NPC->GetLines());
	}
	else if (ACMMemoryCrystal* Crystal = Cast<ACMMemoryCrystal>(InteractTarget.Get()))
	{
		Crystal->Activate(this);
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

void ACMHero::SaveState(FCMHeroState& Out) const
{
	Out.bValid = true;
	Out.Level = Level; Out.XP = XP; Out.Gold = Gold;
	Out.Health = Health; Out.MaxHealth = MaxHealth;
	Out.MP = MP; Out.MaxMP = MaxMP;
	Out.Attack = Attack; Out.ChargeSpeed = ChargeSpeed;
}

void ACMHero::LoadState(const FCMHeroState& In)
{
	Level = In.Level; XP = In.XP; Gold = In.Gold;
	MaxHealth = In.MaxHealth; Health = FMath::Clamp(In.Health, 1.f, MaxHealth);
	MaxMP = In.MaxMP; MP = FMath::Clamp(In.MP, 0.f, MaxMP);
	Attack = In.Attack; ChargeSpeed = In.ChargeSpeed;
}

void ACMHero::OnAttackPressed(const FInputActionValue& V)
{
	if (bDead || IsInDialogue()) return;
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
	if (Stage >= 1 && !bDead) { ReleaseCharge(Stage); }
}

void ACMHero::OnDodge(const FInputActionValue& V)
{
	if (bDead || IsInDialogue() || DodgeTime >= 0.f || DodgeCooldown > 0.f) return;
	FVector Dir(InputRight, -InputUp, 0);
	DodgeDir = Dir.IsNearlyZero() ? FacingVector() : Dir.GetSafeNormal();
	DodgeTime = 0.f;
	bAttackHeld = false;
	ChargeProgress = 0.f;
	LastHitTime = GetWorld()->GetTimeSeconds() - HitInvulnerability + DodgeDuration + 0.05f; // i-frames
}

void ACMHero::OnHealSpell(const FInputActionValue& V)
{
	const float Cost = 12.f;
	if (bDead || IsInDialogue() || MP < Cost || Health >= MaxHealth) return;
	MP -= Cost;
	MPRegenDelay = 3.f;
	Heal(MaxHealth * 0.35f);
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>()) { GM->ShowMessage(NSLOCTEXT("CM", "Heal", "Mending Light")); }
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
}

void ACMHero::ApplySwingHits()
{
	const FVector Facing = FacingVector();
	const FVector Center = GetActorLocation() + Facing * SwingReach * 0.5f;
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
		Hit.Damage = Attack * FMath::FRandRange(0.9f, 1.1f);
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
	StartSwing();
	const FVector Facing = FacingVector();
	const FVector Loc = GetActorLocation() + Facing * 80.f + FVector(0, 0, -30.f);
	if (ACMSlashWave* Wave = GetWorld()->SpawnActorDeferred<ACMSlashWave>(ACMSlashWave::StaticClass(),
		FTransform(Facing.Rotation(), Loc), this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Wave->Setup(Stage, Attack);
		UGameplayStatics::FinishSpawningActor(Wave, FTransform(Facing.Rotation(), Loc));
	}
	Flash(0.6f, FLinearColor(0.5f, 0.9f, 1.f));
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

ECMHitResult ACMHero::ReceiveHit(const FCMHit& Hit)
{
	const ECMHitResult R = Super::ReceiveHit(Hit);
	if (R == ECMHitResult::Damaged)
	{
		bAttackHeld = false;
		ChargeProgress = 0.f;
		Flash(1.f, FLinearColor(1.f, 0.3f, 0.3f));
	}
	return R;
}

int32 ACMHero::XPToNextLevel() const
{
	return FMath::RoundToInt(20.f * FMath::Pow((float)Level, 1.6f));
}

void ACMHero::AddXP(int32 Amount)
{
	XP += Amount;
	while (XP >= XPToNextLevel())
	{
		XP -= XPToNextLevel();
		++Level;
		MaxHealth += 8.f;
		Attack += 2.f;
		MaxMP += 4.f;
		ChargeSpeed += 0.06f;
		Health = MaxHealth;
		MP = MaxMP;
		Flash(1.f, FLinearColor(1.f, 0.9f, 0.4f));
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
	if (ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>()) { GM->OnHeroDied(this); }
}

void ACMHero::Revive(const FVector& Location)
{
	bDead = false;
	Health = MaxHealth;
	MP = MaxMP;
	BodyRoot->SetRelativeScale3D(FVector::OneVector);
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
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

	CameraArm->TargetArmLength = FMath::FInterpTo(CameraArm->TargetArmLength, CameraDistance, DeltaSeconds, 6.f);
	CameraArm->SetRelativeRotation(FRotator(CameraPitch, CameraYaw, 0));
	Camera->PostProcessSettings.DepthOfFieldFocalDistance = CameraArm->TargetArmLength;

	if (bDead) return;

	// MP regen.
	MPRegenDelay -= DeltaSeconds;
	if (MPRegenDelay <= 0.f) { RestoreMP(DeltaSeconds * 1.f); }

	// Charge.
	if (bAttackHeld)
	{
		ChargeHeldTime += DeltaSeconds;
		const float Prev = ChargeProgress;
		ChargeProgress = FMath::Clamp((ChargeHeldTime - 0.2f) * ChargeSpeed / ChargeStageTime, 0.f, 3.f);
		if (FMath::FloorToInt(ChargeProgress) > FMath::FloorToInt(Prev)) { Flash(0.5f, FLinearColor(0.5f, 0.9f, 1.f)); }
	}
	if (SwordMaterial)
	{
		const float Glow = bAttackHeld ? FMath::Clamp(ChargeProgress / 3.f, 0.f, 1.f) * (0.6f + 0.4f * FMath::Sin(GetWorld()->GetTimeSeconds() * 20.f)) : 0.f;
		SwordMaterial->SetScalarParameterValue(TEXT("Flash"), FMath::Max(Glow, FlashAmount));
		SwordMaterial->SetVectorParameterValue(TEXT("FlashColor"), FLinearColor(0.4f, 0.9f, 1.f));
	}

	// Interaction target (NPCs, Memory Crystal) for the prompt and the interact key.
	InteractTarget = FindInteractTarget();

	// Movement (frozen while a dialogue box is open).
	DodgeCooldown = FMath::Max(0.f, DodgeCooldown - DeltaSeconds);
	FVector MoveDir = IsInDialogue() ? FVector::ZeroVector : FVector(InputRight, -InputUp, 0);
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
	}
	else if (!MoveDir.IsNearlyZero())
	{
		const float SpeedScale = (bAttackHeld && ChargeHeldTime > 0.2f) ? 0.55f : (SwingTime >= 0.f ? 0.35f : 1.f);
		AddMovementInput(MoveDir, SpeedScale);
		LastMoveDir = MoveDir.GetSafeNormal();
		if (SwingTime < 0.f || SwingTime > SwingDuration * 0.7f)
		{
			FaceYaw(LastMoveDir.Rotation().Yaw, DeltaSeconds, 1440.f, true);
		}
	}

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

	Animate(DeltaSeconds, GetVelocity().Size2D());
}

void ACMHero::Animate(float DeltaSeconds, float Speed)
{
	if (!Torso) return;
	const float Moving = FMath::Clamp(Speed / WalkSpeed, 0.f, 1.f);
	WalkPhase += DeltaSeconds * (4.f + 8.f * Moving);
	const float S = FMath::Sin(WalkPhase);
	const float Leg = 38.f * S * Moving;

	LegL->SetRelativeRotation(FRotator(Leg, 0, 0));
	LegR->SetRelativeRotation(FRotator(-Leg, 0, 0));

	const float Bob = (Moving > 0.05f ? FMath::Abs(FMath::Cos(WalkPhase)) * 0.8f : FMath::Sin(WalkPhase * 0.5f) * 0.15f) * BodyVoxelSize;
	Torso->SetRelativeLocation(FVector(0, 0, 6 * BodyVoxelSize + Bob));
	ScarfTail->SetRelativeRotation(FRotator(-25.f - 30.f * Moving + 8.f * FMath::Sin(WalkPhase * 1.7f), 0, 0));

	// Arms.
	FRotator LeftArm(-30.f * S * Moving, 0, 0);
	FRotator RightArm(30.f * S * Moving + 10.f, 0, 0);
	FRotator SwordRot(-10.f, 0, 0);
	if (SwingTime >= 0.f)
	{
		const float T = FMath::Clamp(SwingTime / SwingDuration, 0.f, 1.f);
		const float Ease = 1.f - FMath::Square(1.f - T);
		const float Yaw = FMath::Lerp(75.f, -75.f, Ease) * SwingSide;
		RightArm = FRotator(85.f, Yaw, 0);
		SwordRot = FRotator(-90.f, 0, 0);
	}
	else if (bAttackHeld && ChargeHeldTime > 0.2f)
	{
		const float Shake = ChargeProgress >= 3.f ? FMath::Sin(GetWorld()->GetTimeSeconds() * 60.f) * 3.f : 0.f;
		RightArm = FRotator(160.f + Shake, 0, 0);
		SwordRot = FRotator(-90.f, 0, 0);
	}
	ArmL->SetRelativeRotation(LeftArm);
	ArmR->SetRelativeRotation(FMath::RInterpTo(ArmR->GetRelativeRotation(), RightArm, DeltaSeconds, 40.f));
	Sword->SetRelativeRotation(FMath::RInterpTo(Sword->GetRelativeRotation(), SwordRot, DeltaSeconds, 40.f));

	// Dodge squash.
	const float Squash = DodgeTime >= 0.f ? 0.75f : 1.f;
	BodyRoot->SetRelativeScale3D(FMath::VInterpTo(BodyRoot->GetRelativeScale3D(), FVector(1.f, 1.f, Squash), DeltaSeconds, 25.f));
}
