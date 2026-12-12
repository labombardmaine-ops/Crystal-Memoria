#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "CMGameMode.generated.h"

class ACMArea;
class ACMHero;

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
	ACMArea* GetArea() const { return Area; }

protected:
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual APawn* SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot) override;
	virtual void StartPlay() override;

private:
	ACMArea* FindOrCreateArea();
	void EnsureLighting();

	UPROPERTY(Transient) TObjectPtr<ACMArea> Area;
	FText Message;
	float MessageEnd = 0.f;
	float MessageStart = 0.f;
	float LastTravelAttempt = -100.f;
};
