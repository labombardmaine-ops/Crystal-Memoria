#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "CMInteractable.generated.h"

class ACMHero;

UINTERFACE(MinimalAPI)
class UCMInteractable : public UInterface
{
	GENERATED_BODY()
};

/**
 * Anything the hero can use with A / E: signs to read, and later switches, levers and push
 * blocks. The hero picks the nearest one it is roughly facing, shows its prompt
 * ("Read", "Push", ...) above it, and calls Interact when the button is pressed.
 * (NPCs, chests and memory crystals are handled by the hero directly, the same way.)
 */
class CRYSTALMEMORIA_API ICMInteractable
{
	GENERATED_BODY()
public:
	/** Short verb for the prompt: Read, Open, Push, Pull, Enter... */
	virtual FText GetInteractVerb() const = 0;
	/** How close (cm, from GetInteractPoint) the hero must be. */
	virtual float GetInteractRange() const { return 170.f; }
	/** Where distance is measured from and the prompt floats above. */
	virtual FVector GetInteractPoint() const = 0;
	virtual bool CanInteract(const ACMHero* Hero) const { return true; }
	virtual void Interact(ACMHero* Hero) = 0;
};
