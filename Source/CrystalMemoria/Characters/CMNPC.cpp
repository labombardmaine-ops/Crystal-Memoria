#include "Characters/CMNPC.h"
#include "World/CMSea.h"
#include "Characters/CMSkelBody.h"
#include "World/CMDayNight.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

using namespace CMPal;

namespace
{
	/** Colors and accessories for one villager. */
	struct FLook
	{
		uint8 Skin = CMPal::Skin;
		uint8 Hair = HairBrown;
		uint8 Shirt = ClothBlue;
		uint8 Pants = ClothBrown;
		uint8 ApronColor = 0;      // 0 = no apron
		uint8 BeardColor = 0;      // 0 = no beard
		bool bRobe = false;        // legs share the shirt color, no belt
		bool bHelmet = false;
		bool bBun = false;
		bool bShortSleeves = false;
		bool bStrawHat = false;
		int32 Prop = 0;            // 0 none, 1 staff, 2 spear, 3 hammer, 4 fishing rod
	};

	FLook LookFor(FName NPCRole, int32 Variant)
	{
		FLook L;
		if (NPCRole == TEXT("Elder")) { L.Hair = HairWhite; L.BeardColor = HairWhite; L.Shirt = ClothPurple; L.Pants = ClothPurple; L.bRobe = true; L.Prop = 1; }
		else if (NPCRole == TEXT("Guard")) { L.Shirt = ClothBlue; L.Pants = LeatherDark; L.bHelmet = true; L.Prop = 2; }
		else if (NPCRole == TEXT("Shopkeeper")) { L.Skin = SkinTan; L.Hair = HairBlack; L.Shirt = ClothYellow; L.ApronColor = ApronGreen; }
		else if (NPCRole == TEXT("Smith")) { L.Hair = HairAuburn; L.BeardColor = HairAuburn; L.Shirt = ClothBrown; L.ApronColor = Apron; L.bShortSleeves = true; L.Prop = 3; }
		else if (NPCRole == TEXT("Fisher") && Variant == 1) { L.Skin = SkinTan; L.Hair = HairBlack; L.Shirt = ClothYellow; L.Pants = ClothBlue; L.bShortSleeves = true; L.bStrawHat = true; L.Prop = 4; }
		else if (NPCRole == TEXT("Fisher")) { L.Hair = HairAuburn; L.Shirt = ClothBlue; L.Pants = ClothBrown; L.bShortSleeves = true; L.bStrawHat = true; L.Prop = 4; }
		else if (NPCRole == TEXT("Innkeeper")) { L.Hair = HairBlonde; L.bBun = true; L.Shirt = ClothRed; L.ApronColor = Tunic; }
		else
		{
			static const uint8 Skins[2] = { CMPal::Skin, SkinTan };
			static const uint8 Hairs[4] = { HairBrown, HairBlack, HairBlonde, HairAuburn };
			static const uint8 Shirts[4] = { ClothGreen, ClothBlue, ClothRed, ClothYellow };
			static const uint8 Pants[3] = { ClothBrown, LeatherDark, ClothBlue };
			L.Skin = Skins[Variant % 2];
			L.Hair = Hairs[(Variant + 1) % 4];
			L.Shirt = Shirts[Variant % 4];
			L.Pants = Pants[Variant % 3];
			L.bBun = Variant % 2 == 1;
		}
		return L;
	}
}

ACMNPC::ACMNPC()
{
	GetCapsuleComponent()->InitCapsuleSize(34.f, 88.f);
	MaxHealth = 1.f;
	BodyVoxelSize = 7.5f;
	// NPCs are never possessed; still let gravity settle them onto the ground.
	GetCharacterMovement()->bRunPhysicsWithNoController = true;
	GetCharacterMovement()->MaxWalkSpeed = 0.f;
}

void ACMNPC::BeginPlay()
{
	BodyYaw = HomeYaw;
	if (NPCRole == TEXT("Fisher")) { BodyVoxelSize = 6.f; } // a boy, a head shorter than the grown-ups
	Super::BeginPlay();
	Phase = Variant * 1.7f;
	BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
}

void ACMNPC::BuildBody()
{
	const FLook L = LookFor(NPCRole, Variant);

	// Legs (pivot at the hip).
	FCMVoxelGrid Leg(4, 4, 6);
	Leg.Box(0, 0, 0, 3, 3, 0, L.bRobe ? L.Pants : LeatherDark);
	Leg.Box(0, 0, 1, 3, 3, 5, L.Pants);
	AddPart(TEXT("LegL"), Leg, FVector(2, 2, 6), nullptr, FVector(0, -2.f, 6));
	AddPart(TEXT("LegR"), Leg, FVector(2, 2, 6), nullptr, FVector(0, 2.f, 6));

	// Torso: shirt, belt, optional apron on the front (+X) face.
	FCMVoxelGrid Body(6, 10, 7);
	Body.Box(0, 0, 0, 5, 9, 6, L.Shirt);
	if (!L.bRobe) { Body.Box(0, 0, 1, 5, 9, 1, Leather); }
	if (L.ApronColor) { Body.Box(5, 2, 0, 5, 7, 5, L.ApronColor); Body.Box(5, 3, 6, 5, 6, 6, L.ApronColor); }
	if (L.bHelmet) { Body.Box(0, 0, 5, 5, 9, 6, Steel); } // shoulder plates
	if (L.bRobe) { Body.Box(5, 4, 0, 5, 5, 6, Gold); }   // robe trim
	Torso = AddPart(TEXT("Torso"), Body, FVector(3, 5, 0), nullptr, FVector(0, 0, 6));

	// Arms: sleeve, then skin down to the hand.
	FCMVoxelGrid Arm(3, 3, 7);
	Arm.Box(0, 0, 0, 2, 2, 6, L.Skin);
	Arm.Box(0, 0, L.bShortSleeves ? 5 : 2, 2, 2, 6, L.Shirt);
	ArmL = AddPart(TEXT("ArmL"), Arm, FVector(1.5f, 1.5f, 7), Torso, FVector(0, -6.5f, 7));
	ArmR = AddPart(TEXT("ArmR"), Arm, FVector(1.5f, 1.5f, 7), Torso, FVector(0, 6.5f, 7));

	// Head: face toward +X, hair cap and sides, optional bun, beard or helmet.
	FCMVoxelGrid H(11, 11, 12);
	H.Box(1, 1, 0, 9, 9, 7, L.Skin);
	H.Box(9, 2, 3, 9, 3, 4, Eye); H.Set(9, 3, 4, EyeWhite);
	H.Box(9, 7, 3, 9, 8, 4, Eye); H.Set(9, 7, 4, EyeWhite);
	H.Set(9, 5, 2, SkinShade);
	if (L.bHelmet)
	{
		H.Box(0, 0, 6, 10, 10, 9, Steel);
		H.Box(10, 0, 6, 10, 10, 6, SteelShade);
		H.Box(3, 5, 10, 7, 5, 11, ClothRed); // crest
	}
	else
	{
		H.Box(0, 0, 7, 10, 10, 8, L.Hair);
		H.Box(0, 0, 1, 1, 10, 7, L.Hair);
		H.Box(0, 0, 4, 6, 0, 7, L.Hair);
		H.Box(0, 10, 4, 6, 10, 7, L.Hair);
		H.Box(9, 1, 6, 10, 9, 6, L.Hair); // fringe
		if (L.bBun) { H.Box(1, 4, 9, 3, 6, 10, L.Hair); }
		if (L.bStrawHat)
		{
			H.Box(0, 0, 8, 10, 10, 8, Sand1);   // brim
			H.Box(2, 2, 9, 8, 8, 10, Sand0);    // crown
			H.Box(2, 2, 9, 8, 8, 9, ClothRed);  // band
		}
	}
	if (L.BeardColor)
	{
		H.Box(9, 2, 0, 10, 8, 1, L.BeardColor);
		H.Box(10, 3, 0, 10, 7, 2, L.BeardColor);
	}
	AddPart(TEXT("Head"), H, FVector(5.5f, 5.5f, 0), Torso, FVector(0, 0, 7));

	// Prop held upright in the right hand.
	if (L.Prop == 1)
	{
		FCMVoxelGrid S(2, 2, 22);
		S.Box(0, 0, 0, 1, 1, 21, Wood1);
		S.Box(0, 0, 19, 1, 1, 21, Crystal);
		AddPart(TEXT("Staff"), S, FVector(1, 1, 8), ArmR, FVector(1.5f, 0, -6));
	}
	else if (L.Prop == 2)
	{
		FCMVoxelGrid S(3, 3, 28);
		S.Box(1, 1, 0, 1, 1, 24, Wood0);
		S.Box(0, 1, 24, 2, 1, 24, SteelShade);
		S.Box(1, 1, 25, 1, 1, 27, Steel);
		S.Box(1, 0, 25, 1, 2, 25, Steel);
		AddPart(TEXT("Spear"), S, FVector(1.5f, 1.5f, 10), ArmR, FVector(1.5f, 0, -6));
	}
	else if (L.Prop == 4)
	{
		// A long cane rod held out forward and up over the water, with a reel just above the hand.
		FCMVoxelGrid S(4, 2, 30);
		S.Box(0, 0, 0, 1, 1, 5, LeatherDark);
		S.Box(0, 0, 6, 1, 1, 29, Wood1);
		S.Box(0, 0, 18, 1, 1, 29, Wood0);
		S.Box(2, 0, 6, 3, 1, 8, SteelShade);   // reel
		S.Set(3, 0, 7, Steel); S.Set(3, 1, 9, Steel); // its handle
		Rod = AddPart(TEXT("Rod"), S, FVector(1, 1, 4), ArmR, FVector(1.5f, 0, -6));
		// The arm reaches forward and down; turn the rod so it points forward and up from the hand.
		Rod->SetRelativeRotation(FRotator(-117.f, 0, 0));
		// Thick enough for a steady shadow (a sliver of a rod flickered in the shadow map).
		Rod->SetRelativeScale3D(FVector(0.85f, 0.85f, 1.f));
		// The line: thin segments that sag in an arc from the rod tip to the float (placed in Tick).
		FCMVoxelGrid Ln(1, 1, 10);
		Ln.Box(0, 0, 0, 0, 0, 9, EyeWhite);
		for (int32 I = 0; I < 10; ++I)
		{
			UProceduralMeshComponent* Seg = AddPart(*FString::Printf(TEXT("LineSeg%d"), I), Ln, FVector(0.5f, 0.5f, 0), nullptr, FVector::ZeroVector);
			Seg->SetCastShadow(false);
			LineSegs.Add(Seg);
		}
		// A lantern on the dock boards beside him for fishing after dark.
		FCMVoxelGrid Lt(5, 5, 8);
		Lt.Box(0, 0, 0, 4, 4, 0, SteelShade);
		Lt.Box(1, 1, 1, 3, 3, 5, Gold);
		for (int32 Z = 1; Z <= 5; ++Z) { Lt.Set(0, 0, Z, SteelShade); Lt.Set(4, 0, Z, SteelShade); Lt.Set(0, 4, Z, SteelShade); Lt.Set(4, 4, Z, SteelShade); }
		Lt.Box(0, 0, 6, 4, 4, 6, Steel);
		Lt.Box(2, 2, 7, 2, 2, 7, SteelShade);
		DockLantern = AddPart(TEXT("DockLantern"), Lt, FVector(2.5f, 2.5f, 0), nullptr, FVector(3.f, -9.f, 0.f));
		DockLantern->SetRelativeScale3D(FVector(0.6f));
		DockLight = NewObject<UPointLightComponent>(this, TEXT("DockLight"));
		DockLight->SetupAttachment(DockLantern);
		DockLight->SetRelativeLocation(FVector(0, 0, 4.f * BodyVoxelSize));
		DockLight->SetLightColor(FLinearColor(1.f, 0.68f, 0.36f));
		DockLight->SetIntensityUnits(ELightUnits::Candelas);
		DockLight->SetIntensity(0.f);
		DockLight->SetAttenuationRadius(520.f);
		DockLight->SetCastShadows(false);
		DockLight->RegisterComponent();
		// A red-and-white bobber floating on the water at the end of the line.
		FCMVoxelGrid Bb(3, 3, 5);
		Bb.Box(0, 0, 0, 2, 2, 1, EyeWhite);
		Bb.Box(0, 0, 2, 2, 2, 3, ClothRed);
		Bb.Box(1, 1, 4, 1, 1, 4, ClothRed);
		Bb.Set(0, 0, 0, 0); Bb.Set(2, 0, 0, 0); Bb.Set(0, 2, 0, 0); Bb.Set(2, 2, 0, 0);
		Bb.Set(0, 0, 3, 0); Bb.Set(2, 0, 3, 0); Bb.Set(0, 2, 3, 0); Bb.Set(2, 2, 3, 0);
		Bobber = AddPart(TEXT("Bobber"), Bb, FVector(1.5f, 1.5f, 1.5f), nullptr, FVector(62.f, 2.f, -8.f));
		Bobber->SetRelativeScale3D(FVector(1.5f)); // big enough to read as red-and-white from the camera
		// A faint ring spreading on the water around it.
		FCMVoxelGrid Rp(7, 7, 1);
		for (int32 I = 1; I <= 5; ++I) { Rp.Set(I, 0, 0, EyeWhite); Rp.Set(I, 6, 0, EyeWhite); Rp.Set(0, I, 0, EyeWhite); Rp.Set(6, I, 0, EyeWhite); }
		Ripple = AddPart(TEXT("Ripple"), Rp, FVector(3.5f, 3.5f, 0.5f), nullptr, FVector(62.f, 2.f, -8.6f));
		Ripple->SetCastShadow(false);
	}
	else if (L.Prop == 3)
	{
		FCMVoxelGrid S(4, 3, 9);
		S.Box(1, 1, 0, 1, 1, 6, Wood1);
		S.Box(0, 0, 6, 3, 2, 8, SteelShade);
		AddPart(TEXT("Hammer"), S, FVector(1.5f, 1.5f, 1), ArmR, FVector(1.5f, 0, -6));
	}

	// v0.7: the rounded, skinned villager body, driven by the parts above.
	{
		const FString Look = (NPCRole == TEXT("Elder") || NPCRole == TEXT("Guard") || NPCRole == TEXT("Shopkeeper") ||
			NPCRole == TEXT("Smith") || NPCRole == TEXT("Fisher") || NPCRole == TEXT("Innkeeper"))
			? (NPCRole == TEXT("Fisher") && Variant == 1 ? FString(TEXT("Fisher2")) : NPCRole.ToString()) : FString::Printf(TEXT("Villager%d"), ((Variant % 12) + 12) % 12);
		const FString Path = FString::Printf(TEXT("/Game/Characters/NPC/SK_NPC_%s/SK_NPC_%s/SkeletalMeshes/SK_NPC_%s.SK_NPC_%s"),
			*Look, *Look, *Look, *Look);
		if ((SkelBody = UCMSkelBody::Create(this, BodyRoot, *Path, BodyMaterial)) != nullptr)
		{
			SkelBody->SetRelativeScale3D(FVector(BodyVoxelSize / 7.5f));
			for (UProceduralMeshComponent* P : Parts)
			{
				const FName N = P ? P->GetFName() : NAME_None;
				if (N == TEXT("Torso") || N == TEXT("Head") || N == TEXT("ArmL") || N == TEXT("ArmR") || N == TEXT("LegL") || N == TEXT("LegR"))
				{
					SkelBody->Bind(N, P);
				}
			}
			for (UProceduralMeshComponent* P : Parts)
			{
				if (P && P->GetFName() == TEXT("Head")) { SkelBody->AddSpring(TEXT("Hair"), P, 60.f, 3.f, 0.3f, 16.f); }
				if (P && P->GetFName() == TEXT("Torso")) { SkelBody->AddSpring(TEXT("Hem"), P, -30.f, 3.4f, 0.35f, 14.f); }
			}
			SkelBody->Sync();
		}
	}
}

void ACMNPC::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Phase += DeltaSeconds;

	// Night: most of the town goes home to bed. The guard keeps watch, the innkeeper stays up,
	// and one villager likes a late stroll. Shop keepers stay until closing time.
	{
		const float H = ACMDayNight::GetHour(this);
		const bool bNightOwl = NPCRole == TEXT("Guard") || NPCRole == TEXT("Innkeeper") || (NPCRole == TEXT("Fisher") && Variant == 0) || (NPCRole == TEXT("Villager") && Variant == 2);
		const bool bShopkeep = !GetShopKind().IsNone();
		const bool bAsleep = !bNightOwl && (bShopkeep ? !ACMDayNight::AreShopsOpen(this) : (H >= 21.f || H < ACMDayNight::ShopsOpen));
		if (bAsleep != IsHidden())
		{
			SetActorHiddenInGame(bAsleep);
			SetActorEnableCollision(!bAsleep);
		}
		if (bAsleep) return;
	}

	// The fishing boy sits still with his rod out; the float bobs on the swell.
	if (Rod && Torso)
	{
		ArmR->SetRelativeRotation(FRotator(62.f, 0, 0)); // a steady hand: no jitter in the rod's shadow
		ArmL->SetRelativeRotation(FRotator(48.f, 0, 0));
		Torso->SetRelativeLocation(FVector(0, 0, 6 * BodyVoxelSize + 0.2f * BodyVoxelSize * FMath::Sin(Phase * 1.1f)));
		if (Bobber && LineSegs.Num() > 0)
		{
			// The bobber rides the swell a good way out; every so often a nibble tugs it under.
			const float Cycle = FMath::Fmod(Phase, 9.f);
			const float Nibble = Cycle > 8.2f ? FMath::Abs(FMath::Sin(Phase * 22.f)) * 7.f : 0.f;
			const float Bob = 1.5f * FMath::Sin(Phase * 1.7f) - Nibble;
			const FVector At = FVector(62.f, 2.f, -4.8f) * BodyVoxelSize; // riding on top of the water, not under it
			// v0.7.1: and it rides the sea's swell.
			float Swell = 0.f;
			if (const ACMSea* Sea = ACMSea::Get(this)) { Swell = Sea->SwellAt(Bobber->GetComponentLocation()) / FMath::Max(0.1f, Bobber->GetAttachParent() ? Bobber->GetAttachParent()->GetComponentScale().Z : 1.f); }
			Bobber->SetRelativeLocation(At + FVector(0, 0, Bob + Swell));
			if (Ripple) { Ripple->SetRelativeLocation(FVector(At.X, At.Y, -8.6f * BodyVoxelSize)); }
			// The line sags in an arc from the rod tip to the top of the float.
			const FVector Tip = Rod->GetComponentTransform().TransformPosition(FVector(0, 0, 26.f * BodyVoxelSize));
			const FVector End = Bobber->GetComponentTransform().TransformPosition(FVector(0, 0, 2.5f * BodyVoxelSize));
			const float Sag = FVector::Dist(Tip, End) * 0.12f + (Nibble > 0.f ? -10.f : 0.f);
			const int32 N = LineSegs.Num();
			auto PointAt = [&](float T) { return FMath::Lerp(Tip, End, T) - FVector(0, 0, Sag * 4.f * T * (1.f - T)); };
			for (int32 I = 0; I < N; ++I)
			{
				const FVector A = PointAt((float)I / N), B = PointAt((float)(I + 1) / N);
				const FVector D = B - A;
				const float Len = D.Size();
				UProceduralMeshComponent* Seg = LineSegs[I];
				Seg->SetWorldLocationAndRotation(A, FRotationMatrix::MakeFromZ(D / FMath::Max(Len, 0.01f)).ToQuat());
				Seg->SetWorldScale3D(FVector(0.25f, 0.25f, Len / (10.f * BodyVoxelSize)));
			}
			if (Ripple)
			{
				// A ring every 2.5 s (and one at each nibble) spreading out and fading.
				const float R = Cycle > 8.2f ? FMath::Fmod(Phase * 2.f, 1.f) : FMath::Fmod(Phase, 2.5f) / 2.5f;
				Ripple->SetRelativeScale3D(FVector(0.9f + 2.2f * R, 0.9f + 2.2f * R, 0.3f));
				Ripple->SetVisibility(R < 0.75f);
			}
		}
		if (DockLantern && DockLight)
		{
			// He stays up late fishing: the lantern comes out at dusk and is lit until dawn.
			const float H = ACMDayNight::GetHour(this);
			const bool bLit = H >= 18.5f || H < 6.f;
			DockLantern->SetVisibility(bLit);
			const float Flicker = 0.9f + 0.07f * FMath::Sin(Phase * 11.f) + 0.03f * FMath::Sin(Phase * 27.f);
			DockLight->SetIntensity(bLit ? 8.f * Flicker : 0.f);
			DockLight->SetVisibility(bLit);
		}
		FaceYaw(HomeYaw, DeltaSeconds, 120.f, false); // keeps his eyes on the float
		return;
	}
	// Idle bob and a gentle arm sway.
	if (Torso)
	{
		const float Bob = (0.3f + 0.3f * FMath::Sin(Phase * 2.4f)) * BodyVoxelSize;
		Torso->SetRelativeLocation(FVector(0, 0, 6 * BodyVoxelSize + Bob));
		ArmL->SetRelativeRotation(FRotator(4.f * FMath::Sin(Phase * 2.4f), 0, 0));
		ArmR->SetRelativeRotation(FRotator(-4.f * FMath::Sin(Phase * 2.4f), 0, 0));
	}

	// Turn toward the hero when they are close, back to the resting direction otherwise.
	const APawn* Hero = UGameplayStatics::GetPlayerPawn(this, 0);
	if (Hero && FVector::Dist2D(Hero->GetActorLocation(), GetActorLocation()) < 400.f)
	{
		FaceYaw((Hero->GetActorLocation() - GetActorLocation()).Rotation().Yaw, DeltaSeconds, 360.f, false);
	}
	else
	{
		FaceYaw(HomeYaw, DeltaSeconds, 120.f, false);
	}
}

FText ACMNPC::GetSpeakerName() const
{
	if (NPCRole == TEXT("Elder")) return NSLOCTEXT("CM", "NPC_Elder", "Elder");
	if (NPCRole == TEXT("Guard")) return NSLOCTEXT("CM", "NPC_Guard", "Gate Guard");
	if (NPCRole == TEXT("Shopkeeper")) return NSLOCTEXT("CM", "NPC_Shop", "Shopkeeper");
	if (NPCRole == TEXT("Smith")) return NSLOCTEXT("CM", "NPC_Smith", "Smith");
	if (NPCRole == TEXT("Innkeeper")) return NSLOCTEXT("CM", "NPC_Inn", "Innkeeper");
	if (NPCRole == TEXT("Fisher")) return Variant == 1 ? NSLOCTEXT("CM", "NPC_Fisher2", "Fishing Girl") : NSLOCTEXT("CM", "NPC_Fisher", "Fishing Boy");
	if (NPCRole == TEXT("Stablehand")) return NSLOCTEXT("CM", "NPC_Stablehand", "Pell, Stablehand");
	if (NPCRole == TEXT("Dockmaster")) return NSLOCTEXT("CM", "NPC_Dockmaster", "Dockmaster Ondine");
	if (NPCRole == TEXT("Trader")) return NSLOCTEXT("CM", "NPC_Trader", "Corwick the Trader");
	return NSLOCTEXT("CM", "NPC_Villager", "Villager");
}

FName ACMNPC::GetShopKind() const
{
	if (NPCRole == TEXT("Shopkeeper")) return TEXT("Item");
	if (NPCRole == TEXT("Smith")) return TEXT("Weapon");
	return NAME_None;
}

TArray<FText> ACMNPC::GetLines() const
{
	if (NPCRole == TEXT("Elder"))
	{
		return {
			NSLOCTEXT("CM", "Elder1", "Ah, you're awake. The tide brought you to us, and that blade of living crystal with you."),
			NSLOCTEXT("CM", "Elder2", "Monsters have crept into Brackenfold Meadow; something old stirs by the cave in the northeast."),
			NSLOCTEXT("CM", "Elder3", "Take the east gate. If your strength fails, the crystal in the plaza will remember you."),
		};
	}
	if (NPCRole == TEXT("Guard"))
	{
		return {
			NSLOCTEXT("CM", "Guard1", "The meadow's past this gate. It used to be safe enough for picnics."),
			NSLOCTEXT("CM", "Guard2", "Now it's crawling. Keep your blade up, and don't let the little ones surround you."),
		};
	}
	if (NPCRole == TEXT("Shopkeeper"))
	{
		return { NSLOCTEXT("CM", "Shop1", "Welcome, welcome! The supply boat finally came in. Potions, fresh from the meadow herbs!") };
	}
	if (NPCRole == TEXT("Smith"))
	{
		return { NSLOCTEXT("CM", "Smith1", "Forge is hot again. That little knife won't last out there. Want a proper blade, or a shield?") };
	}
	if (NPCRole == TEXT("Innkeeper"))
	{
		return {
			// v0.8.0 (Matt): no resting here for now; inns in other towns will take guests.
			NSLOCTEXT("CM", "Inn1", "Sorry, dear, we're closed for renovations! The roof leaks and every bed is being restuffed."),
			NSLOCTEXT("CM", "Inn2", "You've a perfectly good bed at home, haven't you? Sleep there and you'll wake up good as new."),
			NSLOCTEXT("CM", "Inn3", "Out on the road, the inns in other towns will put you up for the night."),
		};
	}
	if (NPCRole == TEXT("Fisher") && Variant == 1)
	{
		return {
			NSLOCTEXT("CM", "FishG1", "My brother thinks he's the best fisher in Tidewell. I've caught twice as many as him this week!"),
			NSLOCTEXT("CM", "FishG2", "The long pier's the best spot. The deep water's right under us, and that's where the big ones swim."),
		};
	}
	if (NPCRole == TEXT("Fisher"))
	{
		return {
			NSLOCTEXT("CM", "Fish1", "Shhh! You'll scare them off. I've had three nibbles already today."),
			NSLOCTEXT("CM", "Fish2", "Grandpa says the big ones only bite after dark, so I'm staying out late. Don't tell my mom."),
		};
	}
	if (NPCRole == TEXT("Stablehand"))
	{
		return {
			NSLOCTEXT("CM", "Stable1", "Easy there, Bramble. Don't mind her, she bites strangers. And friends. And me."),
			NSLOCTEXT("CM", "Stable2", "The horses have been skittish since the monsters came into the meadow. They can smell it, I reckon."),
			NSLOCTEXT("CM", "Stable3", "If you see Clover's lost horseshoe out past the side gate, bring it back, would you?"),
		};
	}
	if (NPCRole == TEXT("Dockmaster"))
	{
		return {
			NSLOCTEXT("CM", "Dock1", "Mind the crates! That lot's bound for the inn, and that lot's bound for nowhere till the tariff's paid."),
			NSLOCTEXT("CM", "Dock2", "The big ship came in on the morning tide. First trader in weeks brave enough to round the point."),
			NSLOCTEXT("CM", "Dock3", "Every rope, every barrel, every gull on this pier, I've counted. Well. Not the gulls. They won't hold still."),
		};
	}
	if (NPCRole == TEXT("Trader"))
	{
		return {
			NSLOCTEXT("CM", "Trade1", "Corwick's Trading Company, at your service. Salt, cloth and lamp oil, all the way from over the sea."),
			NSLOCTEXT("CM", "Trade2", "Business is slow with the road to the meadow so dangerous. Clear it, and I'll stock finer things."),
		};
	}
	switch (Variant % 4)
	{
	case 0:
		return { NSLOCTEXT("CM", "Vil0", "Slimes squash down before they leap. When one flattens out, get your shield up or get out of the way!") };
	case 1:
		return { NSLOCTEXT("CM", "Vil1", "Fishing's been poor. Some days I just watch the boats."),
		         NSLOCTEXT("CM", "Vil1b", "Cut the tall grass with your sword. Sometimes there's a coin or a heart hiding in it.") };
	case 2:
		return { NSLOCTEXT("CM", "Vil2", "Tuskboars paw the dirt before they charge. Lead one into a tree or a rock and it'll sit there seeing stars.") };
	default:
		return { NSLOCTEXT("CM", "Vil3", "Hold your attack to fill the Memory crystals. The more you fill, the bigger the wave."),
		         NSLOCTEXT("CM", "Vil3b", "And if you get hurt, Q calls on Mending Light, as long as you have the MP.") };
	}
}
