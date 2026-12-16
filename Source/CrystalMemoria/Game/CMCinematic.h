#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMCinematic.generated.h"

class ACameraActor;
class ACMHero;

/**
 * v0.8.0 (Matt): two little camera scenes.
 *
 * Area intro: the first time the hero walks into a region the bars slide in, the camera lifts
 * quickly up and off to one side, then slows into a long, gentle pan over the area while its name
 * writes itself in large letters, one by one. As the letters fade the camera zips back to the game
 * camera and play carries on. Any button hurries it along.
 *
 * Sleep: once the hero has dozed off for a few seconds the bars slide in and the camera drifts in a
 * slow circle around him, until he wakes (the hero's own input still wakes him).
 */
UCLASS()
class CRYSTALMEMORIA_API ACMCinematic : public AActor
{
	GENERATED_BODY()

public:
	ACMCinematic();

	/** The world's one cinematic director (spawned on first use). */
	static ACMCinematic* Get(const UObject* Context);
	/** Without spawning one. */
	static ACMCinematic* Find(const UObject* Context);

	/** First visit to a region: Focus is a point in it, MoveDir the way he walked in. */
	void PlayAreaIntro(ACMHero* Hero, const FText& Title, const FVector& Focus, const FVector& MoveDir);

	bool IsPlaying() const { return Kind != EKind::None; }
	/** The bars should be in (the HUD slides them and steps the widgets aside). */
	bool WantsLetterbox() const;

	/** The intro's title: its text and how far it is (seconds since the first letter; < 0 = none). */
	FString GetTitle() const { return Title; }
	float GetTitleTime() const;
	/** Letters per second and when the letters start to fade (seconds after the first letter). */
	static constexpr float LetterRate = 9.f;
	float TitleFadeAt() const;
	static constexpr float TitleFadeLen = 0.6f;

protected:
	virtual void Tick(float DeltaSeconds) override;

private:
	enum class EKind : uint8 { None, Intro, Sleep };
	EKind Kind = EKind::None;
	float T = 0.f;
	bool bReturning = false;
	float ReturnT = 0.f;
	TWeakObjectPtr<ACMHero> Hero;
	UPROPERTY(Transient) TObjectPtr<ACameraActor> Cam;

	// Intro
	FString Title;
	FVector Focus = FVector::ZeroVector, StartLoc = FVector::ZeroVector, HighLoc = FVector::ZeroVector;
	FRotator StartRot = FRotator::ZeroRotator;
	FVector OrbitDir = FVector::ForwardVector;
	float OrbitR = 0.f, OrbitH = 0.f;
	float StartFOV = 50.f;
	float IntroLen = 7.f;

	// Sleep
	float SleepYaw = 0.f;
	float SleepIn = 0.f;

	void EnsureCam(const FVector& Loc, const FRotator& Rot, float FOV);
	void TickIntro(float Dt);
	void TickSleep(float Dt);
	void ReturnToGame(float BlendTime);
	void Finish();
};
