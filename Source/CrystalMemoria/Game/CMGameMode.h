#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "CMGameMode.generated.h"

class ACMArea;
class ACMHero;
class ACharacter;
struct FCMWorldData;

/**
 * Sets up a playable area: makes sure lighting and the voxel area exist, spawns the hero at the
 * map's start tile, handles respawns, travel between areas and on-screen messages.
 */
UCLASS()
class CRYSTALMEMORIA_API ACMGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ACMGameMode();

	/** Map file to use when the level has no ACMArea placed (keyed by level name, e.g. L_Meadow -> Meadow). */
	UPROPERTY(EditAnywhere, Category = "Area")
	FString DefaultMapName = TEXT("Meadow");

	void ShowMessage(const FText& Text, float Seconds = 3.f);
	void OnHeroDied(ACMHero* Hero);
	void TravelToArea(FName AreaName);

	FText GetMessage() const;
	float GetMessageAlpha() const;
	/** A big stylized title across the screen (a boss's name), for Seconds of real time. */
	void ShowTitleCard(const FText& Text, float Seconds, FName Boss = NAME_None);
	/** v0.7.8: the boss whose art card is showing (see FCMBossCard), or none (the plain name). */
	FName GetTitleBoss() const { return TitleBoss; }
	/** The art card's opacity now (fades in, holds, fades out; quick fade when skipped); -1 when none. */
	float GetTitleCardAlpha() const;
	/** v0.7.8: how far the art card's exit (swipe or fold) has gone, 0..1; 0 for a fading card. */
	float GetTitleCardExit() const;
	/** Any key or button: fade the art card out now (the press still reaches the game). */
	void SkipTitleCard();
	FText GetTitleCard() const { return TitleCard; }
	/** 0..1 progress through the title card, or -1 when none is showing. */
	float GetTitleCardProgress() const;
	/** A full-screen flash that fades out. */
	void ScreenFlash(const FLinearColor& Color, float Seconds);
	/** A little speech bubble over an actor ("Meow!"), Height cm above its origin. */
	void ShowBubble(AActor* Over, const FText& Text, float Seconds, float Height = 80.f);
	struct FBubble { TWeakObjectPtr<AActor> Actor; FText Text; float Start = 0.f, End = 0.f, Height = 80.f; };
	const TArray<FBubble>& GetBubbles() const { return Bubbles; }
	FLinearColor GetScreenFlash() const;

	// --- Dialogue (one or two lines per page; interact again to advance) ---
	/** Choices (e.g. Yes / No) appear on the last page; OnChoice gets the picked index after the box closes. */
	void StartDialogue(const FText& Speaker, const TArray<FText>& Pages, const TArray<FText>& Choices = TArray<FText>(), TFunction<void(int32)> OnChoice = nullptr, AActor* SpeakerActor = nullptr);
	/** Who is talking: the speech bubble floats above them (null: above the hero). */
	AActor* GetDialogueActor() const { return DialogueActor.Get(); }
	/** Moves to the next page; closes the box after the last one. */
	void AdvanceDialogue();
	bool IsDialogueOpen() const { return DialoguePages.Num() > 0; }
	FText GetDialogueSpeaker() const { return DialogueSpeaker; }
	FText GetDialoguePage() const { return DialoguePages.IsValidIndex(DialoguePage) ? DialoguePages[DialoguePage] : FText::GetEmpty(); }
	bool IsLastDialoguePage() const { return DialoguePage >= DialoguePages.Num() - 1; }
	const TArray<FText>& GetDialogueChoices() const { return DialogueChoices; }
	/** True once the last page with choices is fully shown. */
	bool IsDialogueChoosing() const;
	/** Picks a choice: closes the box, then runs the choice callback. */
	void ChooseDialogue(int32 Index);
	/** Characters revealed per second by the typewriter. */
	static constexpr float TypeSpeed = 60.f;
	/** Seconds since the current page appeared (for the typewriter effect). */
	float GetDialoguePageAge() const;
	/** The area the hero is in. v0.7.9: in the open world, the region he stands in. */
	ACMArea* GetArea() const;
	/** v0.7.9: every region of the open world (one area when the world is off). */
	const TArray<TObjectPtr<ACMArea>>& GetAreas() const { return Areas; }
	ACMArea* AreaNamed(const FString& MapName) const;
	/** Where the hero comes back after falling: the last rest spot (crystal, waystation, bed), else the area's start. */
	FVector GetRespawnLocation() const;

protected:
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual APawn* SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot) override;
	virtual void StartPlay() override;

private:
	TWeakObjectPtr<AActor> DialogueActor;
	ACMArea* FindOrCreateArea();
	void EnsureLighting();

	UPROPERTY(Transient) TObjectPtr<ACMArea> Area;
	UPROPERTY(Transient) TArray<TObjectPtr<ACMArea>> Areas;
	TSharedPtr<FCMWorldData> WorldData;
	TWeakObjectPtr<ACMArea> LastArea;
	/** Characters standing where the ground is not built: held still until it is. */
	TSet<TWeakObjectPtr<ACharacter>> Asleep;
	FTimerHandle WorldTimer;
	/** v0.7.9: region changes (banner, music, enemies) and holding far characters still. */
	void UpdateWorld();
	FText Message;
	float MessageEnd = 0.f;
	float MessageStart = 0.f;
	FText TitleCard;
	FName TitleBoss;
	float TitleFadeIn = 0.35f, TitleFadeOut = 0.5f;
	int32 TitleExit = 0;
	float TitleStart = 0.f, TitleEnd = 0.f;
	TArray<FBubble> Bubbles;
	FLinearColor FlashColor = FLinearColor::White;
	float FlashStart = 0.f, FlashEnd = 0.f;
	float LastTravelAttempt = -100.f;

	FText DialogueSpeaker;
	TArray<FText> DialoguePages;
	int32 DialoguePage = 0;
	TArray<FText> DialogueChoices;
	TFunction<void(int32)> DialogueOnChoice;
	float DialoguePageStart = 0.f;
};
