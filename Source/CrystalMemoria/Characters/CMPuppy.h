#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/CMInteractable.h"
#include "Characters/CMAnimClip.h"
#include "Game/CMPup.h"
#include "CMPuppy.generated.h"

class ACMHero;
class UProceduralMeshComponent;
class UBoxComponent;
class UMaterialInstanceDynamic;
class ACMPickup;

/**
 * v0.8.0: the hero's puppy, a small corgi-like pup (no name yet). It trails him by a couple of
 * tiles by retracing a breadcrumb trail of his own recent footing, so voxel steps, bridges and
 * doorways never trip it; walks when he walks and runs when he runs, and hangs back in a fight.
 * Where it can't follow (a jump only the boots allow, a drop, deep water) it waits, then pops
 * back in just off-screen behind him. It has no blocking collision: it never pushes or blocks the
 * hero, villagers, doors or blocks, the camera ignores it, and nothing can hurt it.
 *
 * Standing still it sits; after a minute it scratches or lies down to sleep (floating Zs, slow
 * breathing) and gets up when he moves. Now and then a quiet yip or a pant. Up close, facing it,
 * A pets it (the lowest-priority prompt).
 *
 * Body: rigid voxel parts from Content/Models/Puppy.cmmodel.json (Tools/puppy/gen_puppy.py),
 * animated by cm-anim clips of the rig "Puppy" (Content/Anim/Puppy, Tools/puppy/make_puppy_clips.py).
 * One is spawned with the hero (SpawnFor), so a new game, a level change and a loaded file all
 * bring it along.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMPuppy : public AActor, public ICMInteractable
{
	GENERATED_BODY()

public:
	ACMPuppy();

	/** Spawns the hero's puppy beside him (once per world). */
	static ACMPuppy* SpawnFor(ACMHero* Hero);
	static ACMPuppy* Get(const UWorld* World);
	/** Bone names a Puppy clip may key (for clip validation). */
	static const TArray<FName>& RigBones();

	/** v0.8.0 (Matt): the character window's copy on the preview stage (staged for good, never the hero's
	 *  puppy: Get skips it). Set before FinishSpawning. */
	bool bPreviewModel = false;

	/** The body scale (like the hero's 85 %); v0.8.0 (Matt): each pet's own (CMPet::BodyScaleOf). */
	float BodyScale = 0.85f;

	// --- v0.8.0 (Matt): which pet this is (ECMPet). The hero's pet is one actor rebuilt as whichever
	// pet is active (ACMHero::SetActivePet); every pet shares the puppy's bones, clips and behaviour. ---
	int32 PetKind = 0;
	/** Set before FinishSpawning, or later to rebuild it as another pet where it stands. */
	void SetPetKind(int32 Kind);
	int32 GetPetKind() const { return PetKind; }
	const TCHAR* PetName() const { return CMPet::Def(PetKind).Name; }
	/** Small enough to be picked up and snuggled in PetaDog (Felix is not). */
	bool CanBeHeld() const { return CMPet::Def(PetKind).bCanBeHeld; }
	/** The character window: below 0 it stands in shade (the voxel material's BodyBrightness; 0.1 normally). */
	void SetBodyBrightness(float B);
	/** The character window's back row: lit by lighting channel 1 only (no sun), else channel 0 as normal. */
	void SetShaded(bool bShaded);

	// --- ICMInteractable: "Pet", the lowest priority (the hero only offers it when nothing else is in reach) ---
	virtual FText GetInteractVerb() const override;
	/** v0.7.8: it sits about 1.6 m from him when he stops, so the reach covers that (it was 1.35 m, and a player could not reach it without walking into it). */
	virtual float GetInteractRange() const override { return 210.f; }
	virtual FVector GetInteractPoint() const override { return GetActorLocation(); }
	virtual bool CanInteract(const ACMHero* Hero) const override;
	virtual void Interact(ACMHero* Hero) override;
	/** Petting with the hero's PetaDog clip: it sits and stays turned to him for Duration s; the
	 *  hearts come from the clip's Heart events (SpawnHeart). */
	void BeginPet(ACMHero* Hero, float Duration, const FVector* StandAt = nullptr);
	/** One little voxel heart floating up from its head. */
	void SpawnHeart();
	int32 HeartsForTest = 0;
	bool IsBeingPetted() const { return PetTime >= 0.f; }
	/** v0.8.0: in PetaDog he picks it up and snuggles it (its PickedUp clip). 0..1 while in his hands. */
	float GetHeldWeight() const;
	bool IsHeldByHero() const { return GetHeldWeight() > 0.5f; }

	// --- v0.8.0 puppy wheel (Interact opens it; see UCMMenu::DrawPupWheel) ---
	enum class EOrder : uint8 { Follow = 0, Stay = 1, Home = 2 };
	enum class ECmd : uint8 { Follow, Stay, Home, Feed, Bone, Pet, Play, Count };
	EOrder GetOrder() const { return Order; }
	/** Why a wedge is greyed (empty when it can be picked). */
	FString CmdBlocked(const ACMHero* H, ECmd C) const;
	/** Carries out a wheel choice (the hero's gesture is played by the hero). */
	void Command(ACMHero* H, ECmd C);
	/** Opens the wheel, or throws the ball again while it lies at his feet. */
	void OnHeroInteract(ACMHero* H);
	/** The petting without the PetaDog clip (the quick reach as before). */
	void PetPlain(ACMHero* H);
	/** The ball leaves his hand (the ThrowBall clip's Release event, or a timer). */
	void LaunchBall(const FVector& From);
	/** GiveTreat's Give: the food or the bone leaves his hand. */
	void OnTreatGiven();
	/** A fight near the hero (an enemy aggro on him): it takes cover. */
	bool IsFightNear() const { return bFightNear; }
	/** Game, trick or treat in progress (None when it is just following or idling). */
	FName ActivityName() const;
	bool IsAtCover() const { return Activity == EAct::Cover && bAtCover; }
	bool IsAtHomeSpot() const;
	/** Curled up asleep against him (he has slept 10 s or more). */
	// --- v0.8.0 (Matt): its needs and level (kept on the hero, ACMHero::PupStats; CMPuppyCare.cpp) ---
	/** Why Call is refused (the character window's button, the D-pad call): a fight, or resting after wearing itself out. */
	FString CallBlocked(const ACMHero* H) const;
	/** Call: from home, a Stay, or wherever it has got to, it comes back to him (a whistle and Follow). */
	void Call(ACMHero* H);
	/** Experience for the puppy (a fight he won, a game, a trick, a coin brought back). */
	void GainXP(ACMHero* H, int32 Amount, const TCHAR* Why);
	/** One line for the character window: Following, Staying, Resting at home, ... */
	FString StatusLine() const;
	/** Gathering coins and hearts after a fight (after it stops hiding). */
	bool IsGathering() const { return Activity == EAct::Gather; }
	int32 GatheredForTest = 0;
	/** Tests: the needs clock runs this many minutes now (what decays, decays; what rests, rests). */
	void SkipNeeds(ACMHero* H, float Minutes) { TickNeeds(H, Minutes * 60.f); }
	/** Tests: start gathering now, as if a fight had just ended here. */
	bool StartGatherForTest(ACMHero* H);
	/** Tests: why Interact can't reach it now (empty when it can). */
	FString InteractBlockForTest(const ACMHero* H) const;
	bool IsSnuggling() const { return Activity == EAct::Snuggle && Phase >= 1; }
	bool IsAway() const { return bAway; }
	FVector GetBedSpot() const { return BedSpot; }
	int32 ThrowsForTest = 0, TricksForTest = 0;
	FName LastTrick, LastGame;
	FVector BallLocation() const;
	bool IsBallOut() const { return BallState != EBall::Hidden; }
	/** Tests: the spot a throw would go to now (false if there is none). */
	bool FindThrowSpot(const ACMHero* H, FVector& Out) const;
	/** Tests: force the next game (Fetch, Chase, TailShow). */
	FName ForceGame;
	/** Every trick it can do: Puppy clips named Trick*, plus Sit, Bark, TailChase, PlayBow, Celebrate. */
	static TArray<FName> TrickList();
	/** Picks cover now (tests). */
	void DebugPickCover() { CoverPickTime = -100.f; }
	FVector CoverSpotForTest() const { return CoverSpot; }
	bool HasCoverSpot() const { return bCoverIsCover; }

	// --- The Hero Animation Stage drives the puppy directly (no following) ---
	void SetStaged(bool bOn);
	bool IsStaged() const { return bStaged; }
	void StagePlace(const FVector& Feet, float Yaw);
	/** Plays one clip until StagePlay(None). */
	void StagePlay(FName Clip);
	CMAnim::FLayer StageLayer;
	float StageRate = 1.f;
	bool bStagePaused = false;

	/** v0.8.0 reactions: plays a Puppy clip over what it is doing, if the clip exists, at most once per
	 *  Cooldown seconds (and one reaction at a time). Never staged, never while waiting outside the
	 *  Snapper's clearing. Logged as "Puppy reaction: <Clip> played|absent (<why>)". */
	bool React(FName Clip, float Cooldown, const TCHAR* Why, bool bOnlyStill = false);
	/** CMAnimPlay Puppy <Clip>: plays it now (staged: on the stage layer), cooldowns ignored. */
	void ForceReact(FName Clip);
	/** For tests: whether a body part is showing, and a long run just behind it. */
	bool IsPartShown(FName Part) const;
	/** For tests: which way the head looks (world yaw). */
	float GetHeadYaw() const;
	bool HasPart(FName Part) const { return Parts.Contains(Part); }
	void TestLongRun(float Seconds) { LongRun = Seconds; }
	/** The clip on its reaction (overlay) layer while it plays, else None. */
	FName CurrentReaction() const;
	/** Test helper: forget the reaction cooldowns. */
	void ResetReactions() { ReactNext.Reset(); ReactGlobalNext = 0.0; }

	/** One line about what it is doing (logs and test runs). */
	FString Describe() const;
	/** Test helpers (console: cm.Puppy.*). */
	void ForcePop() { bWantPop = true; PopWait = 99.f; }
	void ForceIdleChoice(int32 Choice) { ForcedIdle = Choice; }
	void SkipStill(float Seconds) { HeroStill += Seconds; }

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	// --- Body ---
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> BodyRoot;
	/** Query-only and blocking nothing: it just gives the actor bounds for the Pet prompt. */
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> PromptBox;
	UPROPERTY(Transient) TMap<FName, TObjectPtr<UProceduralMeshComponent>> Parts;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material;
	/** v0.8.0: the arrow it carries in its mouth while the Fetch clip plays (preview only). */
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> FetchArrow;
	void UpdateFetchArrow();
	/** How much a playing reaction clip keys this bone's channel (0..1): the clip wins over the procedural wag and look. */
	float ClipOwns(FName Bone, int32 Channel) const;
	TMap<FName, FVector> RestLoc;
	/** Parts hidden at rest (the tongue): shown only while a clip keys their "show" channel. */
	TSet<FName> RestHidden;
	/** v0.7.8: how long it has run without a break, and how long the panting after it has left. */
	float LongRun = 0.f, PantLeft = 0.f;
	bool BuildBody();

	// --- Clips ---
	CMAnim::FLayer AnimBase;
	CMAnim::FLayer AnimOver;
	void Animate(float Dt);
	void ApplyPose(const TMap<FName, CMAnim::FBonePose>& Pose);
	struct FSpring { float X = 0.f, V = 0.f; float Step(float Target, float Dt, float Freq, float Damp); };
	FSpring EarPitchL, EarPitchR, EarRollL, EarRollR, TailSpring;
	float WagPhase = 0.f, WagAmp = 0.f, WagFreq = 0.f;
	float HeadLook = 0.f;
	float PrevSpeed = 0.f, PrevYaw = 0.f;
	float PrevZ = 0.f, VelZ = 0.f;

	// --- Following: the breadcrumb trail ---
	enum ECrumb : uint8 { CrumbAir = 1, CrumbDeep = 2 };
	struct FCrumb { FVector P; double D = 0.0; uint8 Flags = 0; };
	TArray<FCrumb> Trail;
	double HeroD = 0.0;      // distance along the trail where the hero is now
	double PathD = 0.0;      // where the puppy is
	FVector LastHeroFeet = FVector::ZeroVector;
	bool bHaveHero = false;
	TWeakObjectPtr<ACMHero> Hero;
	void UpdateTrail(ACMHero* H, float Dt);
	void AddCrumb(const FVector& P, uint8 Flags);
	int32 CrumbIndexAt(double D) const;
	FVector TrailPoint(double D) const;
	/** Crumbs the puppy won't step on: the hero was jumping, in deep water, or it is the boss's clearing. */
	bool IsBlockedCrumb(const FCrumb& C) const;
	bool IsDeepAt(const FVector& Feet) const;
	FVector HeroFeet(const ACMHero* H) const;

	float Speed = 0.f;
	float Yaw = 0.f;
	float Gap = 230.f;
	float BlockedTime = 0.f;
	bool bBlocked = false;
	bool bWantPop = false;
	float PopWait = 0.f;
	float FarTime = 0.f;
	bool bPlaced = false;
	float NextLoopCheck = 0.f;
	void Follow(ACMHero* H, float Dt);
	void SkipLoops();
	/** Puts the puppy on the trail just off-screen behind the hero (or beside him if there is no trail). */
	bool PopIn(ACMHero* H, bool bAllowOnScreen);
	bool PlaceNear(ACMHero* H);
	/** A straight trail from where it stands to his feet (after it went its own way). */
	void RejoinTrail(ACMHero* H);
	bool IsOnScreen(const FVector& P) const;
	bool GroundAt(const FVector& P, float& OutZ) const;

	// Hops: across a gap the hero jumped, or a little hop of joy.
	bool bHopping = false;
	FVector HopFrom = FVector::ZeroVector, HopTo = FVector::ZeroVector;
	float HopTime = 0.f, HopDur = 0.4f, HopHeight = 25.f;
	double HopToD = 0.0;
	float JoyHop = -1.f;

	// --- Safety: fights and the Snapper's clearing ---
	float NextScan = 0.f;
	bool bFightNear = false;
	TWeakObjectPtr<AActor> Snapper;
	FVector SnapperHome = FVector::ZeroVector;
	float HoldRadius = 0.f;
	bool bHoldActive = false;
	/** He is at the Snapper's clearing and the puppy waits outside it. */
	bool bHolding = false;
	void ScanSurroundings(ACMHero* H);

	// --- Idle life ---
	enum class EMode : uint8 { Move, Stand, Sit, Scratch, LieDown, Sleep, GetUp };
	EMode Mode = EMode::Stand;
	float ModeTime = 0.f;
	float StopTime = 0.f;
	float HeroStill = 0.f;
	bool bScratched = false;
	int32 ForcedIdle = -1;   // 0 scratch, 1 sleep (test helper)
	float NextZ = 0.f;
	void SetMode(EMode M);
	void UpdateIdle(ACMHero* H, float Dt, bool bMoving);
	int32 LastHouse = -1;
	bool bModeChanged = false;
	mutable TWeakObjectPtr<class ACMArea> CachedArea;
	const class ACMArea* GetArea() const;

	// --- Sounds ---
	float NextSound = 25.f;
	float RunTime = 0.f;
	bool CanMakeSound(const ACMHero* H) const;
	void Yip(bool bOverlay = true);

	// --- Petting ---
	float PetTime = -1.f;
	float PetLength = 1.4f;
	/** This pet is the pick-up-and-snuggle (PickedUp clip present). */
	bool bPetPickUp = false;

	// --- Stage ---
	bool bStaged = false;
	bool bShadedLight = false;

	// --- v0.8.0: orders, games, treats, home and taking cover (CMPuppyPlay.cpp) ---
	EOrder Order = EOrder::Follow;
	bool bOrderSynced = false;
	enum class EAct : uint8 { None, Rejoin, GoHome, Eat, Trick, Chew, Fetch, Chase, TailShow, Cover, Snuggle, Swim, Gather };
	EAct Activity = EAct::None;
	int32 Phase = 0;
	float ActTime = 0.f, PhaseTime = 0.f, StuckTime = 0.f;
	FVector ActTarget = FVector::ZeroVector;
	FName PrevGameForPick;
	TArray<FName> ShowQueue;
	float ShowNext = 0.f;
	bool bAway = false;                 // gone home from another area: hidden until he is back in town
	FVector BedSpot = FVector::ZeroVector;
	float BedYaw = 0.f;
	float BedYawFacing() const;
	bool bHaveBed = false;
	void AnimateActivity(float Dt);
	// The treat in his hand until GiveTreat's Give (or a timer), then the bowl on the ground or the bone in its mouth.
	FName TreatPending;
	float TreatWait = 0.f;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> HandBone;
	void BeginTreat(ACMHero* H, FName Kind);
	void OnPupEvent(FName Event);
	UPROPERTY(Transient) TObjectPtr<AActor> Bed;
	void SetupHome();
	void SetOrder(EOrder O, ACMHero* H);
	void StartActivity(EAct A, ACMHero* H);
	void EndActivity(ACMHero* H, bool bRejoin);
	void TickActivity(ACMHero* H, float Dt);
	void TickOrder(ACMHero* H, float Dt);
	/** Walks freely towards Target (ground, no walls, no water); true once there. */
	bool StepToward(const FVector& Target, float WantSpeed, float Dt, float Accept = 22.f);
	bool CanStandAt(const FVector& From, const FVector& To, float& OutZ) const;
	bool IsWaterAt(const FVector& P) const;
	bool PathClear(const FVector& From, const FVector& To, float MaxStep = 40.f) const;
	void StartGame(ACMHero* H);
	// Ball
	enum class EBall : uint8 { Hidden, Held, Flying, Rolling, Resting, Carried };
	EBall BallState = EBall::Hidden;
	FVector BallFrom = FVector::ZeroVector, BallTo = FVector::ZeroVector, BallVel = FVector::ZeroVector;
	float BallTime = 0.f, BallDur = 1.f;
	int32 BallBounces = 0;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> BallMesh;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> BoneMesh;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> BowlMesh;
	void EnsureProps();
	void TickBall(float Dt);
	void SetBall(EBall S);
	// Cover in a fight
	bool bAtCover = false, bCoverIsCover = false;
	FVector CoverSpot = FVector::ZeroVector;
	float CoverPickTime = -100.f, FightCalm = 0.f, FightLength = 0.f;
	EAct ActBeforeFight = EAct::None;
	FVector FightCenter = FVector::ZeroVector;
	bool PickCover(ACMHero* H);
	bool bWheelFightClosed = false;

	// --- v0.8.0 (Matt): needs, going home worn out, and gathering after a fight (CMPuppyCare.cpp) ---
	void TickNeeds(ACMHero* H, float Dt);
	/** Adds to a need on the hero's PupStats (no hero: nothing). */
	void AddNeed(ECMPupNeed N, float Delta);
	void GoHomeTired(ACMHero* H);
	float NeedNagClock = 0.f, NextNeedNag = 60.f;
	/** The nearest coin (or heart, while he is hurt) it can fetch, within reach of the fight. */
	ACMPickup* FindGatherTarget(const ACMHero* H) const;
	TWeakObjectPtr<ACMPickup> GatherTarget;
	TArray<TWeakObjectPtr<ACMPickup>> GatherSkip;
	void TickGather(ACMHero* H, float Dt);

	// --- v0.8.0 reactions ---
	TMap<FName, double> ReactNext;
	double ReactGlobalNext = 0.0;
	bool bWasFightNear = false;
	float NearestEnemy = 1e9f;
	FVector NearestEnemyAt = FVector::ZeroVector;
	float FidgetClock = 0.f, NextFidget = 18.f;
	void TickReactions(ACMHero* H, float Dt);

	// --- v0.8.0: a swim (Matt): back by a dock or a pond after a while away, it runs and jumps in,
	// paddles about, climbs out and shakes off. ---
	float AwayFromWater = 0.f, SwimCheck = 0.f, NearWaterFor = 0.f;
	FVector SwimBank = FVector::ZeroVector, SwimEntry = FVector::ZeroVector, SwimCenter = FVector::ZeroVector;
	float SwimSurfaceZ = 0.f, SwimBankZ = 0.f;
	bool IsSwimming() const { return Activity == EAct::Swim && Phase >= 2 && Phase <= 3; }
	void TickSwimUrge(ACMHero* H, float Dt);
	bool PlanSwim(const ACMHero* H);
	void TickSwim(ACMHero* H, float Dt);
	void Droplets(int32 Count, float Spread);
public:
	/** Test helper: start a swim now if there is water close by. */
	bool StartSwimForTest();
};
