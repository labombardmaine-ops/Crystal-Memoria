#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CMLayout.generated.h"

struct FCMTileMap;

/**
 * v0.7.8 (dev and test builds only): Matt's Town Layout Editor writes "<Region>.cmlayout.json"
 * (format "cm-layout" v1) into cm.Layout.ExchangeDir. It is an edit list against
 * Content/MapData/<Region>.txt: objects moved, turned or deleted, and labelled suggestion boxes.
 * It is applied to the parsed map before anything is built, so moved buildings get their doors,
 * roofs and colliders the normal way. Shipping builds never read it.
 */
namespace CMLayout
{
	/** A suggestion box from the editor (not a game object), in the region's tile frame. */
	struct FSuggestion
	{
		FString Id, Label, Note;
		FVector2D Center = FVector2D::ZeroVector; // tiles (47.5 = middle of tile 47)
		FVector2D Size = FVector2D(1, 1);         // tiles, before turning
		float Turn = 0.f;                         // degrees clockwise seen from above
		FLinearColor Color = FLinearColor(1.f, 0.8f, 0.2f);
	};

	/** The folder the editor writes to (cvar cm.Layout.ExchangeDir). */
	FString ExchangeDir();

	/**
	 * Reads <dir>/<Region>.cmlayout.json if there is one and applies it to Map (spawns, props and
	 * footprint tiles). bLog: write each applied and skipped change to the log and keep the report
	 * for CMLayoutInfo. Returns false when there is no file (or it could not be read).
	 */
	bool Apply(FCMTileMap& Map, const FString& Region, TArray<FSuggestion>* OutSuggestions, bool bLog);

	/** What the last logged Apply did, one line per change (for CMLayoutInfo). */
	const TArray<FString>& LastReport();

	/** FNV-1a (32-bit) of a map file's text, line endings as LF, as 8 lowercase hex digits. */
	FString Fingerprint(const FString& FileText);
}

/** One suggestion box drawn in the world: a translucent coloured box about 3 m tall, its label above. */
UCLASS(NotPlaceable)
class CRYSTALMEMORIA_API ACMLayoutBox : public AActor
{
	GENERATED_BODY()

public:
	ACMLayoutBox();
	void Setup(const CMLayout::FSuggestion& S, const FVector& GroundCenter);
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY() TObjectPtr<class UTextRenderComponent> Label;
	FVector Extent = FVector(50.f);
	FQuat Rot = FQuat::Identity;
	FColor Fill, Edge;
};
