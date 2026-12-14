#include "World/CMSlippery.h"

namespace
{
	TArray<TWeakObjectPtr<UCMSlipperyComponent>>& Registry()
	{
		static TArray<TWeakObjectPtr<UCMSlipperyComponent>> R;
		return R;
	}
}

const TArray<TWeakObjectPtr<UCMSlipperyComponent>>& UCMSlipperyComponent::All()
{
	Registry().RemoveAll([](const TWeakObjectPtr<UCMSlipperyComponent>& P) { return !P.IsValid(); });
	return Registry();
}

bool UCMSlipperyComponent::Contains(const FVector& Feet) const
{
	if (!bSlippery) return false;
	const FVector C = GetComponentLocation();
	const float S = GetComponentScale().X;
	return FVector::DistSquared2D(C, Feet) <= FMath::Square(Radius * S) && FMath::Abs(Feet.Z - C.Z) <= HalfHeight;
}

void UCMSlipperyComponent::OnRegister()
{
	Super::OnRegister();
	Registry().AddUnique(this);
}

void UCMSlipperyComponent::OnUnregister()
{
	Registry().Remove(this);
	Super::OnUnregister();
}
