#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMAnimStage.generated.h"

class ACMHero;
class ACameraActor;
class UProceduralMeshComponent;
class UCanvas;
class UCMUIKit;

/**
 * v0.8.0 Hero Animation Stage (launch with -CMStage, development builds): the real hero on a plain
 * floor far from the play area, an orbiting camera, and keys to step through his cm-anim clips.
 * His puppy stands beside him: Tab switches the subject between the Hero and the Puppy rig.
 * A clip the Animation Studio adds or changes in the exchange folder is switched to at once and a
 * contact sheet of it (8 frames, front and side) is written to <exchange>/_preview/Hero/<Clip>.jpg.
 * Saving is off while the stage runs.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMAnimStage : public AActor
{
	GENERATED_BODY()

public:
	ACMAnimStage();
	/** True when the game was started with -CMStage (never in Shipping). */
	static bool Requested();
	static ACMAnimStage* Get(const UWorld* World);
	void DrawOverlay(UCanvas* Canvas, UCMUIKit* Kit);
	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> Floor;
	UPROPERTY(Transient) TObjectPtr<ACameraActor> Cam;
	TWeakObjectPtr<ACMHero> Hero;
	TWeakObjectPtr<class ACMPuppy> Puppy;
	/** 0: the Hero rig, 1: the Puppy rig. */
	int32 Subject = 0;
	int32 SubjectIndex[2] = { 0, 0 };
	FString SubjectRig() const { return Subject == 1 ? TEXT("Puppy") : TEXT("Hero"); }
	TArray<FString> ListClips(const FString& Rig) const;
	void SetSubject(int32 NewSubject);
	void PlacePuppy();
	/** The clip time of the subject's preview layer. */
	float SubjectTime() const;

	TArray<FString> Clips;   // clip names for the subject's rig
	int32 Index = 0;
	int32 SpeedIdx = 0;      // 1, 0.5, 0.25, 0.1
	bool bPaused = false, bTreadmill = false, bGear = true, bBow = false;
	/** v0.8.0: where a Hero clip plays: 0 alone (the clip and nothing else), 1 base, 2 overlay, 3 face
	 *  (on the live layers over his idle, as the game would play it). L cycles it, Enter replays. */
	int32 LayerMode = 0;
	static const TCHAR* LayerName(int32 M) { return M == 1 ? TEXT("base") : M == 2 ? TEXT("overlay") : M == 3 ? TEXT("face") : TEXT("alone"); }
	float OrbitYaw = 35.f, OrbitPitch = 8.f, Dist = 950.f, LookZ = 105.f;
	float Scroll = 0.f;
	bool bPlaced = false;
	bool bCamMovedLast = false;
	int32 LogFrames = 0;
	TMap<FString, FDateTime> StudioStamps;
	bool bStampsKnown = false;
	TArray<FString> SheetQueue;
	FString Status;
	double StatusUntil = 0.0;
	double NextRefresh = 0.0;

	void RefreshClips();
	void PlayCurrent();
	void Select(int32 NewIndex);
	void StepFrames(int32 N);
	void Say(const FString& S, float Seconds = 3.f);
	void QueueSheet(const FString& Clip);
	void PlaceHero();
	void ApplyGear();
	FString SheetPath(const FString& Clip) const;
};
