#pragma once

#include "CoreMinimal.h"
#include "Characters/CMEnemy.h"
#include "CMEnemyTypes.generated.h"

class UProceduralMeshComponent;

/**
 * Blue mushroom with big eyes and a round mouth. Hops toward the hero; at a few meters it stops,
 * puffs up its cap and spits a slow puff of spores that stings and slows on touch.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMCapling : public ACMEnemy
{
	GENERATED_BODY()
public:
	ACMCapling();
protected:
	virtual void BuildBody() override;
	virtual void UpdateAI(float DeltaSeconds) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Landed(const FHitResult& Hit) override;
	float NextHop = 0.f;
	float NextSpit = 0.f;
	/** >= 0 while puffing up before a spit. */
	float PuffTime = -1.f;
	void Spit();
};

/** Grass beetle: hides low in tall grass, lunges when the hero comes close, then recovers. */
UCLASS()
class CRYSTALMEMORIA_API ACMReedskitter : public ACMEnemy
{
	GENERATED_BODY()
public:
	ACMReedskitter();
protected:
	enum class EState : uint8 { Lurk, Lunge, Recover };
	virtual void BuildBody() override;
	virtual void UpdateAI(float DeltaSeconds) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool IsContactDangerous() const override { return State == EState::Lunge; }
	EState State = EState::Lurk;
	FVector LungeDir = FVector::ForwardVector;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Legs;
};

/** Riverbank crab: sidesteps, blocks hits from the front unless they are charged to stage 2+. */
UCLASS()
class CRYSTALMEMORIA_API ACMShoalcrab : public ACMEnemy
{
	GENERATED_BODY()
public:
	ACMShoalcrab();
protected:
	virtual void BuildBody() override;
	virtual void UpdateAI(float DeltaSeconds) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool CanBeHurtBy(const FCMHit& Hit) const override;
	float DustTimer = 0.f;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ClawL;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ClawR;
	float StrafeSign = 1.f;
};

/**
 * Tuskboar: a stocky wild boar. Paws the ground and snorts, then charges in a straight line at
 * where the hero stood and gores upward with its tusks. Charging into a tree, rock or wall
 * crashes it: it sits dazed under circling stars (double damage) and then shakes it off.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMTuskboar : public ACMEnemy
{
	GENERATED_BODY()
public:
	ACMTuskboar();
protected:
	enum class EState : uint8 { Roam, Paw, Charge, Gore, Recover, Crash, Dazed, Shake };
	virtual void BuildBody() override;
	virtual void UpdateAI(float DeltaSeconds) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual float ModifyDamage(const FCMHit& Hit, float Damage) const override;
	virtual float CurrentContactDamage() const override { return State == EState::Charge ? ContactDamage * 1.4f : ContactDamage; }
	virtual bool IsContactDangerous() const override { return State != EState::Dazed && State != EState::Crash && State != EState::Shake && State != EState::Recover; }
	void SetState(EState S);
	/** Sharp stop against blocking geometry: debris by what was hit, then dazed. */
	void StartCrash();
	FVector SnoutLocation() const;

	EState State = EState::Roam;
	FVector ChargeDir = FVector::ForwardVector;
	FVector ChargeStart = FVector::ZeroVector;
	float ChargeLength = 0.f;
	FVector LastChargeLoc = FVector::ZeroVector;
	float BlockedTime = 0.f;
	bool bGoreHit = false;
	/** No new charge before this time; after a crash it also backs off sideways first. */
	float NoChargeUntil = 0.f;
	FVector BackOffDir = FVector::ZeroVector;
	float BackOffUntil = 0.f;
	float NextPuff = 0.f;

	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> BodyPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> HeadPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> TailPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> DizzyEyes;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Legs;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Stars;
	UPROPERTY(Transient) TObjectPtr<class ACMArea> Area;
};

/** One crystal shard due to burst out of the ground. */
struct FCMSnapperShard { FVector Location; float Time; bool bDone; };

/**
 * Mini-boss: the Giant Crystal Snapper, a huge snapping turtle with crystals growing from its shell.
 * v0.8.0 rework (Matt's design): three times its old size (cm.Snapper.Scale) and slow. Come near
 * its mouth and it snaps, fast. Its main attack: it plants itself, its crystals glow and pull blue
 * motes in out of the air, then it blasts a huge beam of crystal energy that sweeps after the hero
 * (boulders block it, for a while). Its crystal clusters are weak points the lock-on picks: shots
 * there fill its stagger gauge, twice as fast while they glow; full, it collapses and the hero can
 * wail on it with the sword. Stand beside it and it rears and stomps (a shockwave to jump). At 30%
 * health a short scene: it rages, the crystals turn red, and from then on it charges red and
 * blasts red beams that leave lines of erupting red shards.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMCrystalSnapper : public ACMEnemy
{
	GENERATED_BODY()
public:
	ACMCrystalSnapper();
	/** Save flag for a defeated Snapper (older saves used "Mossback"). */
	static const FName BossFlag;
	virtual ECMHitResult ReceiveHit(const FCMHit& Hit) override;
	virtual ECMHitResult ReceiveWeakPointHit(int32 Index, const FCMHit& Hit) override;
protected:
	enum class EState : uint8 { Sleep, Walk, Bite, Rear, Impact, Recover, BeamCharge, BeamFire, Enrage };
	virtual void BuildBody() override;
	virtual void UpdateAI(float DeltaSeconds) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual bool CanBeHurtBy(const FCMHit& Hit) const override;
	virtual float ModifyDamage(const FCMHit& Hit, float Damage) const override;
	/** Only its front feet coming down from a rear hurt by touch (beside it is where the sword works). */
	virtual bool IsContactDangerous() const override { return State == EState::Rear && StateTime > 0.5f; }
	virtual void Die(const FCMHit& Hit) override;
	virtual void DeathBurst(const FCMHit& Hit) override;
	virtual void OnStaggered() override;
	void SetState(EState S);
	bool IsEnraged() const { return Health < MaxHealth * 0.5f; }
	bool IsFromFront(const FCMHit& Hit) const;
	FVector Forward() const { return FRotator(0, BodyYaw, 0).Vector(); }
public:
	/** For tests: which way it faces (world yaw). */
	float GetFacingYawForTest() const { return BodyYaw + GetActorRotation().Yaw; }
	class USceneComponent* HeadForTest() const;
	/** Tests (joint-gap check): each bending part's turn and shift from its rest, in its parent's frame. */
	void JointDeltasForTest(TArray<TPair<FName, FTransform>>& Out) const;
	class USceneComponent* KneeForTest(int32 I) const;
	class USceneComponent* NeckForTest(int32 I) const;
	float JawForTest() const;
	/** Tests (v0.8.0 rework). */
	float ScaleForTest() const { return BossScale; }
	int32 WeakPointCountForTest() const { return WeakPoints.Num(); }
	class ACMWeakPoint* WeakPointForTest(int32 I) const { return WeakPoints.IsValidIndex(I) ? WeakPoints[I].Get() : nullptr; }
	FName StateNameForTest() const;
	bool IsRedForTest() const { return bPhase3Started; }
	bool IsBeamOnForTest() const { return State == EState::BeamFire && BeamOn > 0.5f; }
	int32 BeamHitsForTest() const { return BeamHits; }
	/** Tests: start the beam now (from its charge). */
	void ForceBeamForTest() { if (State == EState::Walk || State == EState::Recover) { SetState(EState::BeamCharge); } }
	/** Tests: the point the arena keeps it inside, and its radii. */
	FVector ArenaCenterForTest() const { return ArenaCenter(); }
	FVector2D ArenaRadiiForTest() const;
	/** v0.8.0, for the puppy: the circle it waits outside of (the whole, bigger clearing). False until known. */
	bool GetPuppyHold(FVector& OutCenter, float& OutRadius) const
	{
		if (!bArenaFound) return false;
		OutCenter = ArenaMid; OutRadius = FMath::Max(ArenaR.X, ArenaR.Y) + 600.f;
		return true;
	}
protected:
	void StartImpact();
	void TickEffects(float DeltaSeconds);
	void HurtHero(float Damage, const FVector& From, float Knockback);
	/** The wake-up scene: the camera circles the sleeping Snapper, it wakes and roars, its name
	 *  fills the screen and the boss music starts. Shorter (and skippable) after the first time. */
	void StartIntro();
	void TickIntro(float DeltaSeconds);
	void EndIntro();
	float IntroTime = -1.f;
	bool bQuickIntro = false;
	bool bRoared = false, bBlendBack = false;
	bool bRoarTitle = false, bRoarMusic = false, bEnrageRoared = false;
	float EnrageRoarTime = -1.f, RoarLineAcc = 0.f, RoarRingAcc = 0.f, RoarDustAcc = 0.f;
	/** The roar's blast: dust ring, the hero pushed back, camera shake and rumble. */
	void StartRoarImpact(float Len, float Strength);
	/** Per frame while roaring: motion lines and shock arcs from the mouth, blown dust and leaves. */
	void RoarEffects(float DeltaSeconds, float K, float Strength);
	FVector IntroCenter = FVector::ZeroVector;
	/** The way it faced when the scene began; the camera is placed from this. */
	float IntroFaceYaw = 0.f;
	float IntroStartYaw = 0.f;
	UPROPERTY(Transient) TObjectPtr<class ACameraActor> CineCam;
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> SnoreSound;

	EState State = EState::Sleep;
	/** Which way the stomp's shockwave and shards run. */
	FVector LungeDir = FVector::ForwardVector;
	float NextSignature = 0.f;
	float NextBite = 0.f;
	float NextStomp = 0.f;
	/** How long the hero has stood beside or behind it, away from the mouth (it stomps). */
	float FlankTime = 0.f;
	bool bBiteHit = false;
	float StepPhase = 0.f;
	/** Phase 3 (30% of its health left, after its rage scene): red crystals, red charge, red beams. */
	bool IsPhase3() const { return Health < MaxHealth * 0.3f; }
	bool bPhase3Started = false;
	/** How far the neck is stretched (1 = rest). */
	float NeckStretch = 1.f;

	// --- v0.8.0 rework: size, mouth, weak points, the beam, the stagger and the rage scene ---
	/** How much bigger than the old Snapper (cm.Snapper.Scale, read when it spawns). */
	float BossScale = 1.f;
	/** The middle of its mouth (between head and jaw), and that point on the ground. */
	FVector MouthPoint() const;
	FVector MouthGround() const;
	/** One weak point per crystal cluster, found from the crystal voxels. */
	UPROPERTY(Transient) TArray<TObjectPtr<class ACMWeakPoint>> WeakPoints;
	void SpawnWeakPoints();
	/** Fills the stagger gauge by Amount (a share of StaggerMax is StaggerMax * x). */
	void AddStagger(float Amount);
	/** The crystals are lit up (charging): weak-point hits count double. */
	bool CrystalsCharged() const { return State == EState::BeamCharge && StateTime > 0.4f; }
	float ChargeTime() const;
	float BeamTime() const { return bPhase3Started ? 3.0f : 2.6f; }
	/** The beam: where it points (yaw), how far it reaches this frame, on/off fade. */
	float BeamYaw = 0.f;
	/** The aim locks this long before the beam fires (red: a little later); the beam then holds that line. */
	float BeamLockLead() const { return bPhase3Started ? 0.45f : 0.6f; }
	bool bBeamAimLocked = false;
	float BeamAimDist = 1500.f;
	float BeamOn = 0.f;
	float BeamLen = 0.f;
	FVector BeamFrom = FVector::ZeroVector, BeamTo = FVector::ZeroVector;
	float NextBeamHurt = 0.f;
	int32 BeamHits = 0;
	float BeamRockTime = 0.f;
	float ShardDropAcc = 0.f;
	float ChargeMoteAcc = 0.f;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> BeamCore;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> BeamCoreMat;
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> BeamLight;
	UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> BeamEndLight;
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> ChargeSound;
	void BuildBeam();
	void TickBeamCharge(float DeltaSeconds);
	void TickBeamFire(float DeltaSeconds);
	void UpdateBeamVisual(float DeltaSeconds);
	FLinearColor BeamColor() const { return bPhase3Started ? FLinearColor(1.f, 0.12f, 0.06f) : FLinearColor(0.1f, 0.7f, 1.f); }
	/** The rage scene at 30%: camera on its face, it shakes, roars, the crystals burn red. */
	float RageTime = -1.f;
	bool bRageRoared = false;
	UPROPERTY(Transient) TObjectPtr<class ACameraActor> RageCam;
	void StartRage();
	void TickRage(float DeltaSeconds);
	void TurnCrystalsRed();
	/** The middle of the clearing and the oval it keeps inside (cm). */
	FVector ArenaCenter() const;
	TArray<FVector> LegRest;
	float RedShift = 0.f;
	FLinearColor CrystalColor() const { return FMath::Lerp(FLinearColor(0.08f, 0.62f, 1.f), FLinearColor(1.f, 0.08f, 0.06f), RedShift); }

	/** Expanding shockwave ring after the slam. */
	FVector WaveCenter = FVector::ZeroVector;
	float WaveAge = -1.f;
	bool bWaveHit = false;
	/** Crystal shards erupting along a line, one after another. */
	TArray<FCMSnapperShard> Shards;
	bool bShardHit = false;

	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> ShellPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> NeckPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> HeadPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> JawPart;
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> TailPart;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> FrontLegs;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> BackLegs;
	/** Feet hinged under each leg (FL, FR, BL, BR), from the Model Workshop's knee split; may be null. */
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> FootParts;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> Crystals;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> CrystalMaterial;
	/** Glowing red eyes (their own glow material), shut while it sleeps. */
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> EyesPart;
	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> EyeMaterial;
	float EyeGlow = 0.f;
	float CrystalGlow = 0.1f;
	FVector HeadRest = FVector::ZeroVector;
	/** v0.7.8 Behemoth model (cm.Snapper.Model 1): the extra joints its rig has. The first neck and
	 *  tail pieces are NeckPart / TailPart; the hips are FrontLegs / BackLegs. */
	bool bBehemoth = false;
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> NeckChain;   // Neck2..Neck4
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> TailChain;   // Tail2..Tail5
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> KneeParts;
	TMap<FName, TPair<TWeakObjectPtr<USceneComponent>, FTransform>> JointRest;   // FL FR BL BR
	UPROPERTY(Transient) TArray<TObjectPtr<UProceduralMeshComponent>> ClawParts;   // every claw
	TArray<int32> ClawLeg;                                                         // which leg each claw is on
	UPROPERTY(Transient) TObjectPtr<UProceduralMeshComponent> TonguePart;
	TArray<FVector> NeckRest;
	/** Centimetres per "voxel" in the animation's offsets (the classic model's 7 cm voxels), so the
	 *  moves stay the same size whatever the model's own voxel size. */
	float AnimUnit = 7.f;
	/** How far the strike's stretch reaches per unit, relative to the classic 35 cm neck. */
	float NeckReachScale = 1.f;
	bool BuildBehemoth();
	/** Cyan lights in the crystal clusters, so their glow spills onto the shell, ground and hero. */
	UPROPERTY(Transient) TArray<TObjectPtr<class UPointLightComponent>> CrystalLights;
	float LightFlash = 0.f;
	void AddCrystalLights();
	float TailYaw = 180.f, TailPitch = -8.f;

	// --- The arena (v0.7): boulders, the falling tree, the leash and a reset when the hero falls ---
	TArray<TWeakObjectPtr<class ACMArenaRock>> Rocks;
	TWeakObjectPtr<class ACMArenaTree> ExitTree;
	bool bArenaFound = false, bFightOn = false, bAwaitReset = false;
	FVector Home = FVector::ZeroVector;
	float HomeYaw = 0.f;
	TArray<FCMVoxelGrid> CrystalGridsBlue;
	void FindArena();
	/** The nearest standing boulder in front, within Reach and a lane HalfWidth wide. */
	class ACMArenaRock* RockAhead(float Reach, float HalfWidth) const;
	/** Smash a rock with the body and reel from it. */
	void SmashRock(class ACMArenaRock* Rock);
	/** Keeps a point inside the clearing (Margin cm in from its edge). */
	FVector ClampToArena(const FVector& P, float Margin = 0.f) const;
	/** v0.8.0: the clearing's middle and radii, from the map's SnapperArena spot (4x the old area). */
	FVector ArenaMid = FVector::ZeroVector;
	FVector2D ArenaR = FVector2D(880.f, 700.f);
	void ResetFight();
};

