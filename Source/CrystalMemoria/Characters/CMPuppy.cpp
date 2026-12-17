// v0.8.0: the hero's puppy (see CMPuppy.h).
#include "Characters/CMPuppy.h"
#include "Combat/CMProjectile.h"
#include "World/CMChest.h"
#include "Combat/CMPickup.h"
#include "Characters/CMHero.h"
#include "Characters/CMEnemy.h"
#include "Characters/CMEnemyTypes.h"
#include "CrystalMemoria.h"
#include "Effects/CMVoxelFX.h"
#include "Game/CMGameMode.h"
#include "Game/CMPlayerController.h"
#include "Game/CMSfx.h"
#include "Voxel/CMVoxelMesher.h"
#include "Voxel/CMVoxelTypes.h"
#include "World/CMArea.h"
#include "World/CMArena.h"
#include "World/CMDayNight.h"
#include "ProceduralMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"

static TAutoConsoleVariable<float> CVarPupSnuggleAfter(TEXT("cm.Pup.SnuggleAfter"), 10.f, TEXT("Seconds the hero sleeps before the puppy curls up against him."));

namespace
{
	const FName PupRoot(TEXT("_root"));
	const FName PBody(TEXT("Body")), PHead(TEXT("Head")), PEyes(TEXT("Eyes")), PEarL(TEXT("EarL")), PEarR(TEXT("EarR")), PTail(TEXT("Tail"));
	const FName ClipIdle(TEXT("Idle")), ClipSit(TEXT("Sit")), ClipWalk(TEXT("Walk")), ClipRun(TEXT("Run")), ClipScratch(TEXT("Scratch")),
		ClipLieDown(TEXT("LieDown")), ClipSleep(TEXT("Sleep")), ClipGetUp(TEXT("GetUp")), ClipBark(TEXT("Bark"));
	const FString PupRig(TEXT("Puppy"));

	/** Following distances along the trail (cm): normally a couple of tiles, further back in a fight. */
	constexpr float FollowGap = 230.f, FightGap = 450.f;
	/** Speeds (cm/s): the clips switch from walk to run where the hero's do. */
	constexpr float RunFrom = 330.f, MaxSpeed = 780.f;

	TAutoConsoleVariable<int32> CVarPuppyDebug(TEXT("cm.Puppy.Debug"), 0, TEXT("1: log the puppy's state every second."));

	ACMPuppy* FindPuppy(UWorld* W) { return ACMPuppy::Get(W); }

	FAutoConsoleCommandWithWorldAndArgs CmdPuppyLog(TEXT("cm.Puppy.Log"), TEXT("Logs what the puppy is doing."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W)
		{
			if (ACMPuppy* P = FindPuppy(W)) { UE_LOG(LogCrystal, Log, TEXT("Puppy: %s"), *P->Describe()); }
			else { UE_LOG(LogCrystal, Log, TEXT("Puppy: none in this world")); }
		}));
	FAutoConsoleCommandWithWorldAndArgs CmdPuppyPop(TEXT("cm.Puppy.Pop"), TEXT("Makes the puppy catch up (pops in behind the hero)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* W) { if (ACMPuppy* P = FindPuppy(W)) { P->ForcePop(); } }));
	FAutoConsoleCommandWithWorldAndArgs CmdPuppyIdle(TEXT("cm.Puppy.IdleChoice"), TEXT("Next long idle: 0 scratch, 1 sleep, -1 random."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (ACMPuppy* P = FindPuppy(W)) { P->ForceIdleChoice(A.Num() ? FCString::Atoi(*A[0]) : -1); } }));
	FAutoConsoleCommandWithWorldAndArgs CmdPuppyDoor(TEXT("cm.Puppy.Door"), TEXT("Lists the house doors; with an index, puts the hero OutCm (default 250) outside that door, facing it."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
		{
			TArray<ACMHouseDoor*> Doors;
			for (TActorIterator<ACMHouseDoor> It(W); It; ++It) { Doors.Add(*It); }
			Doors.Sort([](const ACMHouseDoor& L, const ACMHouseDoor& R) { return L.GetActorLocation().X != R.GetActorLocation().X ? L.GetActorLocation().X < R.GetActorLocation().X : L.GetActorLocation().Y < R.GetActorLocation().Y; });
			for (int32 I = 0; I < Doors.Num(); ++I)
			{
				UE_LOG(LogCrystal, Log, TEXT("Puppy door %d: %s yaw %.0f shop %d shut %d"), I, *Doors[I]->GetActorLocation().ToCompactString(), Doors[I]->GetActorRotation().Yaw, Doors[I]->bShop ? 1 : 0, Doors[I]->IsShut() ? 1 : 0);
			}
			if (!A.Num()) return;
			const int32 N = FCString::Atoi(*A[0]);
			const float Out = A.Num() > 1 ? FCString::Atof(*A[1]) : 250.f;
			ACMHero* H = Cast<ACMHero>(UGameplayStatics::GetPlayerPawn(W, 0));
			if (!H || !Doors.IsValidIndex(N)) return;
			const FVector Dir = Doors[N]->GetActorRotation().Vector();
			const float Half = H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			H->TeleportTo(Doors[N]->GetActorLocation() + Dir * Out + FVector(0, 0, Half + 30.f), (-Dir).Rotation());
		}));
	// Dev: like CMAfter, but survives area changes and loads (the command runs on whatever game
	// world is current when the time comes). "+" stands for a space, as in -ExecCmds.
	FAutoConsoleCommand CmdPuppyAfter(TEXT("cm.Puppy.After"), TEXT("cm.Puppy.After Seconds Command+with+plus: runs a console command later, across level changes."),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& A)
		{
			if (A.Num() < 2) return;
			const float Seconds = FCString::Atof(*A[0]);
			FString Cmd;
			for (int32 I = 1; I < A.Num(); ++I) { Cmd += (I > 1 ? TEXT(" ") : TEXT("")) + A[I]; }
			Cmd.ReplaceInline(TEXT("+"), TEXT(" "));
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Cmd](float) -> bool
			{
				if (!GEngine) return false;
				for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
				{
					UWorld* W = Ctx.World();
					if (!W || (Ctx.WorldType != EWorldType::Game && Ctx.WorldType != EWorldType::PIE)) continue;
					if (APlayerController* PC = W->GetFirstPlayerController()) { PC->ConsoleCommand(Cmd); }
					break;
				}
				return false;
			}), FMath::Max(0.f, Seconds));
		}));
	FAutoConsoleCommandWithWorldAndArgs CmdPuppyClip(TEXT("cm.Puppy.Clip"), TEXT("Plays one Puppy clip on the spot (None: back to following)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W)
		{
			ACMPuppy* P = FindPuppy(W);
			if (!P) return;
			const FString Clip = A.Num() ? A[0] : FString(TEXT("None"));
			if (Clip == TEXT("None")) { P->SetStaged(false); return; }
			P->SetStaged(true);
			P->StagePlay(FName(*Clip));
		}));
	FAutoConsoleCommandWithWorldAndArgs CmdPuppyStill(TEXT("cm.Puppy.SkipStill"), TEXT("Counts N more seconds of the hero standing still (tests)."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* W) { if (ACMPuppy* P = FindPuppy(W)) { P->SkipStill(A.Num() ? FCString::Atof(*A[0]) : 60.f); } }));
}

ACMPuppy::ACMPuppy()
{
	PrimaryActorTick.bCanEverTick = true;
	// After the hero has moved this frame.
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	BodyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BodyRoot"));
	BodyRoot->SetupAttachment(Root);
	BodyRoot->SetRelativeScale3D(FVector(BodyScale));
	// Query-only, of a type nothing looks for, answering no channel: it never blocks, pushes or
	// gets hit by anything (the camera, swords, arrows, doors), it just gives the actor its size.
	PromptBox = CreateDefaultSubobject<UBoxComponent>(TEXT("PromptBox"));
	PromptBox->SetupAttachment(Root);
	PromptBox->InitBoxExtent(FVector(26.f, 14.f, 24.f));
	PromptBox->SetRelativeLocation(FVector(0, 0, 24.f));
	PromptBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	PromptBox->SetCollisionObjectType(ECC_Destructible);
	PromptBox->SetCollisionResponseToAllChannels(ECR_Ignore);
	PromptBox->SetGenerateOverlapEvents(false);
	PromptBox->SetCanEverAffectNavigation(false);
	PromptBox->SetHiddenInGame(true);
	SetActorEnableCollision(true);
}

ACMPuppy* ACMPuppy::Get(const UWorld* World)
{
	if (!World) return nullptr;
	for (TActorIterator<ACMPuppy> It(const_cast<UWorld*>(World)); It; ++It) { if (!It->IsActorBeingDestroyed() && !It->bPreviewModel) { return *It; } }
	return nullptr;
}

ACMPuppy* ACMPuppy::SpawnFor(ACMHero* InHero)
{
	if (!InHero || !InHero->GetWorld()) return nullptr;
	UWorld* W = InHero->GetWorld();
	if (ACMPuppy* Existing = Get(W)) { Existing->Hero = InHero; Existing->SetPetKind(InHero->ActivePet); return Existing; }
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	P.bDeferConstruction = true;
	const FVector At = InHero->GetActorLocation() - FVector(0, 0, InHero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	ACMPuppy* Pup = W->SpawnActor<ACMPuppy>(ACMPuppy::StaticClass(), FTransform(At), P);
	if (!Pup) return nullptr;
	Pup->Hero = InHero;
	Pup->PetKind = FMath::Clamp(InHero->ActivePet, 0, CMPet::Count() - 1);
	Pup->FinishSpawning(FTransform(At));
	Pup->AddTickPrerequisiteActor(InHero);
	UE_LOG(LogCrystal, Log, TEXT("Puppy: spawned with the hero at %s"), *At.ToString());
	return Pup;
}

const TArray<FName>& ACMPuppy::RigBones()
{
	static const TArray<FName> B = { PupRoot, PBody, PHead, PEyes, PEarL, PEarR, FName(TEXT("LegFL")), FName(TEXT("LegFR")),
		FName(TEXT("LegBL")), FName(TEXT("LegBR")), PTail, FName(TEXT("Jaw")), FName(TEXT("Tongue")) };
	return B;
}

void ACMPuppy::BeginPlay()
{
	Super::BeginPlay();
	AnimBase.Rig = AnimOver.Rig = StageLayer.Rig = PupRig;
	BuildBody();
	Yaw = GetActorRotation().Yaw;
	NextSound = FMath::FRandRange(20.f, 40.f);
}

// ---------------------------------------------------------------------------------------------
// Body: rigid voxel parts from Content/Models/Puppy.cmmodel.json
// ---------------------------------------------------------------------------------------------

void ACMPuppy::SetPetKind(int32 Kind)
{
	Kind = FMath::Clamp(Kind, 0, CMPet::Count() - 1);
	if (Kind == PetKind && Parts.Num() > 0) return;
	PetKind = Kind;
	if (!HasActorBegunPlay()) return; // BeginPlay builds it
	// Whatever the last pet was doing ends here; the new one carries on with its order.
	ACMHero* H = Hero.Get();
	if (!bStaged && H && Activity != EAct::None) { EndActivity(H, false); }
	PetTime = -1.f; PetLength = 1.4f; bPetPickUp = false;
	AnimOver.Stop(0.f);
	BuildBody();
	if (!bStaged && !bPreviewModel && !bAway)
	{
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->Dust(GetActorLocation(), 10, 45.f, 4.f, 0.45f); }
	}
}

void ACMPuppy::SetBodyBrightness(float B)
{
	if (Material) { Material->SetScalarParameterValue(TEXT("BodyBrightness"), B); }
}

void ACMPuppy::SetShaded(bool bShaded)
{
	bShadedLight = bShaded;
	for (const auto& It : Parts) { if (It.Value) { It.Value->SetLightingChannels(!bShaded, bShaded, false); } }
}

bool ACMPuppy::BuildBody()
{
	const CMPet::FDef& Def = CMPet::Def(PetKind);
	// A rebuild (another pet): the old parts go; props riding on them drop back to the root, hidden.
	if (FetchArrow) { FetchArrow->DestroyComponent(); FetchArrow = nullptr; }
	TSet<USceneComponent*> OldParts;
	for (const auto& It : Parts) { if (It.Value) { OldParts.Add(It.Value.Get()); } }
	for (USceneComponent* Old : OldParts)
	{
		const TArray<TObjectPtr<USceneComponent>> Kids = Old->GetAttachChildren();
		for (USceneComponent* K : Kids)
		{
			if (K && !OldParts.Contains(K)) { K->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform); K->SetVisibility(false, true); }
		}
	}
	for (USceneComponent* Old : OldParts) { Old->DestroyComponent(); }
	Parts.Reset();
	RestLoc.Reset();
	RestHidden.Reset();
	BodyScale = CMPet::BodyScaleOf(PetKind);
	BodyRoot->SetRelativeScale3D(FVector(BodyScale));
	PromptBox->SetBoxExtent(FVector(26.f, 14.f, 24.f) * (BodyScale / 0.85f));
	PromptBox->SetRelativeLocation(FVector(0, 0, 24.f * (BodyScale / 0.85f)));

	const FString Path = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Models"), Def.Model);
	FString Text;
	TSharedPtr<FJsonObject> J;
	if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) || !J.IsValid())
	{
		UE_LOG(LogCrystal, Error, TEXT("Puppy: can't read %s"), *Path);
		return false;
	}
	if (UMaterialInterface* Base = Material ? nullptr : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Voxel/M_Voxel.M_Voxel")))
	{
		Material = UMaterialInstanceDynamic::Create(Base, this);
		Material->SetScalarParameterValue(TEXT("BodyBrightness"), 0.1f);
	}
	// In rig units: a bigger pet's model is brought to the puppy's size, so the Puppy clips fit it.
	const float Vox = (J->HasField(TEXT("voxelSize")) ? (float)J->GetNumberField(TEXT("voxelSize")) : 3.f) * Def.RigScale;
	TArray<uint8> Pal;
	for (const TSharedPtr<FJsonValue>& CV : J->GetArrayField(TEXT("palette")))
	{
		const TArray<TSharedPtr<FJsonValue>>& C = CV->AsArray();
		const FColor Col((uint8)C[0]->AsNumber(), (uint8)C[1]->AsNumber(), (uint8)C[2]->AsNumber());
		Pal.Add(Pal.Num() == 0 ? (uint8)0 : CMPal::AddColor(Col));
	}
	auto Vec = [](const TSharedPtr<FJsonObject>& O, const TCHAR* F)
	{
		const TArray<TSharedPtr<FJsonValue>>& A = O->GetArrayField(F);
		return FVector(A[0]->AsNumber(), A[1]->AsNumber(), A[2]->AsNumber());
	};
	TMap<FName, USceneComponent*> Comps;
	for (const TSharedPtr<FJsonValue>& PV : J->GetArrayField(TEXT("parts")))
	{
		const TSharedPtr<FJsonObject> P = PV->AsObject();
		const FName Name(*P->GetStringField(TEXT("name")));
		FString ParentName;
		const bool bHasParent = P->TryGetStringField(TEXT("parent"), ParentName) && !ParentName.IsEmpty();
		if (!bHasParent || Name == TEXT("Root")) { Comps.Add(Name, BodyRoot); continue; }
		const FVector Size = Vec(P, TEXT("size")), Pivot = Vec(P, TEXT("pivot")), Offset = Vec(P, TEXT("offset"));
		FCMVoxelGrid G(FMath::RoundToInt(Size.X), FMath::RoundToInt(Size.Y), FMath::RoundToInt(Size.Z));
		TArray<uint8> Bytes;
		FBase64::Decode(P->GetStringField(TEXT("voxels")), Bytes);
		int32 K = 0;
		for (int32 I = 0; I + 1 < Bytes.Num(); I += 2)
		{
			const uint8 Col = Pal.IsValidIndex(Bytes[I + 1]) ? Pal[Bytes[I + 1]] : 0;
			for (int32 N = 0; N < Bytes[I] && K < G.Data.Num(); ++N) { G.Data[K++] = Col; }
		}
		USceneComponent* Parent = Comps.FindRef(FName(*ParentName));
		UProceduralMeshComponent* Part = NewObject<UProceduralMeshComponent>(this, MakeUniqueObjectName(this, UProceduralMeshComponent::StaticClass(), Name));
		Part->SetupAttachment(Parent ? Parent : BodyRoot.Get());
		Part->SetRelativeLocation(Offset * Vox);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(true);
		if (bShadedLight) { Part->SetLightingChannels(false, true, false); }
		Part->RegisterComponent();
		CMVoxelMesher::BuildSection(Part, 0, G, Vox, -Pivot * Vox, false, Material);
		Parts.Add(Name, Part);
		RestLoc.Add(Name, Offset * Vox);
		bool bRestHidden = false;
		if (P->TryGetBoolField(TEXT("hidden"), bRestHidden) && bRestHidden) { RestHidden.Add(Name); Part->SetVisibility(false, false); }
		Comps.Add(Name, Part);
	}
	UE_LOG(LogCrystal, Log, TEXT("Puppy: %s, %d parts from %s (scale %.2f)"), Def.Name, Parts.Num(), *Path, BodyScale);
	return Parts.Num() > 0;
}

// ---------------------------------------------------------------------------------------------
// Tick
// ---------------------------------------------------------------------------------------------

void ACMPuppy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.1f);
	if (bStaged)
	{
		Animate(Dt);
		return;
	}
	ACMHero* H = Hero.Get();
	if (!H) { H = Cast<ACMHero>(UGameplayStatics::GetPlayerPawn(this, 0)); Hero = H; if (H) { AddTickPrerequisiteActor(H); } }
	if (!H) { Animate(Dt); return; }

	if (GetWorld()->GetTimeSeconds() >= NextScan) { ScanSurroundings(H); NextScan = GetWorld()->GetTimeSeconds() + 0.5f; }
	UpdateTrail(H, Dt);
	const FVector Before = GetActorLocation();
	TickOrder(H, Dt);
	TickNeeds(H, Dt); // v0.8.0 (Matt): hunger, play, energy and love, at home too
	if (bAway) { Speed = 0.f; return; } // gone home to town: nothing here until he goes back
	// He has slept a while: it comes and curls up against him.
	if (Activity == EAct::None && Order == EOrder::Follow && !bFightNear && H->AsleepFor() >= CVarPupSnuggleAfter.GetValueOnGameThread() && FVector::Dist2D(HeroFeet(H), GetActorLocation()) < 900.f
		&& CMAnim::FLibrary::Get().Find(PupRig, FName(TEXT("SnuggleIn"))) && CMAnim::FLibrary::Get().Find(PupRig, FName(TEXT("SnuggleSleep"))))
	{
		StartActivity(EAct::Snuggle, H);
	}
	TickSwimUrge(H, Dt);
	if (Activity != EAct::None || Order != EOrder::Follow) { TickActivity(H, Dt); }
	else { Follow(H, Dt); }
	const bool bMoving = Speed > 12.f || bHopping;
	UpdateIdle(H, Dt, bMoving);
	TickReactions(H, Dt);

	// A little hop of joy coming out of a building.
	if (const ACMArea* A = GetArea())
	{
		const int32 House = A->HouseAt(GetActorLocation());
		if (LastHouse >= 0 && House < 0 && JoyHop < 0.f && !bHopping && (Mode == EMode::Move || Mode == EMode::Stand)) { JoyHop = 0.f; }
		LastHouse = House;
	}
	if (JoyHop >= 0.f) { JoyHop += Dt; if (JoyHop > 0.42f) { JoyHop = -1.f; } }
	if (PetTime >= 0.f) { PetTime += Dt; if (PetTime > PetLength) { PetTime = -1.f; PetLength = 1.4f; bPetPickUp = false; } }

	// Sounds: now and then while trotting along, never in a dialogue or a cutscene.
	RunTime = Speed > RunFrom ? RunTime + Dt : 0.f;
	// After a long run (several seconds without a break), it stops and pants a while, if the
	// Studio made a Panting clip; running on again ends it.
	{
		static const FName ClipPant(TEXT("Panting"));
		if (Speed > RunFrom) { LongRun += Dt; }
		else if (Speed > 15.f) { LongRun = FMath::Max(0.f, LongRun - Dt * 0.5f); }
		if (Speed < 15.f && LongRun >= 5.f && Mode != EMode::Sleep && Mode != EMode::LieDown)
		{
			LongRun = 0.f;
			if (React(ClipPant, 10.f, TEXT("after a long run"))) { PantLeft = FMath::FRandRange(3.f, 4.5f); }
		}
		else if (Speed < 15.f && LongRun > 0.f && Speed >= 0.f) { LongRun = FMath::Max(0.f, LongRun - Dt * 2.f); }
		if (PantLeft > 0.f)
		{
			PantLeft -= Dt;
			if (AnimOver.Current != ClipPant || AnimOver.TargetWeight <= 0.f) { PantLeft = 0.f; }
			else if (PantLeft <= 0.f || Speed > RunFrom) { PantLeft = 0.f; AnimOver.Stop(0.4f); }
		}
	}
	if (Mode == EMode::Move && Speed > 40.f)
	{
		NextSound -= Dt;
		if (NextSound <= 0.f)
		{
			if (CanMakeSound(H))
			{
				if (RunTime > 2.f && FMath::FRand() < 0.5f) { CMSfx::PlayAt(this, TEXT("PupPant"), GetActorLocation(), 0.3f, 1.f, 0.05f); }
				else { Yip(); }
				NextSound = FMath::FRandRange(20.f, 40.f);
			}
			else { NextSound = 3.f; }
		}
	}

	Animate(Dt);
	if (CVarPuppyDebug.GetValueOnGameThread() > 0)
	{
		static double Last = 0.0;
		if (FPlatformTime::Seconds() - Last > 1.0) { Last = FPlatformTime::Seconds(); UE_LOG(LogCrystal, Log, TEXT("Puppy: %s"), *Describe()); }
	}
	(void)Before;
}

FString ACMPuppy::Describe() const
{
	static const TCHAR* Names[] = { TEXT("Move"), TEXT("Stand"), TEXT("Sit"), TEXT("Scratch"), TEXT("LieDown"), TEXT("Sleep"), TEXT("GetUp") };
	const ACMHero* H = Hero.Get();
	const FVector HF = H ? HeroFeet(H) : FVector::ZeroVector;
	return FString::Printf(TEXT("mode=%s clip=%s speed=%.0f lag=%.0f gap=%.0f dist=%.0f dz=%.0f still=%.1f blocked=%d(%.1fs) hop=%d pop=%d hold=%d fight=%d crumbs=%d at=(%.0f %.0f %.0f) staged=%d calm=%.1f act=%s away=%d"),
		Names[(int32)Mode], *AnimBase.Current.ToString(), Speed, HeroD - PathD, Gap, H ? FVector::Dist2D(HF, GetActorLocation()) : -1.f,
		H ? GetActorLocation().Z - HF.Z : 0.f, HeroStill, bBlocked ? 1 : 0, BlockedTime, bHopping ? 1 : 0, bWantPop ? 1 : 0, bHoldActive ? 1 : 0,
		bFightNear ? 1 : 0, Trail.Num(), GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z, bStaged ? 1 : 0, FightCalm, *ActivityName().ToString(), bAway ? 1 : 0);
}

// ---------------------------------------------------------------------------------------------
// The trail
// ---------------------------------------------------------------------------------------------

FVector ACMPuppy::HeroFeet(const ACMHero* H) const
{
	return H->GetActorLocation() - FVector(0, 0, H->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

const ACMArea* ACMPuppy::GetArea() const
{
	CachedArea = ACMArea::Current(this); // v0.7.9: the region the hero is in
	return CachedArea.Get();
}

bool ACMPuppy::IsDeepAt(const FVector& Feet) const
{
	const ACMArea* Area = GetArea();
	if (!Area) return false;
	const FIntPoint T = Area->WorldToTile(Feet);
	const TCHAR Ter = Area->GetMap().TerrainAt(T.X, T.Y);
	const float SurfaceZ = Area->TileToWorld(T).Z - 12.5f; // one voxel below the banks, as for the hero
	// Deep water (the hero's own test), and for short legs, shallows deeper than a paw.
	if (Ter == TEXT('W')) { return Feet.Z < SurfaceZ + 5.f; }
	if (Ter == TEXT('w')) { return Feet.Z < SurfaceZ - 10.f; }
	return false;
}

void ACMPuppy::AddCrumb(const FVector& P, uint8 Flags)
{
	FCrumb C;
	C.P = P;
	C.Flags = Flags;
	C.D = Trail.Num() ? Trail.Last().D + FVector::Dist(Trail.Last().P, P) : 0.0;
	Trail.Add(C);
}

void ACMPuppy::UpdateTrail(ACMHero* H, float Dt)
{
	const FVector F = HeroFeet(H);
	const UCharacterMovementComponent* M = H->GetCharacterMovement();
	uint8 Flags = 0;
	if (M && M->IsFalling()) { Flags |= CrumbAir; }
	if (H->IsDrowning() || IsDeepAt(F)) { Flags |= CrumbDeep; }
	if (!bHaveHero || Trail.Num() == 0)
	{
		Trail.Reset();
		AddCrumb(F, Flags);
		HeroD = PathD = 0.0;
		LastHeroFeet = F;
		bHaveHero = true;
		return;
	}
	if (FVector::Dist(F, LastHeroFeet) > 300.f)
	{
		// He jumped across the map (a respawn, the bank after a dunk, a dev teleport): start a
		// new trail there and catch up.
		UE_LOG(LogCrystal, Log, TEXT("Puppy: the hero moved %.0f cm at once, catching up"), FVector::Dist(F, LastHeroFeet));
		Trail.Reset();
		AddCrumb(F, Flags);
		HeroD = PathD = 0.0;
		LastHeroFeet = F;
		bHopping = false;
		bWantPop = true; PopWait = 0.f;
		return;
	}
	LastHeroFeet = F;
	const FCrumb& Last = Trail.Last();
	if (FVector::Dist(F, Last.P) >= 12.f || Flags != Last.Flags) { AddCrumb(F, Flags); }
	HeroD = Trail.Last().D + FVector::Dist(Trail.Last().P, F);

	// Forget the trail well behind the puppy (keeping a little, and plenty while it is stuck).
	const int32 Cur = CrumbIndexAt(PathD - 100.0);
	if (Cur > 600) { Trail.RemoveAt(0, Cur, EAllowShrinking::No); }
	if (Trail.Num() > 8000)
	{
		Trail.RemoveAt(0, Trail.Num() - 8000, EAllowShrinking::No);
		if (PathD < Trail[0].D) { bWantPop = true; }
	}
}

int32 ACMPuppy::CrumbIndexAt(double D) const
{
	// The last crumb at or before D (binary search; the distances only grow).
	int32 Lo = 0, Hi = Trail.Num() - 1;
	if (Hi < 0) return 0;
	if (D <= Trail[0].D) return 0;
	while (Lo < Hi)
	{
		const int32 Mid = (Lo + Hi + 1) / 2;
		if (Trail[Mid].D <= D) { Lo = Mid; } else { Hi = Mid - 1; }
	}
	return Lo;
}

FVector ACMPuppy::TrailPoint(double D) const
{
	if (Trail.Num() == 0) return GetActorLocation();
	const int32 I = CrumbIndexAt(D);
	if (I >= Trail.Num() - 1) return Trail.Last().P;
	const FCrumb& A = Trail[I];
	const FCrumb& B = Trail[I + 1];
	const double Len = B.D - A.D;
	const float U = Len > 0.01 ? (float)FMath::Clamp((D - A.D) / Len, 0.0, 1.0) : 1.f;
	return FMath::Lerp(A.P, B.P, U);
}

bool ACMPuppy::IsBlockedCrumb(const FCrumb& C) const
{
	if (C.Flags != 0) return true;
	return bHoldActive && FVector::Dist2D(C.P, SnapperHome) < HoldRadius;
}

bool ACMPuppy::GroundAt(const FVector& P, float& OutZ) const
{
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(CMPuppyGround), false, this);
	if (const AActor* H = Hero.Get()) { Q.AddIgnoredActor(H); }
	if (GetWorld()->LineTraceSingleByObjectType(Hit, P + FVector(0, 0, 60.f), P - FVector(0, 0, 160.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q))
	{
		OutZ = Hit.ImpactPoint.Z;
		return true;
	}
	return false;
}

bool ACMPuppy::IsOnScreen(const FVector& P) const
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) return true;
	FVector2D S;
	if (!PC->ProjectWorldLocationToScreen(P + FVector(0, 0, 25.f), S, false)) return false;
	int32 VX = 0, VY = 0;
	PC->GetViewportSize(VX, VY);
	const float M = 40.f;
	return S.X > -M && S.Y > -M && S.X < VX + M && S.Y < VY + M;
}

// ---------------------------------------------------------------------------------------------
// Following
// ---------------------------------------------------------------------------------------------

bool ACMPuppy::PlaceNear(ACMHero* H)
{
	const FVector F = HeroFeet(H);
	FVector Back = -H->GetFacing().GetSafeNormal2D();
	if (Back.IsNearlyZero()) { Back = FVector(-1, 0, 0); }
	FVector Spot = F;
	bool bFound = false;
	// He is inside the Snapper's clearing (a teleport, a load or a respawn put him there): wait at
	// its edge on his side instead of appearing next to him in the fight.
	if (bHoldActive && FVector::Dist2D(F, SnapperHome) < HoldRadius + 100.f)
	{
		FVector Out = (F - SnapperHome).GetSafeNormal2D();
		if (Out.IsNearlyZero()) { Out = Back; }
		for (const float Ang : { 0.f, 25.f, -25.f, 50.f, -50.f, 80.f, -80.f })
		{
			FVector C = SnapperHome + Out.RotateAngleAxis(Ang, FVector::UpVector) * (HoldRadius + 80.f);
			C.Z = F.Z;
			float Z;
			if (!GroundAt(C, Z) || IsDeepAt(FVector(C.X, C.Y, Z))) continue;
			C.Z = Z;
			Spot = C; bFound = true;
			break;
		}
	}
	for (const float Dist : { 160.f, 115.f, 75.f })
	{
		if (bFound) break;
		for (const float Ang : { 0.f, 40.f, -40.f, 80.f, -80.f, 130.f, -130.f, 180.f })
		{
			FVector C = F + Back.RotateAngleAxis(Ang, FVector::UpVector) * Dist;
			float Z;
			if (!GroundAt(C, Z) || FMath::Abs(Z - F.Z) > 35.f) continue;
			C.Z = Z;
			if (IsDeepAt(C)) continue;
			// Never through a wall or a fence from where he stands.
			FCollisionQueryParams Q(SCENE_QUERY_STAT(CMPuppyPlace), false, this);
			Q.AddIgnoredActor(H);
			if (GetWorld()->LineTraceTestByObjectType(F + FVector(0, 0, 35.f), C + FVector(0, 0, 35.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q)) continue;
			Spot = C; bFound = true;
			break;
		}
		if (bFound) break;
	}
	// A short straight trail from the spot to his feet.
	Trail.Reset();
	const float Len = FVector::Dist(Spot, F);
	const int32 N = FMath::Max(1, FMath::CeilToInt(Len / 12.f));
	for (int32 I = 0; I <= N; ++I) { AddCrumb(FMath::Lerp(Spot, F, (float)I / N), 0); }
	HeroD = Trail.Last().D;
	PathD = 0.0;
	LastHeroFeet = F;
	bHaveHero = true;
	SetActorLocation(Spot);
	Yaw = (F - Spot).GetSafeNormal2D().IsNearlyZero() ? H->GetFacing().Rotation().Yaw : (F - Spot).Rotation().Yaw;
	SetActorRotation(FRotator(0, Yaw, 0));
	Speed = 0.f;
	UE_LOG(LogCrystal, Log, TEXT("Puppy: placed %s the hero (%.0f cm away)"), bFound ? TEXT("beside") : TEXT("at the feet of"), Len);
	return true;
}

void ACMPuppy::RejoinTrail(ACMHero* H)
{
	if (!H) return;
	const FVector F = HeroFeet(H);
	const FVector Spot = GetActorLocation();
	Trail.Reset();
	const float Len = FVector::Dist(Spot, F);
	const int32 N = FMath::Max(1, FMath::CeilToInt(Len / 12.f));
	for (int32 I = 0; I <= N; ++I) { AddCrumb(FMath::Lerp(Spot, F, (float)I / N), 0); }
	HeroD = Trail.Last().D;
	PathD = 0.0;
	LastHeroFeet = F;
	bHaveHero = true;
	bPlaced = true;
}

bool ACMPuppy::PopIn(ACMHero* H, bool bAllowOnScreen)
{
	// Walk back along his trail from his feet: the first good crumb that is off-screen, a fair way
	// behind him and not past a jump, deep water or the boss's clearing.
	int32 Best = -1, Farthest = -1;
	const double MinBack = Gap + 40.0;
	for (int32 J = Trail.Num() - 1; J >= 0; --J)
	{
		if (IsBlockedCrumb(Trail[J])) break;
		if (HeroD - Trail[J].D < MinBack) continue;
		if (HeroD - Trail[J].D > 2400.0) break;
		Farthest = J;
		if (!IsOnScreen(Trail[J].P)) { Best = J; break; }
	}
	bool bShow = false;
	if (Best < 0 && bAllowOnScreen) { Best = Farthest; bShow = true; }
	if (Best < 0)
	{
		if (!bAllowOnScreen) return false;
		PlaceNear(H);
		bShow = true;
	}
	else
	{
		PathD = Trail[Best].D;
		SetActorLocation(Trail[Best].P);
		const FVector Ahead = TrailPoint(PathD + 30.0) - Trail[Best].P;
		if (!Ahead.IsNearlyZero(1.f)) { Yaw = Ahead.Rotation().Yaw; }
		SetActorRotation(FRotator(0, Yaw, 0));
	}
	Speed = 0.f;
	bHopping = false;
	BlockedTime = 0.f;
	FarTime = 0.f;
	if (Mode != EMode::Move && Mode != EMode::Stand) { SetMode(EMode::Stand); }
	if (bShow)
	{
		if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->DustRing(GetActorLocation(), 10, 70.f, 4.f, 0.45f); }
	}
	UE_LOG(LogCrystal, Log, TEXT("Puppy: popped in %s, %.0f cm behind the hero along his trail"), bShow ? TEXT("on screen") : TEXT("off screen"), HeroD - PathD);
	return true;
}

void ACMPuppy::SkipLoops()
{
	// When his trail comes back past the puppy (he turned round in a shop aisle), take the shortcut
	// instead of walking the whole loop.
	const FVector Me = GetActorLocation();
	const int32 I = CrumbIndexAt(PathD);
	int32 Best = -1;
	for (int32 J = I + 1; J < Trail.Num(); ++J)
	{
		const FCrumb& C = Trail[J];
		if (C.D < PathD + 80.0 || C.Flags != 0) continue;
		if (FVector::DistSquared2D(C.P, Me) < 35.f * 35.f && FMath::Abs(C.P.Z - Me.Z) < 25.f) { Best = J; }
	}
	if (Best >= 0)
	{
		PathD = FMath::Min(Trail[Best].D, HeroD);
	}
}

void ACMPuppy::Follow(ACMHero* H, float Dt)
{
	if (!bPlaced) { bPlaced = PlaceNear(H); return; }
	Gap = bFightNear ? FightGap : FollowGap;
	const FVector Feet = HeroFeet(H);

	if (bHopping)
	{
		HopTime += Dt;
		const float U = FMath::Clamp(HopTime / HopDur, 0.f, 1.f);
		const FVector P = FMath::Lerp(HopFrom, HopTo, U) + FVector(0, 0, FMath::Sin(U * PI) * HopHeight);
		Speed = FVector::Dist2D(HopFrom, HopTo) / FMath::Max(0.1f, HopDur);
		SetActorLocation(P);
		if (U >= 1.f)
		{
			bHopping = false;
			PathD = HopToD;
			if (UCMVoxelFX* FX = UCMVoxelFX::Get(this)) { FX->Dust(HopTo, 4, 40.f, 3.f, 0.35f); }
		}
		return;
	}

	if (bWantPop)
	{
		PopWait += Dt;
		// Off-screen if it can; after a few seconds anywhere along the trail (or beside him), and
		// sooner when he has not walked anywhere yet (there is no trail behind him to hide on).
		const bool bHeroSafe = !(H->GetCharacterMovement() && H->GetCharacterMovement()->IsFalling()) && !H->IsDrowning() && !IsDeepAt(Feet);
		if (bHeroSafe && !H->IsDead() && PopIn(H, PopWait > 3.5f || (PopWait > 1.f && HeroD < Gap + 40.0))) { bWantPop = false; PopWait = 0.f; }
		else { Speed = FMath::FInterpTo(Speed, 0.f, Dt, 8.f); return; }
	}

	if (GetWorld()->GetTimeSeconds() >= NextLoopCheck) { SkipLoops(); NextLoopCheck = GetWorld()->GetTimeSeconds() + 0.25f; }

	const bool bFrozen = Mode == EMode::LieDown || Mode == EMode::Sleep || Mode == EMode::GetUp || H->IsDead();
	const double Lag = HeroD - PathD;
	const bool bHeroInHold = bHoldActive && FVector::Dist2D(Feet, SnapperHome) < HoldRadius + 100.f;
	if (!bHeroInHold && (Lag > 1800.0 || FVector::Dist(GetActorLocation(), Feet) > 2400.f)) { FarTime += Dt; } else { FarTime = 0.f; }
	if (FarTime > 0.5f) { bWantPop = true; PopWait = 0.f; FarTime = 0.f; return; }

	const float HeroSpeed = H->GetVelocity().Size2D();
	float Desired = 0.f;
	if (!bFrozen && Lag > Gap)
	{
		Desired = FMath::Min(HeroSpeed + (float)(Lag - Gap) * 2.2f, MaxSpeed);
		if (Lag - Gap > 8.0) { Desired = FMath::Max(Desired, 70.f); }
	}
	Speed = FMath::FInterpTo(Speed, Desired, Dt, Desired > Speed ? 5.f : 9.f);
	if (Desired <= 0.f && Speed < 8.f) { Speed = 0.f; }

	// Along the trail, never past him, stopping at anything it can't cross.
	double Target = FMath::Min(PathD + Speed * Dt, HeroD - 30.0);
	Target = FMath::Max(Target, PathD);
	bBlocked = false;
	const int32 I = CrumbIndexAt(PathD);
	for (int32 J = I + 1; J < Trail.Num() && Trail[J].D <= Target + 13.0; ++J)
	{
		if (!IsBlockedCrumb(Trail[J])) continue;
		const FCrumb& From = Trail[J - 1];
		Target = FMath::Min(Target, From.D);
		bBlocked = true;
		if ((Trail[J].Flags & CrumbAir) && !(Trail[J].Flags & CrumbDeep) && !(bHoldActive && FVector::Dist2D(Trail[J].P, SnapperHome) < HoldRadius))
		{
			// A jump: hop over it if it is a small one (a fence, a little gap, a drop off a ledge).
			// Not up onto higher ground: that takes the Jumping Boots, so it pops in up there.
			int32 K = J;
			while (K < Trail.Num() && Trail[K].Flags != 0) { ++K; }
			if (K < Trail.Num() && !IsBlockedCrumb(Trail[K]) && PathD >= From.D - 20.0)
			{
				const float Across = FVector::Dist2D(From.P, Trail[K].P);
				const float Rise = Trail[K].P.Z - From.P.Z;
				if (Across < 330.f && Rise < 25.f && Rise > -170.f)
				{
					bHopping = true;
					HopFrom = GetActorLocation();
					HopTo = Trail[K].P;
					HopToD = Trail[K].D;
					HopTime = 0.f;
					HopDur = FMath::Clamp(Across / 420.f, 0.28f, 0.6f);
					HopHeight = FMath::Max(18.f, Rise + 24.f);
					Yaw = (HopTo - HopFrom).GetSafeNormal2D().IsNearlyZero() ? Yaw : (HopTo - HopFrom).Rotation().Yaw;
					bBlocked = false;
					BlockedTime = 0.f;
					return;
				}
			}
		}
		break;
	}
	const double Moved = Target - PathD;
	PathD = Target;
	const bool bHeroSafe = !(H->GetCharacterMovement() && H->GetCharacterMovement()->IsFalling()) && !H->IsDrowning() && !IsDeepAt(Feet);
	if (bBlocked && Lag > Gap * 0.5) { BlockedTime += Dt; } else { BlockedTime = 0.f; }
	// Stuck behind a jump it can't make, at the shore, or outside the clearing once he's left it: pop.
	if (BlockedTime > 3.f && bHeroSafe && !bHeroInHold && !H->IsDead()) { bWantPop = true; PopWait = 0.f; BlockedTime = 0.f; }

	const FVector Old = GetActorLocation();
	const FVector P = TrailPoint(PathD);
	SetActorLocation(P);
	if (Dt > 0.f) { Speed = FMath::Max(0.f, FMath::Min(Speed, (float)(Moved / Dt) + 1.f)); } // backing off a shore it stepped onto counts as standing

	// Face the way it walks; standing, turn to look at him.
	float WantYaw = Yaw;
	const FVector Ahead = TrailPoint(PathD + 25.0) - P;
	if (Speed > 12.f && !Ahead.IsNearlyZero(2.f)) { WantYaw = Ahead.Rotation().Yaw; }
	else if (!bFrozen && FVector::Dist2D(Feet, P) > 40.f) { WantYaw = (Feet - P).Rotation().Yaw; }
	const float TurnRate = Speed > 12.f ? 540.f : 160.f;
	Yaw = FMath::FixedTurn(Yaw, WantYaw, TurnRate * Dt);
	SetActorRotation(FRotator(0, Yaw, 0));
	(void)Old;
}

void ACMPuppy::ScanSurroundings(ACMHero* H)
{
	const FVector F = HeroFeet(H);
	bFightNear = false;
	NearestEnemy = 1e9f;
	for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It)
	{
		if (It->IsDead() || It->IsHidden()) continue;
		if (It->IsA(ACMCrystalSnapper::StaticClass())) continue; // the clearing has its own rule
		const float DP = FVector::Dist2D(It->GetActorLocation(), GetActorLocation());
		if (DP < NearestEnemy) { NearestEnemy = DP; NearestEnemyAt = It->GetActorLocation(); }
		// A fight: an enemy close enough to be after him (its aggro range, a little more).
		if (FVector::Dist2D(It->GetActorLocation(), F) < FMath::Clamp(It->AggroRadius + 150.f, 750.f, 1100.f)) { bFightNear = true; }
	}
	// The Giant Crystal Snapper: wait outside its clearing until it's beaten.
	ACMCrystalSnapper* S = nullptr;
	for (TActorIterator<ACMCrystalSnapper> It(GetWorld()); It; ++It) { if (!It->IsDead()) { S = *It; break; } }
	if (S)
	{
		if (Snapper.Get() != S)
		{
			Snapper = S;
			SnapperHome = S->GetActorLocation();
			float TreeDist = 0.f;
			for (TActorIterator<ACMArenaTree> It(GetWorld()); It; ++It)
			{
				const float D = FVector::Dist2D(It->GetActorLocation(), SnapperHome);
				if (D < 4000.f && (TreeDist <= 0.f || D < TreeDist)) { TreeDist = D; }
			}
			HoldRadius = FMath::Max(1450.f, TreeDist + 220.f);
			UE_LOG(LogCrystal, Log, TEXT("Puppy: the Snapper's clearing at %s, waiting %.0f cm out"), *SnapperHome.ToString(), HoldRadius);
		}
		bHoldActive = true;
	}
	else
	{
		if (bHoldActive) { UE_LOG(LogCrystal, Log, TEXT("Puppy: the Snapper is beaten, back to the hero")); }
		bHoldActive = false;
		Snapper = nullptr;
	}
	// Holding back only while he is at the clearing (the Snapper being alive somewhere in the
	// meadow mustn't turn off its games, cover and reactions everywhere else).
	bHolding = bHoldActive && FVector::Dist2D(F, SnapperHome) < HoldRadius + 100.f;
}

// ---------------------------------------------------------------------------------------------
// Idle life
// ---------------------------------------------------------------------------------------------

void ACMPuppy::SetMode(EMode M)
{
	if (M == Mode) return;
	Mode = M;
	ModeTime = 0.f;
	bModeChanged = true;
}

void ACMPuppy::UpdateIdle(ACMHero* H, float Dt, bool bMoving)
{
	ModeTime += Dt;
	bool bHeroMoving = H->GetVelocity().Size2D() > 25.f || H->IsDead();
	// Waiting or at home it keeps its own time: only him walking up close wakes it.
	const bool bOwnSpot = Order != EOrder::Follow && Activity == EAct::None;
	if (bOwnSpot) { bHeroMoving = bHeroMoving && FVector::Dist2D(HeroFeet(H), GetActorLocation()) < 450.f; }
	if (Activity != EAct::None && Activity != EAct::Cover) { bHeroMoving = true; } // busy: no naps
	HeroStill = bHeroMoving ? 0.f : HeroStill + Dt;
	if (bHeroMoving) { bScratched = false; }

	switch (Mode)
	{
	case EMode::GetUp:
		if (ModeTime > 0.75f) { SetMode(EMode::Stand); }
		return;
	case EMode::LieDown:
	case EMode::Sleep:
		if (HeroStill <= 0.f)
		{
			SetMode(EMode::GetUp);
			if (CanMakeSound(H)) { CMSfx::PlayAt(this, TEXT("PupWhine"), GetActorLocation(), 0.32f, FMath::FRandRange(0.97f, 1.08f), 0.f); }
			UE_LOG(LogCrystal, Log, TEXT("Puppy: wakes up"));
			return;
		}
		if (Mode == EMode::LieDown && ModeTime > 1.f) { SetMode(EMode::Sleep); UE_LOG(LogCrystal, Log, TEXT("Puppy: asleep")); }
		if (Mode == EMode::Sleep && GetWorld()->GetTimeSeconds() >= NextZ)
		{
			NextZ = GetWorld()->GetTimeSeconds() + 1.8f;
			// A little "Z" of voxels floats up from its head, facing the camera.
			UCMVoxelFX* FX = UCMVoxelFX::Get(this);
			const UProceduralMeshComponent* HeadPart = Parts.FindRef(PHead);
			APlayerController* PC = GetWorld()->GetFirstPlayerController();
			if (FX && HeadPart && PC && PC->PlayerCameraManager)
			{
				const FRotator CamRot = PC->PlayerCameraManager->GetCameraRotation();
				const FVector Right = FRotationMatrix(FRotator(0, CamRot.Yaw, 0)).GetUnitAxis(EAxis::Y);
				const FVector Up = FVector::UpVector;
				const FVector Base = HeadPart->GetComponentLocation() + FVector(0, 0, 30.f) + Right * 10.f;
				const float S = 2.6f;
				const int32 Cells[7][2] = { {0, 2}, {1, 2}, {2, 2}, {1, 1}, {0, 0}, {1, 0}, {2, 0} };
				for (const auto& C : Cells)
				{
					FCMVoxelParticle P;
					P.Location = Base + Right * (C[0] - 1) * S + Up * (C[1] - 1) * S;
					P.Velocity = FVector(0, 0, 20.f) + Right * 7.f;
					P.Color = FLinearColor(0.82f, 0.9f, 1.f);
					P.Size = S * 0.9f; P.Life = 2.4f; P.FadeStart = 0.55f; P.Gravity = 0.f;
					P.Glow = 0.35f; P.GlowDecay = 0.3f; P.MinGlow = 0.15f;
					FX->Add(P);
				}
			}
		}
		return;
	default:
		break;
	}

	if (bMoving)
	{
		SetMode(EMode::Move);
		StopTime = 0.f;
		return;
	}
	StopTime += Dt;
	if (Mode == EMode::Move) { SetMode(EMode::Stand); }
	if (Mode == EMode::Stand && StopTime > 0.8f && !H->IsDead()) { SetMode(EMode::Sit); }
	if (Mode == EMode::Scratch && (HeroStill <= 0.f || ModeTime > 4.5f)) { SetMode(EMode::Sit); bScratched = true; }
	const bool bHeroNaps = H->IsAsleep() && HeroStill >= 3.f;
	if (Mode == EMode::Sit && (HeroStill >= 60.f || bHeroNaps) && (bOwnSpot || FVector::Dist2D(HeroFeet(H), GetActorLocation()) < 600.f))
	{
		// A minute of standing about: a good scratch, or a nap (and a nap after a scratch). When he
		// has fallen asleep, it lies down for a nap too.
		const bool bScratch = !bHeroNaps && !bScratched && (ForcedIdle == 0 || (ForcedIdle < 0 && FMath::FRand() < 0.4f));
		if (bScratch) { SetMode(EMode::Scratch); UE_LOG(LogCrystal, Log, TEXT("Puppy: scratches")); }
		else if (bHeroNaps || !bScratched || HeroStill >= 95.f) { React(FMath::RandBool() ? FName(TEXT("Yawn")) : FName(TEXT("Stretch")), 0.f, TEXT("before lying down")); SetMode(EMode::LieDown); NextZ = GetWorld()->GetTimeSeconds() + 2.f; UE_LOG(LogCrystal, Log, TEXT("Puppy: lies down")); }
		if (ForcedIdle >= 0 && Mode != EMode::Sit) { ForcedIdle = -1; }
	}
}

// ---------------------------------------------------------------------------------------------
// Sounds and petting
// ---------------------------------------------------------------------------------------------

bool ACMPuppy::CanMakeSound(const ACMHero* H) const
{
	if (bStaged || !H || H->bCutsceneLock || H->IsDead()) return false;
	if (const ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>(); GM && GM->IsDialogueOpen()) return false;
	if (const ACMPlayerController* PC = Cast<ACMPlayerController>(H->GetController()); PC && PC->IsTitleOpen()) return false;
	if (UGameplayStatics::IsGamePaused(this)) return false;
	return true;
}

void ACMPuppy::Yip(bool bOverlay)
{
	CMSfx::PlayAt(this, TEXT("PupYip"), GetActorLocation() + FVector(0, 0, 40.f), 0.34f, FMath::FRandRange(0.96f, 1.1f) * (CanBeHeld() ? 1.f : 0.72f), 0.04f); // a big dog barks lower
	if (bOverlay) { AnimOver.Play(ClipBark, true); }
}

FText ACMPuppy::GetInteractVerb() const
{
	if (Activity == EAct::Fetch && Phase == 5) return NSLOCTEXT("CM", "PromptThrow", "Throw");
	return PetKind == 0 ? NSLOCTEXT("CM", "PromptPuppy", "Puppy") : FText::FromString(PetName());
}

FString ACMPuppy::InteractBlockForTest(const ACMHero* H) const
{
	if (!H) return TEXT("no hero");
	return FString::Printf(TEXT("staged %d placed %d hop %d pop %d away %d hold %d mode %d pet %.2f act %s phase %d dist %.0f dz %.0f facing %.2f"),
		bStaged, bPlaced, bHopping, bWantPop, bAway, bHoldActive, (int32)Mode, PetTime, *ActivityName().ToString(), Phase,
		FVector::Dist2D(GetActorLocation(), HeroFeet(H)), GetActorLocation().Z - HeroFeet(H).Z,
		FVector::DotProduct((GetActorLocation() - HeroFeet(H)).GetSafeNormal2D(), H->GetFacing().GetSafeNormal2D()));
}

bool ACMPuppy::CanInteract(const ACMHero* H) const
{
	if (!H || bStaged || !bPlaced || bHopping || bWantPop || bAway || bHolding || Mode == EMode::GetUp || PetTime >= 0.f) return false;
	if (Activity == EAct::Cover || Activity == EAct::GoHome) return false;
	// The ball at his feet: Interact throws it again.
	if (Activity == EAct::Fetch && Phase == 5 && ThrowsForTest < 3) { return FVector::Dist2D(BallLocation(), HeroFeet(H)) < 200.f; }
	// Up close and facing it.
	const FVector To = (GetActorLocation() - HeroFeet(H)) * FVector(1, 1, 0);
	const float D = To.Size();
	if (D > GetInteractRange() || FMath::Abs(GetActorLocation().Z - HeroFeet(H).Z) > 60.f) return false;
	return D < 30.f || FVector::DotProduct(To / D, H->GetFacing().GetSafeNormal2D()) > 0.55f;
}

void ACMPuppy::Interact(ACMHero* H)
{
	// v0.8.0: the puppy wheel (Follow, Stay, Go Home, Feed, Give Bone, Pet, Play).
	OnHeroInteract(H);
}

void ACMPuppy::BeginPet(ACMHero* H, float Duration, const FVector* StandAt)
{
	if (StandAt && FVector::Dist2D(*StandAt, GetActorLocation()) > 4.f)
	{
		float Z;
		const FVector P(StandAt->X, StandAt->Y, GetActorLocation().Z);
		if (GroundAt(P, Z) && FMath::Abs(Z - GetActorLocation().Z) < 30.f && !IsDeepAt(FVector(P.X, P.Y, Z))) { SetActorLocation(FVector(P.X, P.Y, Z)); RejoinTrail(H); }
	}
	PetTime = 0.f;
	PetLength = FMath::Max(1.4f, Duration);
	bPetPickUp = H && CanBeHeld() && CMAnim::FLibrary::Get().Find(PupRig, FName(TEXT("PickedUp"))) != nullptr;
	if (Mode == EMode::Sleep || Mode == EMode::LieDown || Mode == EMode::Scratch || Mode == EMode::Move || Mode == EMode::Stand) { SetMode(EMode::Sit); }
	if (H) { Yaw = (HeroFeet(H) - GetActorLocation()).Rotation().Yaw; SetActorRotation(FRotator(0, Yaw, 0)); }
	if (CanMakeSound(H)) { Yip(); }
	AddNeed(ECMPupNeed::Love, CMPup::PetLove);
	UE_LOG(LogCrystal, Log, TEXT("Puppy: petted (PetaDog, %.1f s)"), PetLength);
}

static TAutoConsoleVariable<float> CVarPupHoldFwd(TEXT("cm.Pup.HoldForward"), 22.f, TEXT("Held puppy: cm in front of the hero's hands."));
static TAutoConsoleVariable<float> CVarPupHoldUp(TEXT("cm.Pup.HoldUp"), 8.f, TEXT("Held puppy: cm above the hero's hands."));

float ACMPuppy::GetHeldWeight() const
{
	// PetaDog's PickUp and PutDown events (0.82 s and 3.75 s), with a 0.15 s blend each way.
	if (!bPetPickUp || PetTime < 0.f) return 0.f;
	constexpr float Up = 0.82f, Down = 3.75f, Blend = 0.15f;
	const float In = FMath::Clamp((PetTime - Up) / Blend, 0.f, 1.f);
	const float Out = FMath::Clamp((Down + Blend - PetTime) / Blend, 0.f, 1.f);
	const float W = FMath::Min(In, Out);
	return W * W * (3.f - 2.f * W);
}

void ACMPuppy::SpawnHeart()
{
	UCMVoxelFX* FX = UCMVoxelFX::Get(this);
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!FX) return;
	++HeartsForTest;
	const FRotator CamRot = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation() : FRotator::ZeroRotator;
	const FVector Right = FRotationMatrix(FRotator(0, CamRot.Yaw, 0)).GetUnitAxis(EAxis::Y);
	const UProceduralMeshComponent* HeadPart = Parts.FindRef(PHead);
	const FVector Base = (HeadPart ? HeadPart->GetComponentLocation() : GetActorLocation() + FVector(0, 0, 30.f)) + FVector(0, 0, 26.f)
		+ Right * FMath::FRandRange(-8.f, 8.f);
	const TArray<FLinearColor>& Pal = CMPal::LinearColors();
	const FLinearColor Col = Pal.IsValidIndex(CMPal::Heart) ? Pal[CMPal::Heart] : FLinearColor(1.f, 0.2f, 0.3f);
	// A 5 x 4 pixel heart, facing the camera, drifting up.
	static const TCHAR* Rows[4] = { TEXT(".X.X."), TEXT("XXXXX"), TEXT(".XXX."), TEXT("..X..") };
	const float S = 1.8f;
	const FVector Drift = FVector(0, 0, 32.f) + Right * FMath::FRandRange(-6.f, 6.f);
	for (int32 R = 0; R < 4; ++R)
	{
		for (int32 C = 0; C < 5; ++C)
		{
			if (Rows[R][C] != TEXT('X')) continue;
			FCMVoxelParticle P;
			P.Location = Base + Right * (C - 2) * S + FVector(0, 0, (3 - R) * S);
			P.Velocity = Drift;
			P.Color = Col;
			P.Size = S * 0.95f; P.Life = 1.3f; P.FadeStart = 0.6f; P.Gravity = 0.f;
			P.Glow = 0.6f; P.GlowDecay = 0.8f; P.MinGlow = 0.2f;
			FX->Add(P);
		}
	}
}

// ---------------------------------------------------------------------------------------------
// v0.8.0 reactions (each only when its clip exists)
// ---------------------------------------------------------------------------------------------

bool ACMPuppy::React(FName Clip, float Cooldown, const TCHAR* Why, bool bOnlyStill)
{
	if (bStaged || !bPlaced || bHolding || Clip.IsNone()) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	if (const double* N = ReactNext.Find(Clip); N && Now < *N) return false;
	if (!CMAnim::FLibrary::Get().Find(PupRig, Clip))
	{
		ReactNext.Add(Clip, Now + FMath::Max(Cooldown, 10.f)); // say it once in a while, not every frame
		UE_LOG(LogCrystal, Log, TEXT("Puppy reaction: %s absent (%s)"), *Clip.ToString(), Why);
		return false;
	}
	if (Now < ReactGlobalNext) return false;
	if (bOnlyStill && Mode == EMode::Move) return false;
	if (Mode == EMode::Sleep || Mode == EMode::LieDown || Mode == EMode::GetUp)
	{
		// Only the big moments wake it.
		if (Clip != TEXT("Celebrate") && Clip != TEXT("Whimper") && Clip != TEXT("BarkAlert")) return false;
	}
	AnimOver.Play(Clip, true);
	ReactNext.Add(Clip, Now + Cooldown);
	ReactGlobalNext = Now + 2.5;
	UE_LOG(LogCrystal, Log, TEXT("Puppy reaction: %s played (%s)"), *Clip.ToString(), Why);
	return true;
}

bool ACMPuppy::IsPartShown(FName Part) const
{
	const TObjectPtr<UProceduralMeshComponent>* C = Parts.Find(Part);
	return C && *C && (*C)->IsVisible();
}

float ACMPuppy::GetHeadYaw() const
{
	const TObjectPtr<UProceduralMeshComponent>* C = Parts.Find(FName(TEXT("Head")));
	return C && *C ? (*C)->GetComponentRotation().Yaw : GetActorRotation().Yaw;
}

FName ACMPuppy::CurrentReaction() const
{
	return AnimOver.TargetWeight > 0.f ? AnimOver.Current : NAME_None;
}

void ACMPuppy::ForceReact(FName Clip)
{
	CMAnim::FLibrary::Get().Poll(true);
	if (bStaged) { StagePlay(Clip); return; }
	if (Clip.IsNone()) { AnimOver.Stop(0.15f); return; }
	if (!CMAnim::FLibrary::Get().Find(PupRig, Clip)) { UE_LOG(LogCrystal, Warning, TEXT("CMAnimPlay: no clip Puppy/%s"), *Clip.ToString()); return; }
	AnimOver.Play(Clip, true);
	UE_LOG(LogCrystal, Log, TEXT("Puppy reaction: %s played (CMAnimPlay)"), *Clip.ToString());
}

void ACMPuppy::TickReactions(ACMHero* H, float Dt)
{
	if (!H || bHolding) { bWasFightNear = bFightNear; return; }
	// A fight starts: a bark of alarm; an enemy close by: a growl, facing it.
	if (bFightNear && !bWasFightNear) { React(TEXT("BarkAlert"), 30.f, TEXT("fight starts")); }
	bWasFightNear = bFightNear;
	if (bFightNear && NearestEnemy < 500.f && Mode != EMode::Move && Order != EOrder::Follow)
	{
		if (React(TEXT("Growl"), 12.f, TEXT("enemy close"), true))
		{
			Yaw = (NearestEnemyAt - GetActorLocation()).Rotation().Yaw;
			SetActorRotation(FRotator(0, Yaw, 0));
		}
	}
	if (!H->IsDead() && H->Health < H->MaxHealth * 0.25f) { React(TEXT("Whimper"), 25.f, TEXT("hero low on HP")); }
	if (bFightNear || H->IsDead()) { FidgetClock = 0.f; return; }

	const float Dist = FVector::Dist2D(HeroFeet(H), GetActorLocation());
	// He stands near it a while: a play bow.
	if (HeroStill > 6.f && HeroStill < 6.f + Dt * 1.5f && Dist < 300.f) { React(TEXT("PlayBow"), 90.f, TEXT("hero idles nearby"), true); }
	// Long idle: a tail chase, a stretch or a yawn now and then.
	if (Mode == EMode::Sit && HeroStill > 20.f)
	{
		FidgetClock += Dt;
		if (FidgetClock >= NextFidget)
		{
			FidgetClock = 0.f;
			NextFidget = FMath::FRandRange(15.f, 25.f);
			static const TCHAR* Fidgets[] = { TEXT("TailChase"), TEXT("Stretch"), TEXT("Yawn") };
			React(Fidgets[FMath::RandRange(0, 2)], 0.f, TEXT("long idle"), true);
		}
	}
	else { FidgetClock = 0.f; }
	// Standing about near a chest or something on the ground: a sniff.
	if ((Mode == EMode::Stand || Mode == EMode::Sit) && GetWorld()->GetTimeSeconds() >= NextScan - 0.02f)
	{
		bool bNear = false;
		for (TActorIterator<ACMChest> It(GetWorld()); It && !bNear; ++It) { bNear = !It->IsOpened() && FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < 150.f; }
		for (TActorIterator<ACMPickup> It(GetWorld()); It && !bNear; ++It) { bNear = FVector::Dist2D(It->GetActorLocation(), GetActorLocation()) < 150.f; }
		if (bNear) { React(TEXT("Sniff"), 25.f, TEXT("chest or item nearby"), true); }
	}
}

// ---------------------------------------------------------------------------------------------
// The Hero Animation Stage
// ---------------------------------------------------------------------------------------------

void ACMPuppy::SetStaged(bool bOn)
{
	bStaged = bOn;
	if (!bOn) { StageLayer.Weight = StageLayer.TargetWeight = 0.f; }
}

void ACMPuppy::StagePlace(const FVector& Feet, float InYaw)
{
	SetActorLocation(Feet);
	Yaw = InYaw;
	SetActorRotation(FRotator(0, Yaw, 0));
}

void ACMPuppy::StagePlay(FName Clip)
{
	CMAnim::FLibrary::Get().Poll(true);
	if (Clip.IsNone() || !CMAnim::FLibrary::Get().Find(PupRig, Clip)) { StageLayer.Current = NAME_None; return; }
	StageLayer.Rig = PupRig;
	StageLayer.Current = Clip; StageLayer.Previous = NAME_None;
	StageLayer.Time = 0.f; StageLayer.Fade = 1.f; StageLayer.Rate = 1.f;
	StageLayer.Weight = StageLayer.TargetWeight = 1.f;
}

// ---------------------------------------------------------------------------------------------
// Posing
// ---------------------------------------------------------------------------------------------

float ACMPuppy::FSpring::Step(float Target, float Dt, float Freq, float Damp)
{
	const float W = 2.f * PI * Freq;
	const int32 N = FMath::Clamp(FMath::CeilToInt(Dt * 240.f), 1, 16);
	const float H = Dt / N;
	for (int32 I = 0; I < N; ++I)
	{
		V += (W * W * (Target - X) - 2.f * Damp * W * V) * H;
		X += V * H;
	}
	if (!FMath::IsFinite(X) || !FMath::IsFinite(V) || FMath::Abs(X) > 180.f) { X = 0.f; V = 0.f; }
	return X;
}

void ACMPuppy::Animate(float Dt)
{
	CMAnim::FLibrary& Lib = CMAnim::FLibrary::Get();
	Lib.Poll();
	TMap<FName, CMAnim::FBonePose> Pose;
	auto NoEvent = [](FName) {};
	if (bStaged)
	{
		StageLayer.Weight = StageLayer.TargetWeight = StageLayer.Current.IsNone() ? 0.f : 1.f;
		if (!bStagePaused) { StageLayer.Advance(Dt * StageRate, NoEvent); }
		StageLayer.Evaluate(Pose);
		ApplyPose(Pose);
		UpdateFetchArrow();
		return;
	}

	FName Clip = ClipIdle;
	float Rate = 1.f;
	switch (Mode)
	{
	case EMode::Move:
	{
		const float S = bHopping ? RunFrom + 1.f : Speed;
		Clip = S < 15.f ? ClipIdle : S < RunFrom ? ClipWalk : ClipRun;
		// Play's chase: the fast zoomies run (above a trot).
		if (Activity == EAct::Chase && S >= 120.f && Lib.Find(PupRig, FName(TEXT("ChaseZoom")))) { Clip = FName(TEXT("ChaseZoom")); }
		// v0.8.0: paddling in the water.
		if (IsSwimming() && Lib.Find(PupRig, FName(TEXT("Swim")))) { Clip = FName(TEXT("Swim")); }
		if (const CMAnim::FClip* C = Lib.Find(PupRig, Clip); C && C->MoveSpeed > 0.f)
		{
			Rate = FMath::Clamp(S / (C->MoveSpeed * BodyScale), 0.5f, 3.f);
		}
		if (bHopping) { Rate = 0.6f; }
		break;
	}
	case EMode::Stand: Clip = ClipIdle; break;
	case EMode::Sit: Clip = ClipSit; break;
	case EMode::Scratch: Clip = ClipScratch; break;
	case EMode::LieDown: Clip = ClipLieDown; break;
	case EMode::Sleep: Clip = ClipSleep; break;
	case EMode::GetUp: Clip = ClipGetUp; break;
	}
	if (!Lib.Find(PupRig, Clip)) { Clip = ClipIdle; }
	// v0.8.0: picked up and snuggled; the clip starts with his PetaDog so the two line up.
	static const FName ClipPickedUp(TEXT("PickedUp"));
	// If he is knocked out of PetaDog (hit, or a cutscene), it drops down and the pet ends.
	if (bPetPickUp && PetTime > 0.1f && !(Hero.IsValid() && Hero->IsPettingPup(this))) { PetTime = -1.f; PetLength = 1.4f; bPetPickUp = false; }
	const bool bPickUpNow = bPetPickUp && PetTime >= 0.f;
	if (bPickUpNow) { Clip = ClipPickedUp; }
	AnimBase.Play(Clip, (bModeChanged && (Mode == EMode::LieDown || Mode == EMode::GetUp)) || (bPickUpNow && AnimBase.Current != ClipPickedUp));
	bModeChanged = false;
	AnimBase.Rate = Rate;
	if (const CMAnim::FClip* OC = AnimOver.CurrentClip(); OC && AnimOver.TargetWeight > 0.f && AnimOver.Time >= OC->Duration && !(PantLeft > 0.f && AnimOver.Current == FName(TEXT("Panting")))) { AnimOver.Stop(0.1f); }
	AnimBase.Advance(Dt, NoEvent);
	auto OverEvent = [this](FName E) { OnPupEvent(E); };
	AnimOver.Advance(Dt, OverEvent);
	AnimBase.Evaluate(Pose);
	AnimOver.Evaluate(Pose);
	ApplyPose(Pose);
	UpdateFetchArrow();

	// --- Procedural life on top of the clips ---
	const ACMHero* H = Hero.Get();
	const float HeroDist = H ? FVector::Dist2D(HeroFeet(H), GetActorLocation()) : 1e6f;
	// Tail wag: faster when he stops close by, wild when petted, still asleep.
	float WantAmp = 14.f, WantFreq = 4.f;
	switch (Mode)
	{
	case EMode::Move: WantAmp = 18.f; WantFreq = 5.5f; break;
	case EMode::Stand: case EMode::Sit:
		if (H && HeroDist < 260.f && HeroStill > 0.f) { WantAmp = 32.f; WantFreq = 9.f; }
		break;
	case EMode::Scratch: WantAmp = 8.f; WantFreq = 3.f; break;
	case EMode::LieDown: case EMode::Sleep: WantAmp = 0.f; WantFreq = 2.f; break;
	case EMode::GetUp: WantAmp = 12.f; WantFreq = 5.f; break;
	}
	if (PetTime >= 0.f) { WantAmp = 40.f; WantFreq = 12.f; }
	WagAmp = FMath::FInterpTo(WagAmp, WantAmp, Dt, 4.f);
	WagFreq = FMath::FInterpTo(WagFreq, WantFreq, Dt, 3.f);
	WagPhase = FMath::Fmod(WagPhase + 2.f * PI * WagFreq * Dt, 2.f * PI);
	if (UProceduralMeshComponent* Tail = Parts.FindRef(PTail))
	{
		// A reaction clip that moves the tail itself (Growl, TailChase) wins over the wag.
		const float Wag = (FMath::Sin(WagPhase) * WagAmp + TailSpring.Step(0.f, Dt, 3.f, 0.3f)) * (1.f - ClipOwns(PTail, CMAnim::Roll));
		Tail->AddLocalRotation(FRotator(0, 0, Wag));
	}
	// Ears: springs that flop with the bounce of the head and the turns.
	const float Z = BodyRoot->GetComponentLocation().Z;
	const float Vz = Dt > 0.f ? (Z - PrevZ) / Dt : 0.f;
	const float Az = Dt > 0.f ? FMath::Clamp((Vz - VelZ) / Dt, -4000.f, 4000.f) : 0.f;
	PrevZ = Z; VelZ = Vz;
	const float YawRate = Dt > 0.f ? FMath::Clamp(FMath::FindDeltaAngleDegrees(PrevYaw, Yaw) / Dt, -720.f, 720.f) : 0.f;
	PrevYaw = Yaw;
	const float Accel = Dt > 0.f ? (Speed - PrevSpeed) / Dt : 0.f;
	PrevSpeed = Speed;
	const float Kick = FMath::Clamp(Az * 0.012f, -30.f, 30.f);
	EarPitchL.V += Kick * Dt * 60.f; EarPitchR.V += Kick * Dt * 60.f;
	const float PitchT = FMath::Clamp(Speed * 0.025f - Accel * 0.004f, -10.f, 25.f);
	const float RollT = FMath::Clamp(YawRate * 0.03f, -14.f, 14.f);
	const float EPL = EarPitchL.Step(PitchT, Dt, 4.5f, 0.22f), EPR = EarPitchR.Step(PitchT, Dt, 4.2f, 0.22f);
	const float ERL = EarRollL.Step(RollT, Dt, 3.8f, 0.25f), ERR = EarRollR.Step(RollT, Dt, 4.1f, 0.25f);
	// A clip that keys the ears (SnuggleSleep) wins over the springs.
	const float OwnL = 1.f - FMath::Max(ClipOwns(PEarL, CMAnim::Pitch), ClipOwns(PEarL, CMAnim::Roll));
	const float OwnR = 1.f - FMath::Max(ClipOwns(PEarR, CMAnim::Pitch), ClipOwns(PEarR, CMAnim::Roll));
	if (UProceduralMeshComponent* E = Parts.FindRef(PEarL)) { E->SetRelativeRotation(E->GetRelativeRotation() + FRotator(EPL, 0, ERL) * OwnL); }
	if (UProceduralMeshComponent* E = Parts.FindRef(PEarR)) { E->SetRelativeRotation(E->GetRelativeRotation() + FRotator(EPR, 0, ERL * 0.5f + ERR * 0.5f) * OwnR); }
	// Looks at him while standing or sitting.
	float WantLook = 0.f;
	if (H && (Mode == EMode::Stand || Mode == EMode::Sit) && HeroDist > 30.f)
	{
		WantLook = FMath::Clamp(FMath::FindDeltaAngleDegrees(Yaw, (HeroFeet(H) - GetActorLocation()).Rotation().Yaw), -40.f, 40.f);
	}
	HeadLook = FMath::FInterpTo(HeadLook, WantLook, Dt, 4.f);
	if (UProceduralMeshComponent* Hd = Parts.FindRef(PHead)) { Hd->AddRelativeRotation(FRotator(0, HeadLook * (1.f - ClipOwns(PHead, CMAnim::Yaw)), 0)); }
	// A happy wiggle when petted, a hop of joy.
	FVector RootOff = BodyRoot->GetRelativeLocation();
	FRotator RootRot = BodyRoot->GetRelativeRotation();
	if (PetTime >= 0.f && !bPetPickUp)
	{
		const float Fade = 1.f - FMath::Clamp(PetTime / 1.4f, 0.f, 1.f);
		RootRot.Yaw += FMath::Sin(PetTime * 24.f) * 9.f * Fade;
		RootRot.Roll += FMath::Sin(PetTime * 24.f + 1.f) * 4.f * Fade;
		RootOff.Z += FMath::Abs(FMath::Sin(PetTime * 12.f)) * 3.f * Fade;
	}
	// In his hands: the Body pivot (21 cm up, 15 cm back from the root, rig units) rides the
	// midpoint of his hands, facing him; blended in and out round PickUp and PutDown.
	if (const float W = GetHeldWeight(); W > 0.f && H)
	{
		// Out in front of his hands and a touch higher, so it shows against his chest rather than inside it.
		const FVector Fwd = (GetActorLocation() - HeroFeet(H)).GetSafeNormal2D();
		const FVector Mid = H->HandsMidpoint() + Fwd * CVarPupHoldFwd.GetValueOnGameThread() + FVector(0, 0, CVarPupHoldUp.GetValueOnGameThread());
		const FVector Want = GetActorRotation().UnrotateVector(Mid - GetActorLocation()) - FVector(-15.f, 0.f, 21.f) * BodyScale;
		RootOff = FMath::Lerp(RootOff, Want, W);
		Yaw = (HeroFeet(H) - GetActorLocation()).Rotation().Yaw;
		SetActorRotation(FRotator(0, Yaw, 0));
	}
	if (JoyHop >= 0.f) { RootOff.Z += FMath::Sin(FMath::Clamp(JoyHop / 0.42f, 0.f, 1.f) * PI) * 16.f; }
	if (bHopping) { RootRot.Pitch += FMath::Lerp(14.f, -14.f, FMath::Clamp(HopTime / FMath::Max(0.1f, HopDur), 0.f, 1.f)); }
	BodyRoot->SetRelativeLocationAndRotation(RootOff, RootRot);
	AnimateActivity(Dt);
}

float ACMPuppy::ClipOwns(FName Bone, int32 Channel) const
{
	if (AnimOver.Weight <= 0.f) return 0.f;
	const CMAnim::FClip* C = AnimOver.CurrentClip();
	const CMAnim::FTrack* T = C ? C->Tracks.Find(Bone) : nullptr;
	return (T && T->Has(Channel) && C->Affects(Bone)) ? FMath::Clamp(AnimOver.Weight, 0.f, 1.f) : 0.f;
}

void ACMPuppy::UpdateFetchArrow()
{
	const FName Fetch(TEXT("Fetch"));
	const bool bShow = bStaged ? StageLayer.Current == Fetch : (AnimOver.Current == Fetch && AnimOver.TargetWeight > 0.f && Activity != EAct::Fetch);
	if (!bShow) { if (FetchArrow) { FetchArrow->SetVisibility(false); } return; }
	UProceduralMeshComponent* Hd = Parts.FindRef(PHead);
	if (!Hd) return;
	if (!FetchArrow)
	{
		// The game's own arrow (64 cm), held crosswise in the mouth: just past the front of the snout
		// (the head is 27 cm from its pivot to its nose), low, where the jaw is.
		FetchArrow = NewObject<UProceduralMeshComponent>(this, TEXT("FetchArrow"));
		FetchArrow->SetupAttachment(Hd);
		FetchArrow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FetchArrow->SetCastShadow(true);
		FetchArrow->RegisterComponent();
		const float VS = 64.f / 20.f;
		CMVoxelMesher::BuildSection(FetchArrow, 0, ACMProjectile::MakeArrowGrid(), VS, FVector(-10 * VS, -1.5f * VS, -1.5f * VS), false, Material);
		FetchArrow->SetRelativeLocationAndRotation(FVector(28.f, 0.f, 3.f), FRotator(0.f, 90.f, 0.f));
	}
	FetchArrow->SetVisibility(true);
}

static TAutoConsoleVariable<float> CVarPupJawTest(TEXT("cm.Pup.JawTest"), 0.f, TEXT("Dev: hold the puppy's jaw at this pitch (minus opens; 0 = off) with the tongue out."));

void ACMPuppy::ApplyPose(const TMap<FName, CMAnim::FBonePose>& Pose)
{
	using CMAnim::FBonePose;
	auto Val = [](const FBonePose* P, int32 C, float Default)
	{
		if (!P || P->W[C] <= 0.f) return Default;
		const float W = FMath::Min(1.f, P->W[C]);
		if (W >= 0.999f) return P->V[C];
		// Angles fade in and out the short way (a clip ending a full turn at 360 doesn't unwind).
		if (C <= CMAnim::Roll) { return Default + FMath::FindDeltaAngleDegrees(Default, P->V[C]) * W; }
		return FMath::Lerp(Default, P->V[C], W);
	};
	// Every part starts from its rest each frame; the clips say how far from it.
	for (const auto& It : Parts)
	{
		UProceduralMeshComponent* C = It.Value;
		if (!C) continue;
		const FBonePose* P = Pose.Find(It.Key);
		const FVector L = RestLoc.FindRef(It.Key) + FVector(Val(P, CMAnim::X, 0.f), Val(P, CMAnim::Y, 0.f), Val(P, CMAnim::Z, 0.f));
		const FRotator R(Val(P, CMAnim::Pitch, 0.f), Val(P, CMAnim::Yaw, 0.f), Val(P, CMAnim::Roll, 0.f));
		const FVector S(Val(P, CMAnim::SX, 1.f), Val(P, CMAnim::SY, 1.f), Val(P, CMAnim::SZ, 1.f));
		C->SetRelativeTransform(FTransform(R, L, S));
		if (P && P->W[CMAnim::Show] > 0.f) { C->SetVisibility(P->V[CMAnim::Show] > 0.5f, false); }
		else if (RestHidden.Contains(It.Key)) { C->SetVisibility(false, false); } // the tongue stays in unless a clip shows it
	}
	// Dev: hold the mouth open at a set angle (cm.Pup.JawTest -40), the tongue out over the lip.
	if (const float JT = CVarPupJawTest.GetValueOnGameThread(); JT != 0.f)
	{
		if (UProceduralMeshComponent* J = Parts.FindRef(FName(TEXT("Jaw")))) { J->SetRelativeRotation(FRotator(JT, 0.f, 0.f)); }
		if (UProceduralMeshComponent* Tg = Parts.FindRef(FName(TEXT("Tongue")))) { Tg->SetVisibility(true, false); Tg->SetRelativeRotation(FRotator(-15.f, 0.f, 0.f)); Tg->SetRelativeScale3D(FVector(1.25f, 1.f, 1.f)); }
	}
	const FBonePose* RP = Pose.Find(PupRoot);
	BodyRoot->SetRelativeLocationAndRotation(FVector(Val(RP, CMAnim::X, 0.f), Val(RP, CMAnim::Y, 0.f), Val(RP, CMAnim::Z, 0.f)) * BodyScale,
		FRotator(Val(RP, CMAnim::Pitch, 0.f), Val(RP, CMAnim::Yaw, 0.f), Val(RP, CMAnim::Roll, 0.f)));
}
