// Scripted checks for v0.7.1 (dev builds): drive the real menus, dialogue and movement and log
// PASS/FAIL lines tagged "T071".
#include "Camera/CameraActor.h"
#include "Characters/CMSkelBody.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/CMHero.h"
#include "Framework/Application/SlateApplication.h"
#include "Game/CMBossCard.h"
#include "Game/CMHUD.h"
#include "Game/CMUIKit.h"
#include "Components/CapsuleComponent.h"
#include "ProceduralMeshComponent.h"
#include "Characters/CMNPC.h"
#include "Game/CMMenu.h"
#include "Game/CMItems.h"
#include "Combat/CMProjectile.h"
#include "Combat/CMPickup.h"
#include "Game/CMGameMode.h"
#include "GameFramework/GameUserSettings.h"
#include "Engine/Engine.h"
#include "Game/CMGameInstance.h"
#include "Game/CMPlayerController.h"
#include "World/CMArea.h"
#include "Characters/CMEnemyTypes.h"
#include "Characters/CMPuppy.h"
#include "World/CMChest.h"
#include "Characters/CMEnemy.h"
#include "World/CMMemoryCrystal.h"
#include "World/CMDayNight.h"
#include "Characters/CMAnimClip.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "World/CMLayout.h"
#include "World/CMLife.h"
#include "Misc/Paths.h"
#include "CrystalMemoria.h"
#include "EngineUtils.h"
#include "World/CMSlippery.h"
#include "UnrealClient.h"
#include "TimerManager.h"
#include "Containers/Ticker.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/CharacterMovementComponent.h"

#if !UE_BUILD_SHIPPING
namespace
{
	struct FT071
	{
		TArray<TFunction<bool(float)>> Steps; // each returns true when done; gets seconds in step
		int32 Step = 0; float InStep = 0.f; int32 Pass = 0, Fail = 0;
		void Check(bool bOk, const FString& What)
		{
			(bOk ? Pass : Fail)++;
			UE_LOG(LogCrystal, Log, TEXT("T071 %s: %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What);
		}
	};
}
#endif

static TAutoConsoleVariable<FString> CVarTestTag(TEXT("cm.Test.Tag"), TEXT("now"), TEXT("A word put in test screenshot names (before / after)."));

void ACMHero::CMTest071(int32 Which)
{
#if !UE_BUILD_SHIPPING
	TSharedRef<FT071> T = MakeShared<FT071>();
	// v0.8.0: the scripted checks predate the puppy's swims and the area intros; keep both out of their way.
	for (const TCHAR* V : { TEXT("cm.Pup.SwimAfter"), TEXT("cm.Cine.AreaIntro") })
	{
		if (IConsoleVariable* CV = IConsoleManager::Get().FindConsoleVariable(V)) { CV->Set(0, ECVF_SetByConsole); }
	}
	TWeakObjectPtr<ACMHero> WSelf(this);
	ACMPlayerController* PC = Cast<ACMPlayerController>(GetController());
	UCMMenu* Menu = PC ? PC->GetMenu() : nullptr;
	ACMGameMode* GM = GetWorld()->GetAuthGameMode<ACMGameMode>();
	if (!Menu || !GM || !GM->GetArea()) { UE_LOG(LogCrystal, Warning, TEXT("T071: no menu/area")); return; }
	ACMArea* Area = GM->GetArea();
	auto Key = [Menu](const FKey& K) { Menu->HandleKey(K, IE_Pressed); Menu->HandleKey(K, IE_Released); };
	auto Wait = [](float S) { return [S](float In) { return In >= S; }; };
	auto Msg = [GM]() { return GM->GetMessage().ToString(); };

	if (Which == 1)
	{
		// --- The lantern: nothing said until the sold-out row, then the offer, then the turn-in. ---
		ACMNPC* Keeper = nullptr;
		for (TActorIterator<ACMNPC> It(GetWorld()); It; ++It) { if (It->GetShopKind() == TEXT("Item")) { Keeper = *It; } }
		if (!Keeper) { UE_LOG(LogCrystal, Warning, TEXT("T071: no item shop keeper")); return; }
		TWeakObjectPtr<ACMNPC> WK(Keeper);
		const FName LanternRow(*FString::Printf(TEXT("Ware%d"), CMItems::ShopStock(TEXT("Item")).IndexOfByKey(FName(TEXT("Lantern"))))); // the shop's rows are Ware0..N
		auto StandAtKeeper = [this, WK]() -> bool
		{
			// Try spots around the keeper until he is the one you'd talk to.
			for (int32 A = 0; A < 16; ++A)
			{
				const float Ang = A * 22.5f;
				const FVector P = WK->GetActorLocation() + FRotator(0, Ang, 0).RotateVector(FVector(110.f, 0, 0));
				SetActorLocation(FVector(P.X, P.Y, GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
				BodyYaw = Ang + 180.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
				if (FindInteractTarget() == WK.Get()) return true;
			}
			return false;
		};
		TSharedRef<TArray<FString>> Pages = MakeShared<TArray<FString>>();
		auto ReadDialogue = [GM, Pages](float In) -> bool // pages until the Buy/Leave choice
		{
			if (!GM->IsDialogueOpen()) return true;
			const FString P = GM->GetDialoguePage().ToString();
			if (Pages->Num() == 0 || Pages->Last() != P) { Pages->Add(P); }
			if (GM->IsLastDialoguePage()) return GM->IsDialogueChoosing() || In > 4.f; // let the typewriter finish
			GM->AdvanceDialogue();
			return false;
		};
		T->Steps.Add([this, GM, Area](float) {
			Shards = 0; LanternStage = 0;
			SetActorLocation(Area->TileToWorld(FIntPoint(20, 20)) + FVector(0, 0, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
			return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([this, T, Msg](float) { AddShards(3); T->Check(Msg() == TEXT("Crystal Shards x3"), FString::Printf(TEXT("first shards toast has no goal: \"%s\""), *Msg())); return true; });
		T->Steps.Add([this, T, StandAtKeeper](float) { T->Check(StandAtKeeper(), TEXT("standing at the item shop counter")); CMInteract(); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add(ReadDialogue);
		T->Steps.Add([T, GM, Pages](float) {
			bool bMention = false;
			for (const FString& P : *Pages) { UE_LOG(LogCrystal, Log, TEXT("T071   greeting: %s"), *P); bMention |= P.Contains(TEXT("hard")) && false; bMention |= P.Contains(TEXT("Shard")) || P.Contains(TEXT("lantern")) || P.Contains(TEXT("Lantern")); }
			T->Check(Pages->Num() > 0 && !bMention, TEXT("greeting says nothing about the lantern or shards"));
			GM->ChooseDialogue(0); // Buy
			return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([T, Menu, Key, LanternRow](float In) -> bool {
			if (Menu->DevGetFocus() == LanternRow) { T->Check(true, TEXT("reached the Lantern row with the d-pad")); return true; }
			if (In > 6.f) { T->Check(false, FString::Printf(TEXT("reach Lantern row (focus %s)"), *Menu->DevGetFocus().ToString())); return true; }
			static float Last = -1.f; if (In < Last) Last = -1.f;
			if (In - Last > 0.25f) { Last = In; UE_LOG(LogCrystal, Log, TEXT("T071   shop focus %s"), *Menu->DevGetFocus().ToString()); Key(EKeys::Gamepad_DPad_Down); }
			return false; });
		T->Steps.Add([this, T](float) { T->Check(LanternStage == 0, TEXT("just looking at the row starts nothing")); return true; });
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_FaceButton_Bottom); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, Menu](float) {
			const FString N = Menu->DevGetShopNote();
			T->Check(LanternStage == 1, FString::Printf(TEXT("sold-out row starts the offer (stage %d)"), LanternStage));
			T->Check(N.Contains(TEXT("Sold out")) && N.Contains(TEXT("(3 / 15)")), FString::Printf(TEXT("offer counts shards gathered before: %s"), *N));
			return true; });
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_FaceButton_Right); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([this, T, Menu, Msg](float) {
			T->Check(!Menu->IsOpen(), TEXT("B closes the shop"));
			AddShards(12);
			T->Check(Msg() == TEXT("Crystal Shards 15 / 15"), FString::Printf(TEXT("toast shows the goal after the offer: \"%s\""), *Msg()));
			return true; });
		T->Steps.Add([this, T, StandAtKeeper, Pages](float) { Pages->Reset(); StandAtKeeper(); CMInteract(); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add(ReadDialogue);
		T->Steps.Add([this, T, GM, Pages](float) {
			bool bGive = false;
			for (const FString& P : *Pages) { UE_LOG(LogCrystal, Log, TEXT("T071   turn-in: %s"), *P); bGive |= P.Contains(TEXT("Fifteen Crystal Shards")); }
			T->Check(bGive && LanternStage == 2 && HasLantern() && Shards == 0 && LanternPivot != nullptr, FString::Printf(TEXT("talking with 15 shards gives the hip lantern (stage %d, shards %d, on hip %d)"), LanternStage, Shards, LanternPivot != nullptr));
			GM->ChooseDialogue(1); // Leave
			return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, PC](float) {
			// Save to file 3 (the test backs the real saves up and puts them back) and read it back.
			PC->CMSaveFile(3);
			const UCMSaveGame* S = Cast<UCMSaveGame>(UGameplayStatics::LoadGameFromSlot(UCMGameInstance::SlotName(2), 0));
			T->Check(S && S->Hero.LanternStage == 2, FString::Printf(TEXT("save keeps the lantern (stage %d)"), S ? S->Hero.LanternStage : -1));
			return true; });
		// The other way round: 15 shards already in the pack when you first find it sold out.
		T->Steps.Add([this, T, Menu](float) { LanternStage = 0; Shards = 15; Menu->OpenShop(TEXT("Item"), FText::FromString(TEXT("Item Shop"))); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([Menu, LanternRow](float) { Menu->DevFocus = LanternRow; return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Key](float) { Key(EKeys::Enter); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, Menu, Key](float) {
			T->Check(HasLantern() && Shards == 0, FString::Printf(TEXT("15 shards at the sold-out row: lantern made on the spot (%s)"), *Menu->DevGetShopNote()));
			Key(EKeys::Escape);
			return true; });
	}
	else if (Which == 2)
	{
		// --- v0.8 bag tabs, rows of ten full-size boxes: d-pad and arrow keys, wrapping, binding a
		// tool on the Equipment tab and an item on the Items tab from the tenth box. ---
		auto FocusIs = [T, Menu](const TCHAR* Id, const FString& What) { T->Check(Menu->DevGetFocus() == FName(Id), FString::Printf(TEXT("%s (focus %s)"), *What, *Menu->DevGetFocus().ToString())); };
		T->Steps.Add([this, Menu](float) { Potions = FMath::Max(Potions, 1); Herbs = FMath::Max(Herbs, 1); Shards = FMath::Max(Shards, 1); Menu->DevBagFill = 1; Menu->OpenPause(0); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([Menu](float) { Menu->DevFocus = TEXT("Bag3_0"); return true; });
		T->Steps.Add(Wait(0.3f));
		TSharedRef<int32> N = MakeShared<int32>(0);
		T->Steps.Add([Key, N](float In) -> bool { if (In < 0.15f * (*N + 1)) return false; Key(EKeys::Gamepad_DPad_Right); return ++*N >= 9; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([FocusIs, Key](float) { FocusIs(TEXT("Bag3_9"), TEXT("d-pad right x9 reaches the 10th tool box")); Key(EKeys::Gamepad_DPad_Right); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([FocusIs, Key](float) { FocusIs(TEXT("Bag3_0"), TEXT("right past the end wraps to the 1st box")); Key(EKeys::Up); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([T, Menu, Key](float) {
			// Up crosses the TOOLS line to the nearest gear row that has boxes (shields, or armor
			// when no shield is owned).
			const FString F = Menu->DevGetFocus().ToString();
			T->Check(F.StartsWith(TEXT("Bag2_")) || F.StartsWith(TEXT("Bag1_")), FString::Printf(TEXT("up arrow goes over the TOOLS line to the gear rows (focus %s)"), *F));
			Key(EKeys::Gamepad_DPad_Down); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([FocusIs, Menu](float) { FocusIs(TEXT("Bag3_0"), TEXT("d-pad down comes back to the tools")); Menu->DevFocus = TEXT("Bag0_0"); return true; });
		// v0.8.0: up from the swords reaches the accessory strip (Memoria, Charm, Ring, Ring).
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_DPad_Up); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([T, Menu](float) {
			const FString F = Menu->DevGetFocus().ToString();
			T->Check(F.StartsWith(TEXT("Acc")), FString::Printf(TEXT("d-pad up from the swords reaches the accessory slots (focus %s)"), *F));
			Menu->DevFocus = TEXT("Bag3_9"); return true; });
		T->Steps.Add(Wait(0.3f));
		TSharedRef<FName> Before = MakeShared<FName>();
		T->Steps.Add([this, Key, Before](float) { *Before = GetBinding(BindY); ClearBinding(BindY); Key(EKeys::Gamepad_FaceButton_Top); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([this, T, Key](float) {
			const FName B = GetBinding(BindY);
			T->Check(B == TEXT("Bow") || B == TEXT("Fire") || B == TEXT("Boots"), FString::Printf(TEXT("Y binds the tool in the 10th box (%s)"), *B.ToString()));
			Key(EKeys::Gamepad_RightShoulder); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([T, Menu](float) {
			T->Check(Menu->DevGetTab() == 1, FString::Printf(TEXT("RB opens the Items tab (tab %d)"), Menu->DevGetTab()));
			Menu->DevFocus = TEXT("Bag4_9"); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, FocusIs, Key](float) { FocusIs(TEXT("Bag4_9"), TEXT("on the 10th item box")); ClearBinding(BindDUp); Key(EKeys::One); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([this, T, Key, Before, Menu](float) {
			const FName B = GetBinding(BindDUp);
			T->Check(!B.IsNone(), FString::Printf(TEXT("key 1 binds the item in the 10th box (%s)"), *B.ToString()));
			Menu->DevFocus = TEXT("Bag5_0"); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, T, Key, Before, Menu](float) {
			T->Check(Menu->DevGetFocus() == FName(TEXT("Bag5_0")), FString::Printf(TEXT("a key item box is on the Items tab (focus %s)"), *Menu->DevGetFocus().ToString()));
			if (!Before->IsNone()) { BindAbility(*Before, BindY); }
			Menu->DevBagFill = 0; Key(EKeys::Escape); return true; });
	}
	else if (Which == 3)
	{
		// --- Walk the v0.8.0 harbor: the main road onto the cargo deck, down the pier's stem to the
		// L-shaped arm, out to its end and back, then the deck's far end and back to the road. ---
		struct FLeg { FVector2D To; const TCHAR* Name; };
		const TArray<FLeg> Legs = {
			{ {40.5f, 75.5f}, TEXT("start on the harbor road") },
			{ {40.5f, 80.5f}, TEXT("onto the cargo deck") },
			{ {33.5f, 81.5f}, TEXT("west along the deck") },
			{ {33.5f, 86.5f}, TEXT("down the pier's stem") },
			{ {33.5f, 90.5f}, TEXT("onto the L-shaped arm") },
			{ {48.5f, 90.5f}, TEXT("east to the arm's end") },
			{ {33.5f, 90.5f}, TEXT("back along the arm") },
			{ {33.5f, 84.5f}, TEXT("back up the stem") },
			{ {33.5f, 81.5f}, TEXT("back onto the deck") },
			{ {49.5f, 80.5f}, TEXT("east to the deck's far end") },
			{ {33.5f, 81.5f}, TEXT("back west along the deck, round the barrels") },
			{ {40.5f, 80.5f}, TEXT("back to the middle of the deck") },
			{ {40.5f, 75.5f}, TEXT("back to the road") } };
		TSharedRef<float> Z0 = MakeShared<float>(0.f);
		TSharedRef<FVector> LastP = MakeShared<FVector>(); TSharedRef<float> LastT = MakeShared<float>(0.f);
		for (int32 I = 0; I < Legs.Num(); ++I)
		{
			const FLeg L = Legs[I];
			const FVector Goal = Area->TileToWorld(FIntPoint(0, 0)) + FVector(L.To.X * 100.f - 50.f, L.To.Y * 100.f - 50.f, 0.f);
			if (I == 0)
			{
				T->Steps.Add([this, Goal](float) { SetActorLocation(Goal + FVector(0, 0, 120.f), false, nullptr, ETeleportType::TeleportPhysics); return true; });
				T->Steps.Add(Wait(1.0f));
				T->Steps.Add([this, Z0](float) { *Z0 = GetActorLocation().Z; UE_LOG(LogCrystal, Log, TEXT("T071   beach z %.0f"), *Z0); return true; });
				continue;
			}
			T->Steps.Add([this, T, Goal, L, Z0, LastP, LastT, Area](float In) -> bool
			{
				const FVector P = GetActorLocation();
				const FVector2D D(Goal.X - P.X, Goal.Y - P.Y);
				if (In == 0.f || In < *LastT) { *LastP = P; *LastT = In; }
				if (D.Size() < 30.f)
				{
					InputRight = 0.f; InputUp = 0.f;
					T->Check(true, FString::Printf(TEXT("%s (%.1fs, z %+.0f)"), L.Name, In, P.Z - *Z0));
					return true;
				}
				if (In - *LastT > 1.5f)
				{
					// Must have moved at least 40 cm in the last 1.5 s.
					if (FVector::Dist2D(P, *LastP) < 40.f || In > 20.f)
					{
						InputRight = 0.f; InputUp = 0.f;
						T->Check(false, FString::Printf(TEXT("%s: stuck at tile %.2f %.2f z %+.0f"), L.Name, (P.X - Area->TileToWorld(FIntPoint(0, 0)).X) / 100.f + 0.5f, (P.Y - Area->TileToWorld(FIntPoint(0, 0)).Y) / 100.f + 0.5f, P.Z - *Z0));
						SetActorLocation(Goal + FVector(0, 0, 120.f), false, nullptr, ETeleportType::TeleportPhysics); // carry on from the goal
						return true;
					}
					*LastP = P; *LastT = In;
				}
				const FVector W = FRotator(0, -(CameraYaw + 90.f), 0).RotateVector(FVector(D.GetSafeNormal() * FMath::Clamp(D.Size() / 60.f, 0.35f, 1.f), 0.f));
				InputRight = W.X; InputUp = -W.Y;
				return false;
			});
			T->Steps.Add(Wait(0.2f));
		}
		T->Steps.Add([this, T, Area](float) {
			// On the deck the hero stood higher: record the deck height check from the leg logs.
			return true; });
	}

	else if (Which == 4)
	{
		// --- v0.8.0 arrows: buy a bundle in the item shop, shoot one, see it stick, pick it up. ---
		ACMNPC* Keeper = nullptr;
		for (TActorIterator<ACMNPC> It(GetWorld()); It; ++It) { if (It->GetShopKind() == TEXT("Item")) { Keeper = *It; } }
		if (!Keeper) { UE_LOG(LogCrystal, Warning, TEXT("T071: no item shop keeper")); return; }
		TWeakObjectPtr<ACMNPC> WK(Keeper);
		const FName ArrowRow(*FString::Printf(TEXT("Ware%d"), CMItems::ShopStock(TEXT("Item")).IndexOfByKey(FName(TEXT("Arrows")))));
		TSharedRef<int32> Gold0 = MakeShared<int32>(0);
		TSharedRef<TWeakObjectPtr<AActor>> Shot = MakeShared<TWeakObjectPtr<AActor>>();
		TSharedRef<FVector> ShotAt = MakeShared<FVector>();
		T->Steps.Add([this, WK, Gold0](float) {
			Arrows = 5; AddGold(100); *Gold0 = Gold;
			for (int32 A = 0; A < 16; ++A)
			{
				const float Ang = A * 22.5f;
				const FVector P = WK->GetActorLocation() + FRotator(0, Ang, 0).RotateVector(FVector(110.f, 0, 0));
				SetActorLocation(FVector(P.X, P.Y, GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
				BodyYaw = Ang + 180.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
				if (FindInteractTarget() == WK.Get()) break;
			}
			CMInteract(); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([GM](float In) -> bool {
			if (!GM->IsDialogueOpen()) return true;
			if (GM->IsLastDialoguePage()) { if (GM->IsDialogueChoosing() || In > 4.f) { GM->ChooseDialogue(0); return true; } return false; }
			GM->AdvanceDialogue(); return false; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([T, Menu, ArrowRow](float) { T->Check(Menu->IsOpen(), TEXT("the item shop opens")); Menu->DevFocus = ArrowRow; return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_FaceButton_Bottom); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, Menu, Gold0](float) {
			T->Check(Arrows == 5 + CMItems::ArrowBundle, FString::Printf(TEXT("bought 10 arrows (now %d): %s"), Arrows, *Menu->DevGetShopNote()));
			T->Check(Gold == *Gold0 - CMItems::ArrowBundlePrice, FString::Printf(TEXT("paid %d gold"), *Gold0 - Gold));
			Arrows = MaxArrows - 2; return true; });
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_FaceButton_Bottom); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, Menu](float) {
			T->Check(Arrows == MaxArrows, FString::Printf(TEXT("a bundle tops the quiver up to %d (now %d)"), MaxArrows, Arrows));
			return true; });
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_FaceButton_Bottom); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, Menu, Key](float) {
			T->Check(Menu->DevGetShopNote().Contains(TEXT("quiver is full")), FString::Printf(TEXT("a full quiver can't buy more: %s"), *Menu->DevGetShopNote()));
			Key(EKeys::Gamepad_FaceButton_Right); return true; });
		T->Steps.Add(Wait(0.8f));
		T->Steps.Add([this, T, Menu](float) {
			T->Check(!Menu->IsOpen(), TEXT("B closes the shop"));
			// From the plaza, north at the house front a few tiles away.
			Arrows = 10; CMGoto(40, 57); CMUse(TEXT("Bow"), -90.f); return true; });
		T->Steps.Add([this, T, Shot](float In) -> bool {
			for (TActorIterator<ACMProjectile> It(GetWorld()); It; ++It) { *Shot = *It; }
			if (Shot->IsValid()) { T->Check(Arrows == 9, FString::Printf(TEXT("firing spends an arrow (now %d)"), Arrows)); return true; }
			if (In > 3.f) { T->Check(false, TEXT("an arrow was fired")); return true; }
			return false; });
		T->Steps.Add([T, Shot, ShotAt](float In) -> bool {
			if (!Shot->IsValid()) { T->Check(false, TEXT("the arrow stuck where it landed (it vanished)")); return true; }
			const FVector P = (*Shot)->GetActorLocation();
			if (In > 1.5f && P.Equals(*ShotAt, 1.f)) { T->Check(true, TEXT("the arrow stuck where it landed")); return true; }
			*ShotAt = P;
			if (In > 8.f) { T->Check(false, TEXT("the arrow stopped moving")); return true; }
			return false; });
		T->Steps.Add(Wait(1.f));
		T->Steps.Add([this, ShotAt](float) { SetActorLocation(*ShotAt + FVector(0, 0, 60.f), false, nullptr, ETeleportType::TeleportPhysics); return true; });
		T->Steps.Add([this, T, Shot](float In) -> bool {
			if (!Shot->IsValid() && Arrows == 10) { T->Check(true, TEXT("walking to it picks it up (back to 10)")); return true; }
			if (In > 3.f) { T->Check(false, FString::Printf(TEXT("pick up the arrow (arrows %d, still there %d)"), Arrows, Shot->IsValid() ? 1 : 0)); return true; }
			return false; });
	}

	else if (Which == 5)
	{
		// --- Town: buy in the weapon shop, save at the Memory Crystal, die and come back. ---
		ACMNPC* Smith = nullptr;
		for (TActorIterator<ACMNPC> It(GetWorld()); It; ++It) { if (It->GetShopKind() == TEXT("Weapon")) { Smith = *It; } }
		ACMMemoryCrystal* Crystal = nullptr;
		for (TActorIterator<ACMMemoryCrystal> It(GetWorld()); It; ++It) { Crystal = *It; }
		if (!Smith || !Crystal) { UE_LOG(LogCrystal, Warning, TEXT("T071: no smith or crystal")); return; }
		TWeakObjectPtr<AActor> WS(Smith), WC(Crystal);
		auto StandAt = [this](TWeakObjectPtr<AActor> Who, float R) -> bool
		{
			for (int32 A = 0; A < 32; ++A)
			{
				const float Ang = A * 11.25f;
				const FVector P = Who->GetActorLocation() + FRotator(0, Ang, 0).RotateVector(FVector(R, 0, 0));
				SetActorLocation(FVector(P.X, P.Y, Who->GetActorLocation().Z + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
				BodyYaw = Ang + 180.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
				if (FindInteractTarget() == Who.Get()) return true;
			}
			return false;
		};
		auto Dialogue = [GM](float In) -> bool {
			if (!GM->IsDialogueOpen()) return true;
			if (GM->IsLastDialoguePage()) { if (GM->IsDialogueChoosing() || In > 4.f) { GM->ChooseDialogue(0); return true; } return false; }
			GM->AdvanceDialogue(); return false; };
		const FName SwordRow(*FString::Printf(TEXT("Ware%d"), CMItems::ShopStock(TEXT("Weapon")).IndexOfByKey(FName(TEXT("ShortSword")))));
		TSharedRef<int32> Gold0 = MakeShared<int32>(0);
		T->Steps.Add([this, T, WS, StandAt, Gold0](float) {
			AddGold(500); *Gold0 = Gold;
			T->Check(StandAt(WS, 110.f) || StandAt(WS, 160.f), TEXT("standing at the weapon shop counter"));
			CMInteract(); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add(Dialogue);
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([T, Menu, SwordRow](float) { T->Check(Menu->IsOpen(), TEXT("the weapon shop opens")); Menu->DevFocus = SwordRow; return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_FaceButton_Bottom); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, Menu, Key, Gold0](float) {
			const FCMItemDef* D = CMItems::Find(TEXT("ShortSword"));
			T->Check(HasItem(TEXT("ShortSword")), FString::Printf(TEXT("bought the Short Sword: %s"), *Menu->DevGetShopNote()));
			T->Check(D && Gold == *Gold0 - D->Price, FString::Printf(TEXT("paid its price (%d)"), *Gold0 - Gold));
			Key(EKeys::Gamepad_FaceButton_Bottom); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([T, Menu, Key](float) {
			T->Check(Menu->DevGetShopNote().Contains(TEXT("already")), FString::Printf(TEXT("can't buy it twice: %s"), *Menu->DevGetShopNote()));
			Key(EKeys::Gamepad_FaceButton_Right); return true; });
		T->Steps.Add(Wait(0.8f));
		// The Memory Crystal: restore, offer to save, the save picker, File 2.
		T->Steps.Add([this, T, WC, StandAt](float) {
			Health = FMath::Max(1.f, Health * 0.5f);
			T->Check(StandAt(WC, 140.f) || StandAt(WC, 200.f), TEXT("standing at the Memory Crystal"));
			CMInteract(); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add(Dialogue);
		T->Steps.Add(Wait(0.8f));
		T->Steps.Add([this, T, Menu](float) {
			T->Check(Health >= MaxHealth - 0.5f, FString::Printf(TEXT("the crystal restores HP (%.0f / %.0f)"), Health, MaxHealth));
			T->Check(Menu->IsOpen(), TEXT("the save picker opens"));
			Menu->DevFocus = TEXT("Slot1"); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_FaceButton_Bottom); return true; });
		T->Steps.Add(Wait(0.4f));
		// File 2 already used (an earlier run saved there): the overwrite question starts on No, so pick Yes.
		T->Steps.Add([Menu, Key](float) { if (Menu->IsOpen()) { Key(EKeys::Gamepad_DPad_Left); } return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([Menu, Key](float) { if (Menu->IsOpen()) { Key(EKeys::Gamepad_FaceButton_Bottom); } return true; }); // yes to overwrite
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([this, T, Menu, Msg, WC](float) {
			T->Check(!Menu->IsOpen() && Msg().Contains(TEXT("File 2")), FString::Printf(TEXT("saved to File 2: \"%s\""), *Msg()));
			UE_LOG(LogCrystal, Log, TEXT("T071   crystal at %s"), *WC->GetActorLocation().ToString());
			return true; });
		// Death and coming back.
		T->Steps.Add([this](float) { CMDie(); return true; });
		T->Steps.Add([this, T](float In) -> bool {
			if (In < 0.5f) return false;
			if (!IsDead() && In > 1.f) { T->Check(true, FString::Printf(TEXT("back on his feet after %.1f s, HP %.0f"), In, Health)); return true; }
			if (In > 20.f) { T->Check(false, TEXT("comes back after dying")); return true; }
			return false; });
	}
	else if (Which == 6)
	{
		// --- Meadow: auto lock-on for arrows and fire, the option saved, and a fight. ---
		TSharedRef<TWeakObjectPtr<AActor>> Foe = MakeShared<TWeakObjectPtr<AActor>>();
		TSharedRef<int32> XP0 = MakeShared<int32>(0);
		auto SpawnFoe = [this, Foe]()
		{
			for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It) { if (FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 3000.f) { It->Destroy(); } }
			CMSpawn(TEXT("Slime"), 500.f);
			float Best = 1e9f; ACMEnemy* B = nullptr;
			for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It) { const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation()); if (!It->IsDead() && D < Best) { Best = D; B = *It; } }
			if (B)
			{
				// Put it 40 degrees off to the left of where he faces, 6 m away.
				const FVector P = GetActorLocation() + FRotator(0, BodyYaw - 40.f, 0).RotateVector(FVector(600.f, 0, 0));
				B->SetActorLocation(FVector(P.X, P.Y, B->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
			}
			*Foe = B;
		};
		auto LastProjectileYaw = [this](ECMProjectileKind) -> float
		{
			ACMProjectile* Newest = nullptr; float BestAge = 1e9f;
			for (TActorIterator<ACMProjectile> It(GetWorld()); It; ++It) { if (It->GetGameTimeSinceCreation() < BestAge) { BestAge = It->GetGameTimeSinceCreation(); Newest = *It; } }
			return Newest && BestAge < 0.6f ? Newest->GetActorRotation().Yaw : 9999.f;
		};
		// v0.7.8: three modes. Mode 2 (Hold) locks on only while L1 / Left Alt is held.
		struct FShot { int32 Mode; bool bHeld; bool bLock; FName Ability; const TCHAR* Name; };
		const TArray<FShot> Shots = { { 1, false, true, TEXT("Bow"), TEXT("arrow, lock-on Auto") }, { 0, false, false, TEXT("Bow"), TEXT("arrow, lock-on Off") },
			{ 1, false, true, TEXT("Fire"), TEXT("fire, lock-on Auto") }, { 0, false, false, TEXT("Fire"), TEXT("fire, lock-on Off") },
			{ 2, true, true, TEXT("Bow"), TEXT("arrow, lock-on Hold, L1 held") }, { 2, false, false, TEXT("Bow"), TEXT("arrow, lock-on Hold, not held") },
			{ 2, true, true, TEXT("Fire"), TEXT("fire, lock-on Hold, L1 held") }, { 2, false, false, TEXT("Fire"), TEXT("fire, lock-on Hold, not held") } };
		T->Steps.Add([this](float) { CMGoto(8, 40); Arrows = MaxArrows; return true; });
		T->Steps.Add(Wait(1.0f));
		for (const FShot& Sh : Shots)
		{
			TSharedRef<float> FaceYaw = MakeShared<float>(0.f);
			T->Steps.Add([this, Sh, SpawnFoe, FaceYaw](float) {
				for (TActorIterator<ACMProjectile> It(GetWorld()); It; ++It) { It->Destroy(); }
				BodyYaw = 0.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); *FaceYaw = BodyYaw;
				SpawnFoe(); CMLockOn(Sh.Mode); bLockHeld = Sh.bHeld; MP = MaxMP; Arrows = MaxArrows;
				CMUse(Sh.Ability, 0.f); return true; });
			T->Steps.Add([this, T, Sh, Foe, FaceYaw, LastProjectileYaw](float In) -> bool {
				const float Y = LastProjectileYaw(ECMProjectileKind::Arrow);
				if (Y > 9000.f) { if (In > 3.f) { T->Check(false, FString::Printf(TEXT("%s: a shot was fired"), Sh.Name)); return true; } return false; }
				const float ToFoe = Foe->IsValid() ? ((*Foe)->GetActorLocation() - GetActorLocation()).Rotation().Yaw : 9999.f;
				const float DFoe = FMath::Abs(FMath::FindDeltaAngleDegrees(Y, ToFoe)), DFace = FMath::Abs(FMath::FindDeltaAngleDegrees(Y, *FaceYaw));
				if (Sh.bLock) { T->Check(DFoe < 8.f, FString::Printf(TEXT("%s: flies at the slime 40 deg off (shot yaw %.1f, slime %.1f)"), Sh.Name, Y, ToFoe)); }
				else { T->Check(DFace < 3.f && DFoe > 25.f, FString::Printf(TEXT("%s: flies straight ahead (shot yaw %.1f, facing %.1f)"), Sh.Name, Y, *FaceYaw)); }
				return true; });
			T->Steps.Add(Wait(0.8f));
			T->Steps.Add([this, T, Sh](float) {
				if (Sh.Mode == 2) { T->Check((GetLockTarget() != nullptr) == Sh.bHeld, FString::Printf(TEXT("%s: the target marker %s"), Sh.Name, Sh.bHeld ? TEXT("shows while held") : TEXT("is hidden"))); }
				bLockHeld = false; return true; });
		}
		T->Steps.Add([this, T](float) {
			UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
			for (int32 M : { 0, 2, 1 })
			{
				CMLockOn(M); GI->SaveSettings(); GI->LockOnMode = (M + 1) % 3; GI->LoadSettings();
				T->Check(GI->LockOnMode == M, FString::Printf(TEXT("lock-on mode %d is saved in the settings (read back %d)"), M, GI->LockOnMode));
			}
			// An older save has only the on/off switch: on becomes Auto, off becomes Off.
			for (const bool bOld : { false, true })
			{
				UCMSettingsSave* Old = Cast<UCMSettingsSave>(UGameplayStatics::CreateSaveGameObject(UCMSettingsSave::StaticClass()));
				Old->bProjectileLockOn = bOld; Old->LockOnMode = -1;
				UGameplayStatics::SaveGameToSlot(Old, TEXT("CMSettings"), 0); GI->LoadSettings();
				T->Check(GI->LockOnMode == (bOld ? 1 : 0), FString::Printf(TEXT("an older save with lock-on %s reads as %s"), bOld ? TEXT("on") : TEXT("off"), bOld ? TEXT("Auto") : TEXT("Off")));
			}
			CMLockOn(1); GI->SaveSettings();
			return true; });
		T->Steps.Add([this, XP0, SpawnFoe](float) { SpawnFoe(); *XP0 = TotalXP; return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this](float) { CMKillNear(1500.f, 9999.f); return true; });
		T->Steps.Add(Wait(1.5f));
		T->Steps.Add([this, T, XP0, Foe](float) {
			T->Check(!Foe->IsValid() || CastChecked<ACMEnemy>(Foe->Get())->IsDead(), TEXT("the slime is beaten"));
			T->Check(TotalXP > *XP0, FString::Printf(TEXT("beating it gives XP (%d -> %d)"), *XP0, TotalXP));
			return true; });
	}

	else if (Which == 7)
	{
		// --- Meadow: wake the Snapper, the puppy keeps back, win, open the boss chest. ---
		TSharedRef<TWeakObjectPtr<ACMEnemy>> Boss = MakeShared<TWeakObjectPtr<ACMEnemy>>();
		TSharedRef<float> PupMin = MakeShared<float>(1e9f);
		T->Steps.Add([this, T, Boss](float) {
			for (TActorIterator<ACMCrystalSnapper> It(GetWorld()); It; ++It) { *Boss = *It; }
			T->Check(Boss->IsValid(), TEXT("the Snapper is asleep in its clearing"));
			Health = MaxHealth = FMath::Max(MaxHealth, 400.f); // survive the fight while the test watches
			CMGoto(128, 25); return true; });
		T->Steps.Add(Wait(1.f));
		T->Steps.Add([this, Boss](float In) -> bool {
			// Walk toward it until the wake-up scene takes over.
			if (!Boss->IsValid()) return true;
			const FVector D = (*Boss)->GetActorLocation() - GetActorLocation();
			InputRight = 0.f; InputUp = D.Size2D() > 700.f ? 1.f : 0.f;
			return D.Size2D() <= 700.f || In > 8.f; });
		T->Steps.Add([this, T, Boss, PupMin](float In) -> bool {
			// The scene and the first part of the fight: keep track of how close the puppy gets.
			InputUp = 0.f;
			if (ACMPuppy* Pup = ACMPuppy::Get(GetWorld()); Pup && Boss->IsValid())
			{
				*PupMin = FMath::Min(*PupMin, FVector::Dist2D(Pup->GetActorLocation(), (*Boss)->GetActorLocation()));
			}
			Health = MaxHealth;
			return In > 22.f; });
		T->Steps.Add([this, T, PupMin](float) {
			T->Check(*PupMin > 600.f, FString::Printf(TEXT("the puppy keeps out of the fight, at least 6 m off (closest %.0f cm from the Snapper)"), *PupMin));
			CMKillNear(4000.f, 99999.f); return true; });
		T->Steps.Add([this, T, Boss](float In) -> bool {
			if (Boss->IsValid() && !(*Boss)->IsDead()) { if (In > 0.5f && FMath::Fmod(In, 1.f) < 0.06f) { CMKillNear(4000.f, 99999.f); } if (In > 10.f) { T->Check(false, TEXT("beat the Snapper")); return true; } return false; }
			T->Check(true, TEXT("beat the Snapper")); return true; });
		T->Steps.Add([this, T](float In) -> bool {
			ACMChest* C = nullptr;
			for (TActorIterator<ACMChest> It(GetWorld()); It; ++It) { if (It->bBossChest) { C = *It; } }
			if (!C) { if (In > 15.f) { T->Check(false, TEXT("the boss chest appears")); return true; } return false; }
			T->Check(true, FString::Printf(TEXT("the boss chest appears after %.1f s"), In));
			for (int32 A = 0; A < 32; ++A)
			{
				const FVector P = C->GetActorLocation() + FRotator(0, A * 11.25f, 0).RotateVector(FVector(120.f, 0, 0));
				SetActorLocation(FVector(P.X, P.Y, C->GetActorLocation().Z + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
				BodyYaw = A * 11.25f + 180.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
				if (FindInteractTarget() == C) break;
			}
			CMInteract(); return true; });
		T->Steps.Add([this, T](float In) -> bool {
			ACMGameMode* G = GetWorld()->GetAuthGameMode<ACMGameMode>();
			if (G && G->IsDialogueOpen()) { G->AdvanceDialogue(); }
			if (In < 3.f || (!HasBoots() && In < 12.f)) return false; // a chest clip opens the lid on its own beat
			ACMChest* C = nullptr;
			for (TActorIterator<ACMChest> It(GetWorld()); It; ++It) { if (It->bBossChest) { C = *It; } }
			T->Check(C && C->IsOpened(), TEXT("the boss chest opens"));
			T->Check(HasBoots(), TEXT("it holds the boots"));
			return true; });
	}

	else if (Which == 8 || Which == 9)
	{
		// 8: the stand-in clips (Saved/TestClips); 9: the Studio's real clips (the exchange folder).
		// --- v0.8.0 clip triggers and the face: each moment behaves as before without its clip, and
		// plays the clip when there is one (stand-in clips from Tools/anim/make_trigger_test_clips.py
		// in Saved/TestClips; cm.Anim.ExchangeDir is pointed there and put back at the end). ---
		IConsoleVariable* Ex = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Anim.ExchangeDir"));
		if (!Ex) { UE_LOG(LogCrystal, Warning, TEXT("T071: no cm.Anim.ExchangeDir")); return; }
		const FString OldEx = Ex->GetString();
		const FString Full = Which == 9 ? OldEx : FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("TestClips"));
		auto Dur = [this](const TCHAR* C) { const CMAnim::FClip* K = CMAnim::FLibrary::Get().Find(TEXT("Hero"), C); return K ? K->Duration : 1.f; };
		// The face parts shown now, against the rest face (EyeL, EyeR, BrowL, BrowR, MouthNeutral).
		TSharedRef<FString> FaceDiff = MakeShared<FString>();
		auto FaceChanged = [this, FaceDiff]()
		{
			static const TSet<FName> Rest = { TEXT("EyeL"), TEXT("EyeR"), TEXT("BrowL"), TEXT("BrowR"), TEXT("MouthNeutral") };
			FaceDiff->Reset();
			for (const FName& N : FaceNames) { if (IsFacePartShown(N) != Rest.Contains(N)) { *FaceDiff += (IsFacePartShown(N) ? TEXT("+") : TEXT("-")) + N.ToString() + TEXT(" "); } }
			return !FaceDiff->IsEmpty();
		};
		const FString Empty = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("TestClipsEmpty"));
		IFileManager::Get().MakeDirectory(*Empty, true);
		// The empty folder means "no clips": the clips packed into Content/Anim (v0.7.7) are hidden then too,
		// all but the hero's and the puppy's base moves the game had before the trigger hooks.
		auto UseDir = [Ex, Empty](const FString& D)
		{
			Ex->Set(*D, ECVF_SetByConsole);
			CMAnim::FLibrary& Lib = CMAnim::FLibrary::Get();
			Lib.Poll(true);
			Lib.HiddenBuiltIn.Reset();
			if (D == Empty)
			{
				static const TSet<FString> Base = { TEXT("Hero/Idle"), TEXT("Hero/Walk"), TEXT("Hero/Run"), TEXT("Hero/ChargeUp"), TEXT("Hero/ChargeHold"),
					TEXT("Puppy/Bark"), TEXT("Puppy/GetUp"), TEXT("Puppy/Idle"), TEXT("Puppy/LieDown"), TEXT("Puppy/Run"), TEXT("Puppy/Scratch"),
					TEXT("Puppy/Sit"), TEXT("Puppy/Sleep"), TEXT("Puppy/Walk") };
				for (const FString& K : Lib.Keys()) { if (!Base.Contains(K)) { Lib.HiddenBuiltIn.Add(K); } }
			}
			++Lib.Generation;
		};
		auto Shown = [this](const TCHAR* P) { return IsFacePartShown(FName(P)); };
		auto Pup = [this]() { return ACMPuppy::Get(GetWorld()); };
		TSharedRef<bool> bSaw = MakeShared<bool>(false);
		TSharedRef<FVector> Start = MakeShared<FVector>();
		TSharedRef<TWeakObjectPtr<ACMNPC>> Talker = MakeShared<TWeakObjectPtr<ACMNPC>>();
		auto StandFacing = [this](AActor* A, float Dist) -> bool
		{
			for (int32 K = 0; K < 16; ++K)
			{
				const float Ang = K * 22.5f;
				const FVector P = A->GetActorLocation() + FRotator(0, Ang, 0).RotateVector(FVector(Dist, 0, 0));
				SetActorLocation(FVector(P.X, P.Y, A->GetActorLocation().Z + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
				BodyYaw = Ang + 180.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
				if (Dist > 200.f || FindInteractTarget() == A) return true;
			}
			return false;
		};

		// Without clips: nothing new happens.
		T->Steps.Add([this, T, UseDir, Empty](float) {
			UseDir(Empty);
			Health = MaxHealth; Stamina = MaxStamina;
			CMGoto(38, 60);
			T->Check(FaceNames.Num() == 21, FString::Printf(TEXT("21 face parts on the head (%d)"), FaceNames.Num()));
			T->Check(!HasClip(TEXT("ChestOpenSmall")) && !HasClip(TEXT("Wave")) && !HasClip(TEXT("FaceSmile")), TEXT("no trigger clips in the empty folder"));
			return true; });
		T->Steps.Add(Wait(0.8f));
		T->Steps.Add([this, T, Pup](float) {
			T->Check(!PlayClip(TEXT("ChestOpenSmall"), EClipLayer::Base, TEXT("test")) && OnceBase.IsNone(), TEXT("absent: a chest clip plays nothing"));
			StartAct(ActHurt, 0.34f);
			T->Check(!bActClip && ReqOver.IsNone() && ReqFace.IsNone(), TEXT("absent: Hurt stays the procedural flinch, no face clip"));
			OnDoorLocked();
			T->Check(OnceBase.IsNone(), TEXT("absent: the locked door plays nothing"));
			T->Check(Pup() && !Pup()->React(TEXT("HappyHop"), 0.f, TEXT("test")), TEXT("absent: the puppy has no HappyHop to play"));
			return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([T, Shown](float) {
			T->Check(Shown(TEXT("EyeL")) && Shown(TEXT("EyeR")) && Shown(TEXT("BrowL")) && Shown(TEXT("MouthNeutral")) && !Shown(TEXT("MouthSmile")) && !Shown(TEXT("TearL")),
				TEXT("rest face: eyes, brows and the plain mouth shown, the rest hidden"));
			return true; });
		T->Steps.Add([T, Shown, bSaw](float In) -> bool {
			// Auto-blink within 7 s: closed eyes shown while the open ones hide.
			if (Shown(TEXT("EyeClosedL")) && !Shown(TEXT("EyeL"))) { *bSaw = true; }
			if (*bSaw || In > 7.f) { T->Check(*bSaw, FString::Printf(TEXT("he blinks by himself (%.1f s)"), In)); return true; }
			return false; });

		// With the stand-in clips.
		T->Steps.Add([this, T, UseDir, Full](float) {
			UseDir(Full);
			T->Check(HasClip(TEXT("ChestOpenSmall")) && HasClip(TEXT("FaceSmile")), FString::Printf(TEXT("clips loaded from %s"), *Full));
			T->Check(PlayClip(TEXT("ChestOpenSmall"), EClipLayer::Base, TEXT("test")), TEXT("present: a chest clip is accepted on the base"));
			return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, T](float) { T->Check(AnimBase.Current == TEXT("ChestOpenSmall"), FString::Printf(TEXT("the base plays it (%s)"), *AnimBase.Current.ToString())); return true; });
		T->Steps.Add(Wait(Dur(TEXT("ChestOpenSmall")) + 0.2f));
		T->Steps.Add([this, T](float) {
			T->Check(OnceBase.IsNone() && AnimBase.Current == TEXT("Idle"), FString::Printf(TEXT("once over, back to Idle (%s)"), *AnimBase.Current.ToString()));
			PlayClip(TEXT("Wave"), EClipLayer::Overlay, TEXT("test"));
			return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, T](float) { T->Check(AnimOver.Current == TEXT("Wave") && AnimOver.TargetWeight > 0.f, TEXT("an overlay clip plays over the idle")); return true; });
		T->Steps.Add(Wait(Dur(TEXT("Wave"))));
		T->Steps.Add([this, T](float) {
			T->Check(AnimOver.TargetWeight <= 0.f, TEXT("and blends back out when it ends"));
			CMAnimPlay(TEXT("Hero"), TEXT("FaceSmile"), TEXT("face"));
			return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this, T, Shown, FaceChanged, FaceDiff](float) {
			const bool bF = FaceChanged();
			T->Check(bF && Shown(TEXT("MouthSmile")) && !Shown(TEXT("MouthNeutral")), FString::Printf(TEXT("CMAnimPlay Hero FaceSmile face: the smile shows over the idle (%s)"), **FaceDiff));
			CMAnimPlay(TEXT("Hero"), TEXT("None"), TEXT("face"));
			return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([this, T, Shown, FaceChanged, FaceDiff](float) {
			const bool bF = FaceChanged();
			T->Check(!bF || (BlinkLeft > 0.f && *FaceDiff == TEXT("+EyeClosedL +EyeClosedR -EyeL -EyeR ")), FString::Printf(TEXT("face layer off: back to the rest face (%s)"), **FaceDiff));
			StartAct(ActHurt, 0.34f);
			T->Check(bActClip && ReqOver == TEXT("Hurt") && ReqFace == TEXT("FacePain"), TEXT("present: Hurt plays its clip and FacePain"));
			return true; });
		T->Steps.Add(Wait(0.25f));
		T->Steps.Add([this, T, Shown, Start, FaceChanged, FaceDiff](float) {
			const bool bF = FaceChanged();
			T->Check(bF && !Shown(TEXT("MouthNeutral")), FString::Printf(TEXT("the pain face shows (%s)"), **FaceDiff));
			return true; });
		T->Steps.Add(Wait(0.3f)); // the hurt act (0.34 s) is over before he rolls
		T->Steps.Add([this, Start](float) {
			*Start = GetActorLocation(); Stamina = MaxStamina;
			OnDodge(FInputActionValue());
			return true; });
		T->Steps.Add(Wait(0.15f));
		T->Steps.Add([this, T](float) { T->Check(DodgeTime >= 0.f && AnimBase.Current == TEXT("Dodge"), FString::Printf(TEXT("the roll plays the Dodge clip (%s)"), *AnimBase.Current.ToString())); return true; });
		// While the roll ends and the clip blends out: the body never swings round a whole turn
		// (Dodge ends at pitch -360) and ends on the actor, not ahead of or behind it.
		TSharedRef<float> WorstPitch = MakeShared<float>(0.f);
		T->Steps.Add([this, WorstPitch](float In) -> bool {
			if (DodgeTime < 0.f) { *WorstPitch = FMath::Max(*WorstPitch, FMath::Abs(FMath::FindDeltaAngleDegrees(0.f, BodyRoot->GetRelativeRotation().Pitch))); }
			return In >= 0.8f; });
		T->Steps.Add([this, T, Start, WorstPitch](float) {
			const float Planned = DodgeSpeed * DodgeDuration;
			T->Check(FVector::Dist2D(*Start, GetActorLocation()) > 100.f, FString::Printf(TEXT("and still moves him as before (%.0f cm; the roll's own is %.0f)"), FVector::Dist2D(*Start, GetActorLocation()), Planned));
			T->Check(*WorstPitch < 20.f, FString::Printf(TEXT("no full-turn unwind after the roll (body pitch at most %.1f deg)"), *WorstPitch));
			const FVector Off = BodyRoot->GetRelativeLocation();
			T->Check(FVector(Off.X, Off.Y, 0.f).Size() < 3.f, FString::Printf(TEXT("the body ends on him after the roll (%.1f cm off)"), FVector(Off.X, Off.Y, 0.f).Size()));
			NextFidget = 1.f; IdleClock = 0.f; LastFidget = NAME_None;
			return true; });
		T->Steps.Add(Wait(1.6f));
		T->Steps.Add([this, T](float) {
			static const TSet<FName> Fidgets = { TEXT("IdleStretch"), TEXT("IdleYawn"), TEXT("IdleScratchHead"), TEXT("IdleKickDirt"), TEXT("IdleShiftWeight"), TEXT("LookAround") };
			// A short one (IdleKickDirt) may be over already: LastFidget says which one played.
			T->Check(Fidgets.Contains(AnimBase.Current) || Fidgets.Contains(OnceBase) || Fidgets.Contains(LastFidget), FString::Printf(TEXT("standing about plays an idle fidget (%s, last %s)"), *OnceBase.ToString(), *LastFidget.ToString()));
			InputUp = 1.f;
			return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([this, T](float) { InputUp = 0.f; T->Check(OnceBase.IsNone(), TEXT("moving cancels it")); return true; });
		T->Steps.Add([this, T, StandFacing, Talker](float) {
			ACMNPC* Best = nullptr;
			for (TActorIterator<ACMNPC> It(GetWorld()); It; ++It) { if (It->GetShopKind().IsNone()) { Best = *It; break; } }
			*Talker = Best;
			T->Check(Best && StandFacing(Best, 110.f), TEXT("standing at a villager"));
			if (Best) { CMInteract(); }
			return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([this, T, Pup](float) {
			T->Check(IsInDialogue() && AnimBase.Current == TEXT("Talk") && AnimFace.Current == TEXT("FaceTalk"), FString::Printf(TEXT("talking plays Talk and FaceTalk (%s, %s)"), *AnimBase.Current.ToString(), *AnimFace.Current.ToString()));
			return true; });
		T->Steps.Add([this](float In) -> bool {
			ACMGameMode* G = GetWorld()->GetAuthGameMode<ACMGameMode>();
			if (G && G->IsDialogueOpen()) { if (FMath::Fmod(In, 0.5f) < 0.06f) { if (G->IsDialogueChoosing()) { G->ChooseDialogue(1); } else { G->AdvanceDialogue(); } } return In > 10.f; }
			return true; });
		T->Steps.Add([this, T, StandFacing, Talker](float) {
			// The wave: a villager in front within 6 m (made certain for the test).
			IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Anim.WaveAlways"))->Set(1, ECVF_SetByConsole);
			WaveCooldown.Reset(); NextWaveAllowed = 0.0; NextWaveScan = 0.0; ReqOver = NAME_None;
			if (Talker->IsValid()) { StandFacing(Talker->Get(), 350.f); }
			return true; });
		T->Steps.Add([this, T](float In) -> bool {
			if (AnimOver.Current == TEXT("Wave") && AnimOver.TargetWeight > 0.f) { T->Check(true, TEXT("passing a villager in front: he waves")); return true; }
			if (In > 2.f) { T->Check(false, FString::Printf(TEXT("passing a villager in front: he waves (overlay %s)"), *AnimOver.Current.ToString())); return true; }
			return false; });
		T->Steps.Add(Wait(1.f)); // land after the teleport (a fall ends a once clip)
		T->Steps.Add([this, T, Pup](float) {
			IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Anim.WaveAlways"))->Set(0, ECVF_SetByConsole);
			ACMHouseDoor* Door = nullptr;
			for (TActorIterator<ACMHouseDoor> It(GetWorld()); It; ++It) { Door = *It; break; }
			T->Check(Door != nullptr, TEXT("a house door to rattle"));
			if (Door) { Door->Interact(this); }
			return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, T, Pup](float) {
			T->Check(AnimBase.Current == TEXT("DoorLocked"), FString::Printf(TEXT("a locked door plays DoorLocked (%s)"), *AnimBase.Current.ToString()));
			if (ACMPuppy* P = Pup()) { P->ResetReactions(); T->Check(P->React(TEXT("HappyHop"), 0.f, TEXT("test")), TEXT("present: the puppy reacts")); }
			return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([this, T, Pup](float) {
			T->Check(Pup() && Pup()->CurrentReaction() == TEXT("HappyHop"), FString::Printf(TEXT("its reaction layer plays HappyHop (%s)"), Pup() ? *Pup()->CurrentReaction().ToString() : TEXT("-")));
			return true; });
		// Slipping: a slime puddle ahead, walking into it (every patch slips for the test).
		TSharedRef<FVector> SlipFrom = MakeShared<FVector>();
		T->Steps.Add([this, T](float) {
			ResetFaceToRest();
			if (!HasClip(TEXT("Slip"))) { UE_LOG(LogCrystal, Log, TEXT("T071   no Slip clip here: slip checks skipped")); return true; }
			IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Slip.Always"))->Set(1, ECVF_SetByConsole);
			NextSlipAllowed = 0.0; OnceBase = NAME_None;
			CMGoto(38, 60);
			return true; });
		T->Steps.Add(Wait(1.f));
		T->Steps.Add([this, T, SlipFrom](float) {
			if (!HasClip(TEXT("Slip"))) return true;
			// Face the way walking "up" goes (the camera's forward), so the puddle is on his path.
			const FVector Up = CameraRelative(0.f, 1.f);
			if (!Up.IsNearlyZero()) { BodyYaw = Up.Rotation().Yaw; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); }
			CMSpawn(TEXT("Residue"), 220.f);
			*SlipFrom = GetActorLocation();
			InputUp = 1.f;
			return true; });
		T->Steps.Add([this, T, SlipFrom](float In) -> bool {
			if (!HasClip(TEXT("Slip"))) return true;
			if (IsSlipping()) { InputUp = 0.f; T->Check(AnimBase.Current == TEXT("Slip") || OnceBase == TEXT("Slip"), FString::Printf(TEXT("walking into the slime puddle: he slips (%s, after %.0f cm)"), *OnceBase.ToString(), FVector::Dist2D(*SlipFrom, GetActorLocation()))); *SlipFrom = GetActorLocation(); return true; }
			if (In > 3.f)
			{
				InputUp = 0.f;
				FString Why;
				for (const TWeakObjectPtr<UCMSlipperyComponent>& W : UCMSlipperyComponent::All())
				{
					if (!W.IsValid()) continue;
					const FVector P = W->GetComponentLocation();
					Why += FString::Printf(TEXT("[patch r%.0f on%d at %.0f cm, dz %.0f] "), W->Radius * W->GetComponentScale().X, W->bSlippery ? 1 : 0,
						FVector::Dist2D(P, *SlipFrom), P.Z - FeetLocation().Z);
				}
				T->Check(false, FString::Printf(TEXT("walking into the slime puddle: he slips (patches: %s; walked %.0f cm, facing %.0f)"), Why.IsEmpty() ? TEXT("none") : *Why,
					FVector::Dist2D(*SlipFrom, GetActorLocation()), BodyYaw));
				return true;
			}
			return false; });
		T->Steps.Add([this, T](float In) -> bool {
			if (!HasClip(TEXT("Slip"))) return true;
			InputUp = 1.f; // he can't walk off while down
			if (In > 0.6f) { T->Check(GetVelocity().Size2D() < 30.f, FString::Printf(TEXT("no walking while he's down (%.0f cm/s)"), GetVelocity().Size2D())); return true; }
			return false; });
		T->Steps.Add([this, T, SlipFrom](float In) -> bool {
			if (!HasClip(TEXT("Slip"))) return true;
			// Still holding the stick: the sit is skipped, he gets up and is free again.
			if (!IsSlipping()) { InputUp = 0.f; T->Check(In < 5.f, FString::Printf(TEXT("he gets up (SlipGetUp) and can move again after %.1f s, moved %.0f cm by the clips"), In, FVector::Dist2D(*SlipFrom, GetActorLocation()))); return true; }
			if (In > 6.f) { InputUp = 0.f; T->Check(false, FString::Printf(TEXT("he gets up again (stage %d, %s)"), SlipStage, *OnceBase.ToString())); return true; }
			return false; });
		T->Steps.Add([this](float) { IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Slip.Always"))->Set(0, ECVF_SetByConsole); return true; });
		// A chest opened from its side: he starts with it on his left, turns to it, the lid opens on the clip's beat.
		TSharedRef<TWeakObjectPtr<ACMChest>> SideChest = MakeShared<TWeakObjectPtr<ACMChest>>();
		TSharedRef<int32> Gold0 = MakeShared<int32>(0);
		T->Steps.Add([this, T, SideChest, Gold0, Area](float) {
			if (!HasClip(TEXT("ChestOpenSmallSide"))) { UE_LOG(LogCrystal, Log, TEXT("T071   no ChestOpenSmallSide clip here: chest side check skipped")); return true; }
			// A chest of its own out in the open (not saved: this test never saves).
			const FTransform CT(FRotator::ZeroRotator, Area->TileToWorld(FIntPoint(38, 57)));
			ACMChest* Best = GetWorld()->SpawnActorDeferred<ACMChest>(ACMChest::StaticClass(), CT, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			if (Best) { Best->ChestId = TEXT("T071_SideChest"); Best->GoldReward = 7; Best->PotionReward = 0; Best->FinishSpawning(CT); }
			if (!Best) { T->Check(false, TEXT("a test chest")); return true; }
			*SideChest = Best;
			bool bAt = false;
			for (int32 K = 0; K < 2 && !bAt; ++K)
			{
				for (float D = 90.f; D <= 150.f && !bAt; D += 20.f)
				{
					const FVector P = Best->GetActorLocation() + Best->GetActorRightVector() * (K == 0 ? D : -D);
					SetActorLocation(FVector(P.X, P.Y, Best->GetActorLocation().Z + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
					BodyYaw = (Best->GetActorLocation() - P).Rotation().Yaw; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
					bAt = FindInteractTarget() == Best;
				}
			}
			T->Check(bAt, TEXT("standing at a chest's side"));
			*Gold0 = Gold;
			if (bAt) { CMInteract(); }
			return true; });
		T->Steps.Add(Wait(0.2f));
		// What the clip itself asks for: a LidOpen event (the lid waits for it) and the root's end yaw (his facing after).
		TSharedRef<float> SideStartYaw = MakeShared<float>(0.f);
		T->Steps.Add([this, T, SideChest, SideStartYaw](float) {
			if (!SideChest->IsValid()) return true;
			const CMAnim::FClip* K = CMAnim::FLibrary::Get().Find(TEXT("Hero"), TEXT("ChestOpenSmallSide"));
			bool bLid = false;
			if (K) { for (const CMAnim::FAnimEvent& E : K->Events) { bLid |= E.Name == TEXT("LidOpen"); } }
			float RootYaw = 0.f;
			if (K) { K->Eval(TEXT("_root"), CMAnim::Yaw, AnimBase.Time, RootYaw); }
			*SideStartYaw = BodyYaw - RootYaw;
			T->Check(OnceBase == TEXT("ChestOpenSmallSide") && (*SideChest)->IsLidWaiting() == bLid,
				FString::Printf(TEXT("from the side: ChestOpenSmallSide plays, the lid %s (%s)"), bLid ? TEXT("waits for LidOpen") : TEXT("opens at once (no LidOpen in this clip)"), *OnceBase.ToString()));
			return true; });
		T->Steps.Add(Wait(Dur(TEXT("ChestOpenSmallSide")) + 0.3f));
		T->Steps.Add([this, T, SideChest, Gold0, SideStartYaw](float) {
			if (!SideChest->IsValid()) return true;
			const CMAnim::FClip* K = CMAnim::FLibrary::Get().Find(TEXT("Hero"), TEXT("ChestOpenSmallSide"));
			float EndYaw = 0.f;
			if (K) { K->Eval(TEXT("_root"), CMAnim::Yaw, K->Duration, EndYaw); }
			// A clip that turns him (the Studio's: -90) ends facing the chest; one that doesn't keeps his start facing.
			const float ToChest = FMath::IsNearlyZero(EndYaw, 1.f) ? *SideStartYaw : ((*SideChest)->GetActorLocation() - GetActorLocation()).Rotation().Yaw;
			T->Check((*SideChest)->IsLidOpen() && Gold > *Gold0, FString::Printf(TEXT("the lid opened on LidOpen and the gold came (%d -> %d)"), *Gold0, Gold));
			T->Check(FMath::Abs(FMath::FindDeltaAngleDegrees(BodyYaw, ToChest)) < 25.f, FString::Printf(TEXT("he ends facing the chest (%.0f deg off), no pop back"), FMath::FindDeltaAngleDegrees(BodyYaw, ToChest)));
			return true; });
		T->Steps.Add(Wait(0.5f));
		// Falling asleep: idle (cm.Sleep.After 3 s for the test) -> FallAsleep -> Sleeping; input wakes him.
		IConsoleVariable* SleepAfter = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Sleep.After"));
		const float OldSleepAfter = SleepAfter ? SleepAfter->GetFloat() : 30.f;
		T->Steps.Add([this, SleepAfter](float) {
			if (SleepAfter) { SleepAfter->Set(3.f, ECVF_SetByConsole); }
			OnceBase = NAME_None; InputUp = 0.f; InputRight = 0.f; CMGoto(38, 60);
			return true; });
		// The nap needs a clear, level, dry spot (puddles come and go with the weather): step to the
		// nearest tile where he can lie down.
		{
			TSharedRef<int32> Try = MakeShared<int32>(0);
			TSharedRef<int32> Settle = MakeShared<int32>(3);
			T->Steps.Add([this, Try, Settle](float In) -> bool {
				if (--*Settle > 0) return false; // a few ticks on each tile before looking
				*Settle = 3;
				FString Why;
				if (CanNapHere(&Why) || *Try >= 48) { UE_LOG(LogCrystal, Log, TEXT("T071   nap spot after %d tries (%s)"), *Try, Why.IsEmpty() ? TEXT("clear") : *Why); return true; }
				++*Try;
				const int32 R = 1 + (*Try - 1) / 8, K = (*Try - 1) % 8;
				static const int32 DX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DY[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
				CMGoto(38 + DX[K] * R * 2, 60 + DY[K] * R * 2);
				return false; });
		}
		T->Steps.Add([this, T](float In) -> bool {
			if (!HasClip(TEXT("Sleeping"))) { UE_LOG(LogCrystal, Log, TEXT("T071   no Sleeping clip here: sleep checks skipped")); return true; }
			if (SleepStageForTest() == 0 && In < 20.f) return false;
			T->Check(SleepStageForTest() > 0 && !OnceBase.IsNone(),
				FString::Printf(TEXT("standing idle a while: he falls asleep (%s, after %.1f s)"), *OnceBase.ToString(), In));
			return true; });
		T->Steps.Add([this, T](float In) -> bool {
			if (!HasClip(TEXT("Sleeping"))) return true;
			if (OnceBase != TEXT("Sleeping") && In < 8.f) return false;
			T->Check(OnceBase == TEXT("Sleeping") && AnimBase.Current == TEXT("Sleeping"), FString::Printf(TEXT("then the Sleeping loop (%s)"), *AnimBase.Current.ToString()));
			return true; });
		T->Steps.Add(Wait(3.5f)); // a Zzz and the nose bubble (frames for the pictures)
		// Asleep 10 s: the puppy comes over and snuggles in (the Studio's SnuggleIn, SnuggleSleep),
		// any input then plays WakeUp and the puppy's SnuggleWake. Frames into Saved/Screenshots/T9.
		TSharedRef<int32> SnSeq = MakeShared<int32>(0);
		auto SnShot = [SnSeq](const FString& Name) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T9") / FString::Printf(TEXT("snuggle_%02d_%s.png"), (*SnSeq)++, *Name)), false, false); };
		const bool bSnuggleClips = CMAnim::FLibrary::Get().Find(TEXT("Puppy"), TEXT("SnuggleIn")) && CMAnim::FLibrary::Get().Find(TEXT("Puppy"), TEXT("SnuggleSleep"));
		T->Steps.Add([this, bSnuggleClips](float In) { const ACMPuppy* P = ACMPuppy::Get(GetWorld()); return !bSnuggleClips || !HasClip(TEXT("Sleeping")) || !P || P->IsSnuggling() || In > 20.f || !IsAsleep(); });
		TSharedRef<int32> InShots = MakeShared<int32>(0);
		T->Steps.Add([SnShot, InShots, bSnuggleClips](float In) { if (!bSnuggleClips) return true; if (*InShots < 4 && In >= *InShots * 0.75f) { SnShot(FString::Printf(TEXT("in%d"), *InShots)); ++*InShots; } return *InShots >= 4 && In >= 3.0f; });
		T->Steps.Add([this, T, SnShot, bSnuggleClips](float) {
			if (!HasClip(TEXT("Sleeping"))) return true;
			if (!bSnuggleClips) { UE_LOG(LogCrystal, Log, TEXT("T071   no SnuggleIn/SnuggleSleep clips: snuggle checks skipped")); return true; }
			const ACMPuppy* P = ACMPuppy::Get(GetWorld());
			const FVector Feet = GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			const FVector Rel = P ? P->GetActorLocation() - Feet : FVector::ZeroVector;
			const FVector Fw = GetFacing().GetSafeNormal2D();
			const float Back = -FVector::DotProduct(Rel, Fw), Right = FVector::DotProduct(Rel, FVector::CrossProduct(FVector::UpVector, Fw));
			const float YawOff = P ? FMath::Abs(FMath::FindDeltaAngleDegrees(GetFacing().Rotation().Yaw + 180.f, P->GetActorRotation().Yaw)) : 999.f;
			T->Check(P && P->IsSnuggling() && Back > 55.f && Back <= 92.f && Right > 45.f && Right < 75.f && Rel.Size2D() >= 60.f && YawOff < 10.f,
				FString::Printf(TEXT("asleep %.0f s: the puppy snuggles in along his right side (%.0f behind, %.0f right, facing his head within %.0f deg)"), AsleepFor(), Back, Right, YawOff));
			SnShot(TEXT("sleep"));
			return true; });
		T->Steps.Add(Wait(1.2f));
		T->Steps.Add([SnShot](float) { SnShot(TEXT("sleep2")); return true; });
		T->Steps.Add([this](float) { InputUp = 1.f; return true; });
		T->Steps.Add(Wait(0.15f));
		T->Steps.Add([this, T, SleepAfter, OldSleepAfter](float) {
			InputUp = 0.f;
			if (SleepAfter) { SleepAfter->Set(OldSleepAfter, ECVF_SetByConsole); }
			if (!HasClip(TEXT("Sleeping"))) return true;
			const bool bWake = HasClip(TEXT("WakeUp"));
			T->Check(bWake ? (IsWaking() && OnceBase == TEXT("WakeUp")) : (!IsAsleep() && OnceBase.IsNone()), FString::Printf(TEXT("any input wakes him (%s)"), *OnceBase.ToString()));
			return true; });
		TSharedRef<int32> WakeShots = MakeShared<int32>(0);
		T->Steps.Add([SnShot, WakeShots, bSnuggleClips](float In) { if (bSnuggleClips && *WakeShots < 4 && In >= *WakeShots * 0.45f) { SnShot(FString::Printf(TEXT("wake%d"), *WakeShots)); ++*WakeShots; } return In >= 2.2f; });
		T->Steps.Add([this, T, bSnuggleClips](float) { if (!HasClip(TEXT("Sleeping"))) return true; const ACMPuppy* P = ACMPuppy::Get(GetWorld());
			T->Check(!IsAsleep() && (!bSnuggleClips || (P && !P->IsSnuggling() && P->ActivityName() != TEXT("Snuggle"))), FString::Printf(TEXT("he is up after WakeUp; the puppy got up too (%s)"), P ? *P->ActivityName().ToString() : TEXT("-"))); return true; });
		// Petting the puppy with PetaDog: he kneels to it, it stays and sits, hearts on the Heart events.
		TSharedRef<int32> Hearts0 = MakeShared<int32>(0);
		T->Steps.Add([this, T, Pup, Hearts0](float) {
			ACMPuppy* P = Pup();
			if (!HasClip(TEXT("PetaDog")) || !P) { UE_LOG(LogCrystal, Log, TEXT("T071   no PetaDog clip here: petting checks skipped")); return true; }
			P->SetActorLocation(GetActorLocation() + GetFacing().GetSafeNormal2D() * 90.f + FVector(0, 0, P->GetActorLocation().Z - GetActorLocation().Z));
			*Hearts0 = P->HeartsForTest;
			T->Check(PetWithClip(P) && OnceBase == TEXT("PetaDog") && P->IsBeingPetted(), TEXT("petting the puppy plays PetaDog, and it stays to be petted"));
			const float D = FVector::Dist2D(FeetLocation(), P->GetActorLocation());
			T->Check(D > 30.f && D < 60.f, FString::Printf(TEXT("he kneels at the clip's reach (%.0f cm from it)"), D));
			return true; });
		T->Steps.Add(Wait(3.1f));
		T->Steps.Add([this, T, Pup, Hearts0](float) {
			ACMPuppy* P = Pup();
			if (!HasClip(TEXT("PetaDog")) || !P) return true;
			if (P->IsBeingPetted()) { T->Check(P->IsHeldByHero(), TEXT("he has the puppy up in his arms for the snuggle")); }
			T->Check(P->HeartsForTest - *Hearts0 >= 3, FString::Printf(TEXT("hearts on the clip's Heart events (%d)"), P->HeartsForTest - *Hearts0));
			T->Check(P->IsBeingPetted(), TEXT("the puppy is still there being petted"));
			return true; });
		T->Steps.Add(Wait(1.7f));
		T->Steps.Add([this, T, Pup](float) {
			if (!HasClip(TEXT("PetaDog")) || !Pup()) return true;
			T->Check(OnceBase.IsNone(), FString::Printf(TEXT("he stands up again after PetaDog (%s)"), *OnceBase.ToString()));
			return true; });
		T->Steps.Add([this, T](float) { CMDie(); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([this, T](float) { T->Check(bDead && AnimBase.Current == TEXT("Death"), FString::Printf(TEXT("falling plays the Death clip (%s)"), *AnimBase.Current.ToString())); return true; });
		T->Steps.Add(Wait(3.f));
		T->Steps.Add([this, T, UseDir, OldEx](float) {
			T->Check(!bDead, TEXT("and he is back up as before"));
			UseDir(OldEx);
			T->Check(!HasClip(TEXT("ChestOpenSmall")) || CMAnim::FLibrary::Get().ExchangeFolder() != TEXT(""), TEXT("exchange folder put back"));
			return true; });
	}

	else if (Which == 10)
	{
		// --- v0.8.0 play pass: every hooked moment once with the Studio's clips (the exchange folder),
		// with screenshots in bursts into Saved/Screenshots/T10 (frames to look at, not checks). ---
		TSharedRef<int32> Seq = MakeShared<int32>(0);
		auto Shot = [Seq](const FString& Name)
		{
			const FString F = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T10") / FString::Printf(TEXT("%03d_%s.png"), (*Seq)++, *Name));
			FScreenshotRequest::RequestScreenshot(F, false, false);
		};
		// A burst: N shots Every seconds apart, the first at once, while Kick (run first) starts the moment.
		auto Burst = [T, Shot](const FString& Name, int32 N, float Every, TFunction<void()> Kick)
		{
			TSharedRef<int32> Got = MakeShared<int32>(0);
			T->Steps.Add([Kick](float) { Kick(); return true; });
			T->Steps.Add([Name, N, Every, Shot, Got](float In) -> bool {
				if (*Got < N && In >= *Got * Every) { Shot(FString::Printf(TEXT("%s_%d"), *Name, *Got)); ++*Got; }
				return *Got >= N && In >= N * Every; });
		};
		auto Face = [this](float Yaw) { BodyYaw = Yaw; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); };
		auto Home = [this, Face]() { ResetFaceToRest(); OnceBase = NAME_None; CMGoto(38, 60); Face(60.f); };
		T->Steps.Add([this, Home](float) { Health = MaxHealth = FMath::Max(MaxHealth, 400.f); Home(); CMZoom(2); return true; });
		T->Steps.Add(Wait(1.5f));
		Burst(TEXT("Idle"), 1, 0.2f, [] {});
		Burst(TEXT("Hurt"), 4, 0.1f, [this] { StartAct(ActHurt, 0.34f); });
		T->Steps.Add(Wait(0.8f));
		Burst(TEXT("Potion"), 5, 0.2f, [this] { StartAct(ActPotion, 0.8f); });
		T->Steps.Add(Wait(0.6f));
		Burst(TEXT("Cast"), 4, 0.15f, [this] { StartAct(ActCast, 0.5f); });
		T->Steps.Add(Wait(0.6f));
		Burst(TEXT("Dodge"), 10, 0.07f, [this] { Stamina = MaxStamina; OnDodge(FInputActionValue()); });
		T->Steps.Add([Home](float) { Home(); return true; });
		T->Steps.Add(Wait(0.8f));
		for (const TCHAR* F : { TEXT("IdleStretch"), TEXT("IdleYawn"), TEXT("IdleScratchHead"), TEXT("IdleKickDirt"), TEXT("IdleShiftWeight"), TEXT("LookAround") })
		{
			Burst(F, 4, 0.8f, [this, F] { PlayClip(F, EClipLayer::Base, TEXT("play pass")); });
		}
		Burst(TEXT("Wave"), 4, 0.45f, [this] { PlayClip(TEXT("Wave"), EClipLayer::Overlay, TEXT("play pass")); });
		Burst(TEXT("Talk"), 3, 0.8f, [this] { CMAnimPlay(TEXT("Hero"), TEXT("Talk"), TEXT("base")); CMAnimPlay(TEXT("Hero"), TEXT("FaceTalk"), TEXT("face")); });
		T->Steps.Add([this](float) { CMAnimPlay(TEXT("Hero"), TEXT("None"), TEXT("base")); CMAnimPlay(TEXT("Hero"), TEXT("None"), TEXT("face")); return true; });
		Burst(TEXT("Nod"), 2, 0.5f, [this] { PlayClip(TEXT("Nod"), EClipLayer::Overlay, TEXT("play pass")); });
		T->Steps.Add(Wait(0.8f));
		Burst(TEXT("DoorLocked"), 5, 0.55f, [this] { OnDoorLocked(); });
		Burst(TEXT("PickUp"), 4, 0.2f, [this] { NextPickUpClip = 0.0; OnPickedUp(); });
		T->Steps.Add(Wait(0.6f));
		for (const TCHAR* F : { TEXT("Fanfare1"), TEXT("Fanfare2"), TEXT("Fanfare3"), TEXT("Fanfare4") })
		{
			Burst(F, 5, 0.5f, [this, F] { PlayClip(F, EClipLayer::Base, TEXT("play pass"), 0.6f); });
			T->Steps.Add([this](float) { InputUp = 1.f; return true; }); // moving ends the held pose
			T->Steps.Add(Wait(0.1f));
			T->Steps.Add([this, Face](float) { InputUp = 0.f; Face(60.f); return true; });
			T->Steps.Add(Wait(0.4f));
		}
		Burst(TEXT("Cheer"), 4, 0.5f, [this] { PlayClip(TEXT("Cheer"), EClipLayer::Base, TEXT("play pass")); });
		T->Steps.Add([Home](float) { Home(); return true; });
		T->Steps.Add(Wait(1.f));
		Burst(TEXT("Slip"), 12, 0.3f, [this] { CMSlip(); });
		T->Steps.Add([Home](float) { Home(); return true; });
		T->Steps.Add(Wait(1.f));
		// Chests: small and big, from the front, the side and behind; each a fresh one of its own.
		struct FChestCase { const TCHAR* Name; bool bBig; float Side; };
		static const FChestCase Cases[] = { { TEXT("SmallFront"), false, 0.f }, { TEXT("SmallSide"), false, 90.f }, { TEXT("SmallBack"), false, 180.f },
			{ TEXT("BigFront"), true, 0.f }, { TEXT("BigSide"), true, -90.f }, { TEXT("BigBack"), true, 180.f } };
		for (const FChestCase& C : Cases)
		{
			Burst(FString(TEXT("Chest")) + C.Name, 14, 0.35f, [this, C, Area] {
				OnceBase = NAME_None;
				const FTransform CT(FRotator(0, 90.f, 0), Area->TileToWorld(FIntPoint(38, 57)));
				ACMChest* Ch = GetWorld()->SpawnActorDeferred<ACMChest>(ACMChest::StaticClass(), CT, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
				if (!Ch) return;
				Ch->ChestId = FName(*FString::Printf(TEXT("T10_%s"), C.Name)); Ch->bBossChest = C.bBig; Ch->GoldReward = 5; Ch->PotionReward = 0;
				Ch->FinishSpawning(CT);
				const FVector Dir = Ch->GetActorForwardVector().RotateAngleAxis(C.Side, FVector::UpVector);
				const FVector P = Ch->GetActorLocation() + Dir * (C.bBig ? 150.f : 115.f);
				SetActorLocation(FVector(P.X, P.Y, Ch->GetActorLocation().Z + 100.f), false, nullptr, ETeleportType::TeleportPhysics);
				BodyYaw = (-Dir).Rotation().Yaw; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
				CMInteract();
			});
			T->Steps.Add(Wait(C.bBig ? 2.5f : 0.5f));
			T->Steps.Add([this, Home](float) {
				for (TActorIterator<ACMChest> It(GetWorld()); It; ++It) { if (It->ChestId.ToString().StartsWith(TEXT("T10_"))) { It->Destroy(); } }
				if (APlayerController* P = Cast<APlayerController>(GetController())) { P->SetViewTargetWithBlend(this, 0.f); }
				bCutsceneLock = false; Home(); return true; });
			T->Steps.Add(Wait(0.6f));
		}
		// Falling asleep and sleeping (Matt's clips), then petting the puppy with PetaDog.
		T->Steps.Add([Home](float) { Home(); return true; });
		T->Steps.Add(Wait(0.8f));
		Burst(TEXT("FallAsleep"), 10, 0.45f, [this] { PlayClip(TEXT("FallAsleep"), EClipLayer::Base, TEXT("play pass")); });
		Burst(TEXT("Sleeping"), 10, 0.6f, [this] { PlayClip(TEXT("Sleeping"), EClipLayer::Base, TEXT("play pass")); });
		T->Steps.Add([this](float) { InputUp = 1.f; return true; });
		T->Steps.Add(Wait(0.15f));
		T->Steps.Add([this, Home](float) { InputUp = 0.f; Home(); return true; });
		T->Steps.Add(Wait(1.f));
		Burst(TEXT("PetaDog"), 10, 0.36f, [this] {
			if (ACMPuppy* P = ACMPuppy::Get(GetWorld()))
			{
				// To his side as the camera sees it, so the picture shows him kneeling side-on.
				const FVector Side = CameraRelative(1.f, 0.f).GetSafeNormal2D();
				P->SetActorLocation(GetActorLocation() + Side * 90.f + FVector(0, 0, P->GetActorLocation().Z - GetActorLocation().Z));
				PetWithClip(P);
			}
		});
		T->Steps.Add(Wait(0.6f));
		Burst(TEXT("Death"), 6, 0.4f, [this] { CMDie(); });
		T->Steps.Add(Wait(3.f));
		T->Steps.Add([Home](float) { Home(); return true; });
		T->Steps.Add(Wait(1.f));
		// The puppy: every reaction (the trigger-less ones too) with the camera on it.
		T->Steps.Add([this](float) {
			if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->SetActorLocation(GetActorLocation() + FVector(-80.f, 120.f, 0)); }
			return true; });
		T->Steps.Add(Wait(1.f));
		for (const TCHAR* F : { TEXT("BarkAlert"), TEXT("Celebrate"), TEXT("Cower"), TEXT("DodgeHop"), TEXT("Fetch"), TEXT("Growl"), TEXT("HappyHop"), TEXT("HeadTilt"),
			TEXT("PlayBow"), TEXT("ShakeOff"), TEXT("Sniff"), TEXT("Stretch"), TEXT("Swim"), TEXT("TailChase"), TEXT("WatchArrow"), TEXT("Whimper"), TEXT("Yawn") })
		{
			Burst(FString(TEXT("Pup")) + F, 4, 0.5f, [this, F] { if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->ForceReact(F); } });
			T->Steps.Add([this](float) { if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { P->ForceReact(NAME_None); } return true; });
			T->Steps.Add(Wait(0.4f));
		}
		T->Steps.Add([this, T](float) { CMWatch(TEXT("None")); T->Check(true, FString::Printf(TEXT("play pass done"))); return true; });
	}

	else if (Which == 11)
	{
		// --- v0.8.0 puppy wheel: opening and closing, pointing, every option (with the Studio's clips
		// and then without any), item counts and greying, save/load of the order and the treats,
		// fetch never going into water. ---
		UCMGameInstance* GI = Cast<UCMGameInstance>(GetGameInstance());
		auto Pup = [this]() { return ACMPuppy::Get(GetWorld()); };
		auto Water = [Area](const FVector& P) { const FIntPoint Tl = Area->WorldToTile(P); const TCHAR C = Area->GetMap().TerrainAt(Tl.X, Tl.Y); return C == TEXT('W') || C == TEXT('w'); };
		auto Place = [this, Pup]() {
			// The puppy just in front of him, still, following.
			if (ACMPuppy* P = Pup()) { P->SetActorLocation(GetActorLocation() + GetFacing().GetSafeNormal2D() * 85.f - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight())); }
		};
		auto Open = [this, Menu](float In) {
			// Interact on the puppy; a player whose press did nothing presses again, so retry a few
			// times (logging why it was refused). A press that throws the ball counts as done.
			ACMPuppy* P = ACMPuppy::Get(GetWorld());
			if (Menu->IsPupWheelOpen() || !P) return true;
			if (In > 3.f) { UE_LOG(LogCrystal, Warning, TEXT("T071   the wheel would not open")); return true; }
			if (FMath::Fmod(In, 0.5f) >= 0.02f && In > 0.f) return false;
			const int32 Throws = P->ThrowsForTest;
			InteractTarget = P; OnInteract(FInputActionValue(true));
			if (Menu->IsPupWheelOpen() || P->ThrowsForTest != Throws) return true;
			UE_LOG(LogCrystal, Log, TEXT("T071   Interact refused at +%.1f: %s (menu open %d)"), In, *P->InteractBlockForTest(this), Menu->IsOpen() ? 1 : 0);
			// As a player would: step up to it and face it before pressing again.
			const FVector To = P->GetActorLocation(); FVector D = (To - GetActorLocation()).GetSafeNormal2D(); if (D.IsNearlyZero()) { D = FVector(1, 0, 0); }
			SetActorLocation(FVector(To.X, To.Y, GetActorLocation().Z) - D * 85.f, false, nullptr, ETeleportType::TeleportPhysics);
			BodyYaw = D.Rotation().Yaw; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
			return false; };
		auto Pick = [Menu, Key](int32 W) { return [Menu, Key, W](float In) {
			if (In < 0.05f) { Menu->DevFocus = FName(*FString::Printf(TEXT("Wedge%d"), W)); return false; }
			if (In < 0.3f) return false;
			Key(EKeys::Enter); return true; }; };
		auto WaitIdle = [this, Pup](float Max) { return [this, Pup, Max](float In) { const ACMPuppy* P = Pup(); return !P || (In > 0.5f && P->ActivityName() == TEXT("None")) || In > Max; }; };
		T->Steps.Add([this, GI](float) {
			Health = MaxHealth = FMath::Max(MaxHealth, 400.f);
			CMGoto(38, 60); BodyYaw = 60.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
			Bones = 3; PuppyFood = 3; PuppyOrder = 0; if (GI) { GI->PupFedUntil = -1.f; }
			PupStats = FCMPupState(); PupStats.SetNeed(ECMPupNeed::Energy, 100.f); // v0.8.0: never worn out mid-test
			CMZoom(2); return true; });
		T->Steps.Add(Wait(1.5f));
		T->Steps.Add([Place](float) { Place(); return true; });
		T->Steps.Add(Wait(0.6f));
		// A player's own Interact: the target he finds himself (not one the test hands him), in the open,
		// then in the Hero's House beside the bed.
		T->Steps.Add([this, Pup](float) { if (ACMPuppy* P = Pup()) { BodyYaw = (P->GetActorLocation() - GetActorLocation()).Rotation().Yaw; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); } return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([this, T, Pup](float) { AActor* Tg = FindInteractTarget(); ACMPuppy* P = Pup(); FHitResult H; FCollisionQueryParams Q(NAME_None, false, this); if (P) { Q.AddIgnoredActor(P); }
			const bool bHit = P && GetWorld()->LineTraceSingleByObjectType(H, GetActorLocation() + FVector(0, 0, 30.f), FVector(P->GetActorLocation().X, P->GetActorLocation().Y, FMath::Max(P->GetActorLocation().Z, GetActorLocation().Z) + 30.f), FCollisionObjectQueryParams(ECC_WorldStatic), Q);
			T->Check(Tg && Tg == P, FString::Printf(TEXT("a player's Interact finds the puppy in front of him (%s; can %d, sight blocked by %s, %s)"), Tg ? *Tg->GetName() : TEXT("nothing"), P && P->CanInteract(this) ? 1 : 0, bHit && H.GetActor() ? *H.GetActor()->GetName() : TEXT("-"), P ? *P->InteractBlockForTest(this) : TEXT("-"))); return true; });
		// Opening and closing.
		T->Steps.Add(Open);
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, Menu, Key](float) { T->Check(Menu->IsPupWheelOpen() && Menu->DevWheelFocus() == 5, FString::Printf(TEXT("Interact by the puppy opens the wheel, Pet focused (focus %d)"), Menu->DevWheelFocus())); Key(EKeys::Escape); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, Menu](float) { T->Check(!Menu->IsPupWheelOpen(), TEXT("Esc closes it")); return true; });
		T->Steps.Add(Open);
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Key](float) { Key(EKeys::Gamepad_FaceButton_Right); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, Menu](float) { T->Check(!Menu->IsPupWheelOpen(), TEXT("gamepad B closes it")); return true; });
		// The real Interact path (the target it finds itself), with the puppy in front of him.
		// As a player would: walk up to where it sits and face it.
		T->Steps.Add([this](float) { if (const ACMPuppy* P = ACMPuppy::Get(GetWorld())) {
			const FVector To = P->GetActorLocation(); FVector D = (To - GetActorLocation()).GetSafeNormal2D(); if (D.IsNearlyZero()) { D = FVector(1, 0, 0); }
			SetActorLocation(FVector(To.X, To.Y, GetActorLocation().Z) - D * 85.f, false, nullptr, ETeleportType::TeleportPhysics);
			BodyYaw = D.Rotation().Yaw; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
			UE_LOG(LogCrystal, Log, TEXT("T071   walked up: %s"), *P->InteractBlockForTest(this)); } return true; });
		T->Steps.Add([this](float In) { if (const ACMPuppy* P = ACMPuppy::Get(GetWorld())) { UE_LOG(LogCrystal, Log, TEXT("T071   +%.2f: %s hero %s pup %s"), In, *P->InteractBlockForTest(this), *GetActorLocation().ToCompactString(), *P->GetActorLocation().ToCompactString()); } return In >= 0.6f; });
		T->Steps.Add([this](float) { CMInteract(); UE_LOG(LogCrystal, Log, TEXT("T071   interact target: %s (%s)"), InteractTarget.IsValid() ? *InteractTarget->GetName() : TEXT("none"), ACMPuppy::Get(GetWorld()) ? *ACMPuppy::Get(GetWorld())->InteractBlockForTest(this) : TEXT("-")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, Menu, this](float) {
			T->Check(Menu->IsPupWheelOpen() && !GetWorld()->IsPaused(), FString::Printf(TEXT("it opens again; the game keeps running (paused %d)"), GetWorld()->IsPaused()));
			return true; });
		// Pointing: arrows and WASD, one at a time and diagonals.
		T->Steps.Add([T, Menu](float) {
			auto Hold = [Menu](std::initializer_list<FKey> Ks) { for (const FKey& K : Ks) { Menu->HandleKey(K, IE_Pressed); } const int32 F = Menu->DevWheelFocus(); for (const FKey& K : Ks) { Menu->HandleKey(K, IE_Released); } return F; };
			const int32 U = Hold({ EKeys::W }), R = Hold({ EKeys::Right }), D = Hold({ EKeys::S }), L = Hold({ EKeys::Left }), UR = Hold({ EKeys::Up, EKeys::Right }), DL = Hold({ EKeys::A, EKeys::Down });
			T->Check(U == 0 && R == 2 && D == 3 && L == 5 && UR == 1 && DL == 4, FString::Printf(TEXT("pointing: up %d right %d down %d left %d up-right %d down-left %d"), U, R, D, L, UR, DL));
			return true; });
		// Walking away closes it.
		// (The wheel takes the movement keys, and the puppy follows its own trail, so he is moved 9 m
		// at once, as a knock-back or a respawn would.)
		TSharedRef<FVector> Back = MakeShared<FVector>();
		T->Steps.Add([this, Back](float) { *Back = GetActorLocation(); SetActorLocation(GetActorLocation() + GetFacing().GetSafeNormal2D() * -900.f, false, nullptr, ETeleportType::TeleportPhysics); return true; });
		T->Steps.Add([Menu](float In) { return !Menu->IsPupWheelOpen() || In > 1.f; });
		T->Steps.Add([T, Menu, this, Back](float) { T->Check(!Menu->IsPupWheelOpen(), TEXT("the puppy far away closes it")); SetActorLocation(*Back, false, nullptr, ETeleportType::TeleportPhysics); return true; });
		T->Steps.Add(Wait(1.f));
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([Place](float) { Place(); return true; });
		T->Steps.Add(Wait(0.5f));
		// A hit closes it.
		T->Steps.Add(Open);
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this](float) { Health -= 5.f; return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, Menu, this](float) { T->Check(!Menu->IsPupWheelOpen(), TEXT("losing HP closes it")); Health = MaxHealth; return true; });

		// Every option, twice: first with the Studio's clips, then with none at all.
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const FString Tag = Pass == 0 ? TEXT("clips") : TEXT("no clips");
			T->Steps.Add([this, Pass, GI, Place](float) { CMClips(Pass == 0 ? 1 : 0); Bones = 3; PuppyFood = 3; if (GI) { GI->PupFedUntil = -1.f; } PupStats.SetNeed(ECMPupNeed::Energy, 100.f); Place(); return true; });
			T->Steps.Add(Wait(0.6f));
			// Feed.
			T->Steps.Add(Open);
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add(Pick(3));
			T->Steps.Add(Wait(0.4f));
			T->Steps.Add([this, T, Pup, Tag](float) { const ACMPuppy* P = Pup(); T->Check(P && P->ActivityName() == TEXT("Eat") && PuppyFood == 2, FString::Printf(TEXT("%s: Feed uses one food and it eats (%s, food %d)"), *Tag, P ? *P->ActivityName().ToString() : TEXT("-"), PuppyFood)); return true; });
			T->Steps.Add(WaitIdle(14.f));
			T->Steps.Add([this, T, Pup, Tag](float) { const ACMPuppy* P = Pup(); const FString W = P ? P->CmdBlocked(this, ACMPuppy::ECmd::Feed) : FString(); T->Check(W == TEXT("Not hungry"), FString::Printf(TEXT("%s: then Feed is greyed '%s'"), *Tag, *W)); return true; });
			// Give Bone twice: two different tricks.
			T->Steps.Add(Open);
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add(Pick(4));
			T->Steps.Add(Wait(0.4f));
			TSharedRef<FName> First = MakeShared<FName>();
			T->Steps.Add([this, T, Pup, Tag, First](float) { const ACMPuppy* P = Pup(); *First = P ? P->LastTrick : NAME_None; T->Check(P && P->ActivityName() == TEXT("Trick") && Bones == 2, FString::Printf(TEXT("%s: Give Bone uses a bone, trick %s"), *Tag, *First->ToString())); return true; });
			T->Steps.Add(WaitIdle(20.f));
			T->Steps.Add([Place](float) { Place(); return true; });
			T->Steps.Add(Open);
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add(Pick(4));
			T->Steps.Add(Wait(0.4f));
			T->Steps.Add([this, T, Pup, Tag, First](float) { const ACMPuppy* P = Pup(); T->Check(P && P->LastTrick != *First && Bones == 1, FString::Printf(TEXT("%s: the next bone, another trick (%s after %s)"), *Tag, P ? *P->LastTrick.ToString() : TEXT("-"), *First->ToString())); return true; });
			T->Steps.Add(WaitIdle(20.f));
			// No bones: greyed with its reason, and the wheel stays open.
			T->Steps.Add([this, Place](float) { Bones = 0; Place(); return true; });
			T->Steps.Add(Open);
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add(Pick(4));
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add([T, Menu, Key, Tag](float) { T->Check(Menu->IsPupWheelOpen() && Menu->DevWheelNote() == TEXT("No bones"), FString::Printf(TEXT("%s: no bones greys it ('%s'), the wheel stays"), *Tag, *Menu->DevWheelNote())); Key(EKeys::Escape); return true; });
			// Pet.
			TSharedRef<int32> Hearts = MakeShared<int32>(0);
			T->Steps.Add([Pup, Hearts, Place](float) { Place(); if (const ACMPuppy* P = Pup()) { *Hearts = P->HeartsForTest; } return true; });
			T->Steps.Add(Wait(0.4f));
			T->Steps.Add(Open);
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add(Pick(5));
			T->Steps.Add(Wait(3.5f));
			T->Steps.Add([T, Pup, Hearts, Tag](float) { const ACMPuppy* P = Pup(); T->Check(P && (P->HeartsForTest > *Hearts || P->IsBeingPetted()), FString::Printf(TEXT("%s: Pet pets it (hearts %d -> %d)"), *Tag, *Hearts, P ? P->HeartsForTest : -1)); return true; });
			T->Steps.Add(WaitIdle(8.f));
			// Play: fetch, with a re-throw from the dropped ball; the ball never lands in water.
			TSharedRef<bool> BallWet = MakeShared<bool>(false);
			T->Steps.Add([Pup, Place](float) { Place(); if (ACMPuppy* P = Pup()) { P->ForceGame = TEXT("Fetch"); } return true; });
			T->Steps.Add(Wait(0.4f));
			T->Steps.Add(Open);
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add(Pick(6));
			T->Steps.Add([this, T, Pup, BallWet, Water](float In) -> bool {
				const ACMPuppy* P = Pup();
				if (!P) return true;
				if (P->IsBallOut() && Water(P->BallLocation())) { *BallWet = true; }
				// Lying at his feet, ready to throw again.
				return (P->ActivityName() == TEXT("Fetch") && P->ThrowsForTest >= 1 && P->CanInteract(this) && P->GetInteractVerb().ToString() == TEXT("Throw")) || In > 25.f; });
			T->Steps.Add([this, T, Pup, Tag](float) { const ACMPuppy* P = Pup(); T->Check(P && P->LastGame == TEXT("Fetch") && P->ThrowsForTest >= 1 && P->ActivityName() == TEXT("Fetch"), FString::Printf(TEXT("%s: Play fetch: thrown, fetched, dropped at his feet (throws %d, %s)"), *Tag, P ? P->ThrowsForTest : -1, P ? *P->ActivityName().ToString() : TEXT("-")));
				UE_LOG(LogCrystal, Log, TEXT("T071   before the re-throw: %s"), P ? *P->InteractBlockForTest(this) : TEXT("-"));
				InteractTarget = ACMPuppy::Get(GetWorld()); OnInteract(FInputActionValue(true)); return true; });
			T->Steps.Add(Wait(0.8f));
			T->Steps.Add([T, Pup, Menu, Tag](float) { const ACMPuppy* P = Pup(); T->Check(P && P->ThrowsForTest == 2 && !Menu->IsPupWheelOpen(), FString::Printf(TEXT("%s: Interact on the dropped ball throws again (throws %d)"), *Tag, P ? P->ThrowsForTest : -1)); return true; });
			T->Steps.Add([this, T, Pup, BallWet, Water](float In) -> bool { const ACMPuppy* P = Pup(); if (P && P->IsBallOut() && Water(P->BallLocation())) { *BallWet = true; } return !P || P->ActivityName() == TEXT("None") || In > 40.f || (P->ThrowsForTest >= 2 && P->GetInteractVerb().ToString() == TEXT("Throw") && In > 2.f); });
			T->Steps.Add([this, T, BallWet, Tag](float) { T->Check(!*BallWet, FString::Printf(TEXT("%s: the ball never touches water"), *Tag)); CMWalk(1.f, 0.f, 0.f); return true; });
			// Walking away ends the game.
			T->Steps.Add([Pup](float) { if (ACMPuppy* P = Pup()) { P->SetActorLocation(P->GetActorLocation()); } return true; });
			T->Steps.Add([this](float) { SetActorLocation(GetActorLocation() + FVector(0, 1400, 0), false, nullptr, ETeleportType::TeleportPhysics); return true; });
			T->Steps.Add(Wait(1.f));
			T->Steps.Add([T, Pup, Tag](float) { const ACMPuppy* P = Pup(); T->Check(P && P->ActivityName() != TEXT("Fetch") && !P->IsBallOut(), FString::Printf(TEXT("%s: walking away ends the game (%s)"), *Tag, P ? *P->ActivityName().ToString() : TEXT("-"))); return true; });
			T->Steps.Add([this](float) { CMGoto(38, 60); return true; });
			T->Steps.Add(Wait(1.f));
			// The other games: chase and the tail-chase show, each starting and ending on its own.
			for (const TCHAR* G : { TEXT("Chase"), TEXT("TailShow") })
			{
				T->Steps.Add([Pup, Place, G](float) { Place(); if (ACMPuppy* P = Pup()) { P->ForceGame = G; } return true; });
				T->Steps.Add(Wait(0.4f));
				T->Steps.Add(Open);
				T->Steps.Add(Wait(0.3f));
				T->Steps.Add(Pick(6));
				T->Steps.Add(Wait(0.6f));
				T->Steps.Add([T, Pup, Tag, G](float) { const ACMPuppy* P = Pup(); T->Check(P && P->ActivityName() == FName(G), FString::Printf(TEXT("%s: Play %s starts (%s)"), *Tag, G, P ? *P->ActivityName().ToString() : TEXT("-"))); return true; });
				T->Steps.Add(WaitIdle(30.f));
				T->Steps.Add([T, Pup, Tag, G](float) { const ACMPuppy* P = Pup(); T->Check(P && P->ActivityName() == TEXT("None"), FString::Printf(TEXT("%s: %s ends by itself"), *Tag, G)); return true; });
			}
			// Stay, then Follow.
			T->Steps.Add([Place](float) { Place(); return true; });
			T->Steps.Add(Wait(0.4f));
			T->Steps.Add(Open);
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add(Pick(1));
			TSharedRef<FVector> StaySpot = MakeShared<FVector>();
			T->Steps.Add(Wait(0.5f));
			T->Steps.Add([this, Pup, StaySpot](float) { if (const ACMPuppy* P = Pup()) { *StaySpot = P->GetActorLocation(); } CMWalk(1.f, 0.f, 2.5f); return true; });
			T->Steps.Add(Wait(3.f));
			T->Steps.Add([this, T, Pup, StaySpot, Tag](float) { const ACMPuppy* P = Pup(); const float Moved = P ? FVector::Dist2D(P->GetActorLocation(), *StaySpot) : -1.f;
				T->Check(P && P->GetOrder() == ACMPuppy::EOrder::Stay && Moved < 60.f && PuppyOrder == 1, FString::Printf(TEXT("%s: Stay: it waits while he walks off (moved %.0f cm)"), *Tag, Moved)); return true; });
			T->Steps.Add([this](float) { InteractTarget = ACMPuppy::Get(GetWorld()); if (ACMPuppy* P = ACMPuppy::Get(GetWorld())) { SetActorLocation(P->GetActorLocation() + FVector(-130, 0, 60)); } return true; });
			T->Steps.Add(Wait(0.4f));
			T->Steps.Add(Open);
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add(Pick(0));
			T->Steps.Add(Wait(0.5f));
			T->Steps.Add([T, Pup, Tag](float) { const ACMPuppy* P = Pup(); T->Check(P && P->GetOrder() == ACMPuppy::EOrder::Follow, FString::Printf(TEXT("%s: Follow calls it back"), *Tag)); return true; });
			// Go Home: it trots to its bed by the Hero's House.
			T->Steps.Add(WaitIdle(8.f));
			T->Steps.Add([Place](float) { Place(); return true; });
			T->Steps.Add(Wait(0.4f));
			T->Steps.Add(Open);
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add(Pick(2));
			T->Steps.Add([Pup](float In) { const ACMPuppy* P = Pup(); return !P || P->IsAtHomeSpot() || In > 40.f; });
			T->Steps.Add([T, Pup, Tag](float) { const ACMPuppy* P = Pup(); T->Check(P && P->IsAtHomeSpot(), FString::Printf(TEXT("%s: Go Home: it reaches its bed by the Hero's House"), *Tag)); return true; });
			T->Steps.Add([this, T, Pup, Tag](float) { const ACMPuppy* P = Pup(); const FString W = P ? P->CmdBlocked(this, ACMPuppy::ECmd::Home) : FString();
				T->Check(W == TEXT("Already home"), FString::Printf(TEXT("%s: then Go Home is greyed '%s'"), *Tag, *W)); return true; });
			// Back to following for the next pass.
			T->Steps.Add([this, Pup](float) { if (ACMPuppy* P = Pup()) { SetActorLocation(P->GetActorLocation() + FVector(-130, 0, 60)); } return true; });
			T->Steps.Add(Wait(0.4f));
			T->Steps.Add(Open);
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add(Pick(0));
			T->Steps.Add(Wait(0.5f));
			T->Steps.Add(WaitIdle(10.f));
			T->Steps.Add([this](float) { CMGoto(38, 60); return true; });
			T->Steps.Add(Wait(1.5f));
		}
		T->Steps.Add([this](float) { CMClips(1); return true; });
		// Save and load: the order and the treats, as a map change or a file load carries them.
		T->Steps.Add([this, T](float) {
			FCMHeroState S;
			Bones = 4; PuppyFood = 2; PuppyOrder = 2; SaveState(S);
			Bones = 0; PuppyFood = 0; PuppyOrder = 0; LoadState(S);
			const bool bHome = Bones == 4 && PuppyFood == 2 && PuppyOrder == 2;
			PuppyOrder = 1; SaveState(S); PuppyOrder = 0; LoadState(S);
			const bool bStay = PuppyOrder == 0;
			FCMHeroState Old; Old.Bones = 0; Old.PuppyFood = 0; Old.bPupTreatsGiven = false; LoadState(Old);
			const bool bGift = Bones == 3 && PuppyFood == 3;
			T->Check(bHome && bStay && bGift, FString::Printf(TEXT("save/load: Home and the counts kept %d, Stay comes back as Follow %d, an old save gets 3 + 3 once %d"), bHome, bStay, bGift));
			PuppyOrder = 0; return true; });
		// Fetch near water: throw spots by the shore are never in the water.
		T->Steps.Add([this, T, Area, Water](float) {
			const FCMTileMap& M = Area->GetMap();
			int32 Spots = 0, Wet = 0, Tried = 0;
			for (int32 Y = 2; Y < M.Height - 2 && Tried < 6; Y += 3)
			{
				for (int32 X = 2; X < M.Width - 2 && Tried < 6; X += 3)
				{
					const TCHAR C = M.TerrainAt(X, Y);
					if (C == TEXT('W') || C == TEXT('w') || C == TEXT('E')) continue;
					bool bShore = false;
					for (int32 D = -3; D <= 3 && !bShore; ++D) { const TCHAR N = M.TerrainAt(X + D, Y); const TCHAR N2 = M.TerrainAt(X, Y + D); bShore = N == TEXT('W') || N == TEXT('w') || N2 == TEXT('W') || N2 == TEXT('w'); }
					if (!bShore) continue;
					++Tried;
					CMGoto(X, Y);
					const ACMPuppy* P = ACMPuppy::Get(GetWorld());
					for (int32 K = 0; P && K < 12; ++K) { FVector Sp; if (P->FindThrowSpot(this, Sp)) { ++Spots; Wet += Water(Sp) ? 1 : 0; } }
				}
			}
			T->Check(Tried > 0 && Wet == 0, FString::Printf(TEXT("throw spots by the water: %d shore places, %d spots, %d in water"), Tried, Spots, Wet));
			CMGoto(38, 60);
			return true; });
	}
	else if (Which == 12)
	{
		// --- v0.8.0 fight cover (run in the Meadow): it barks, hides behind a tree or rock or
		// stands off behind him, never between him and the foe, never in water, and comes back after. ---
		auto Pup = [this]() { return ACMPuppy::Get(GetWorld()); };
		auto Water = [Area](const FVector& P) { const FIntPoint Tl = Area->WorldToTile(P); const TCHAR C = Area->GetMap().TerrainAt(Tl.X, Tl.Y); return C == TEXT('W') || C == TEXT('w'); };
		TSharedRef<TWeakObjectPtr<ACMEnemy>> Foe = MakeShared<TWeakObjectPtr<ACMEnemy>>();
		TSharedRef<int32> Round = MakeShared<int32>(0);
		T->Steps.Add([this](float) { Health = MaxHealth = FMath::Max(MaxHealth, 2000.f); PuppyOrder = 0; CMZoom(1); LevelUpHoldUntil = 1e9f; /* the kills level him up; its panel would pause the test */ return true; });
		T->Steps.Add(Wait(1.f));
		for (int32 R = 0; R < 3; ++R)
		{
			T->Steps.Add([this, T, Foe, R, Water](float) -> bool {
				// The R-th enemy (by distance from the arrival); stand 5 m from it.
				TArray<ACMEnemy*> All;
				for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It) { if (!It->IsDead()) { All.Add(*It); } }
				const FVector Me = GetActorLocation();
				All.Sort([Me](const ACMEnemy& A, const ACMEnemy& B) { return FVector::DistSquared(A.GetActorLocation(), Me) < FVector::DistSquared(B.GetActorLocation(), Me); });
				if (!All.IsValidIndex(R)) { T->Check(false, FString::Printf(TEXT("round %d: an enemy to fight"), R)); return true; }
				// The R-th enemy, or the next one along if there is no open ground 3.5-7 m from it.
				ACMEnemy* E = nullptr; FVector To = FVector::ZeroVector;
				bool bPlacedOk = false;
				static const FIntPoint Offs[] = { {-5, 0}, {5, 0}, {0, -5}, {0, 5}, {-4, -3}, {4, 3}, {-4, 3}, {4, -3}, {-6, 0}, {6, 0} };
				for (int32 I = R; I < All.Num() && !bPlacedOk; ++I)
				{
					E = All[I]; To = E->GetActorLocation();
					const FIntPoint ET = GetWorld()->GetAuthGameMode<ACMGameMode>()->GetArea()->WorldToTile(To);
					for (const FIntPoint& O : Offs)
					{
						CMGoto(ET.X + O.X, ET.Y + O.Y);
						const float D = FVector::Dist2D(GetActorLocation(), To);
						// Never a water tile: he would drown and be put back far from the fight.
						if (D > 350.f && D < 720.f && FMath::Abs(GetActorLocation().Z - To.Z) < 160.f && !Water(GetActorLocation())) { bPlacedOk = true; break; }
					}
				}
				*Foe = E;
				UE_LOG(LogCrystal, Log, TEXT("T071   round %d: %s at %.0f cm from %s"), R, bPlacedOk ? TEXT("placed") : TEXT("NOT placed"), FVector::Dist2D(GetActorLocation(), To), *E->GetName());
				BodyYaw = (To - GetActorLocation()).Rotation().Yaw; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
				if (ACMPuppy* Pp = ACMPuppy::Get(GetWorld())) { Pp->SetActorLocation(GetActorLocation() - BodyRoot->GetForwardVector() * 120.f - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight())); }
				return true; });
			T->Steps.Add([Pup, Menu](float In) { if (Menu && Menu->IsOpen()) { Menu->Close(); } const ACMPuppy* P = Pup(); return !P || P->IsFightNear() || In > 6.f; });
			T->Steps.Add([T, Pup, R](float) { const ACMPuppy* P = Pup(); T->Check(P && P->IsFightNear(), FString::Printf(TEXT("round %d: the puppy notices the fight"), R)); return true; });
			T->Steps.Add([Pup](float In) { const ACMPuppy* P = Pup(); return !P || P->IsAtCover() || In > 10.f; });
			T->Steps.Add([this, T, Pup, Foe, R, Water](float) {
				const ACMPuppy* P = Pup();
				const ACMEnemy* E = Foe->Get();
				if (!P || !E) { T->Check(false, FString::Printf(TEXT("round %d: puppy and foe present"), R)); return true; }
				const FVector H = GetActorLocation(), Ep = E->GetActorLocation(), Pp = P->GetActorLocation();
				const FVector HE = (Ep - H).GetSafeNormal2D();
				const float Along = FVector::DotProduct(Pp - H, HE);
				const float Side = FMath::Abs(FVector::CrossProduct(HE, (Pp - H) * FVector(1, 1, 0)).Z); // sideways from the line between them
				const float ToFoe = FVector::Dist2D(Pp, Ep), ToHero = FVector::Dist2D(Pp, H);
				const bool bBetween = Along > 0.f && Along < FVector::Dist2D(H, Ep) && Side < 200.f;
				T->Check(P->IsAtCover() && !bBetween && !Water(Pp) && ToFoe > FVector::Dist2D(H, Ep) * 0.9f,
					FString::Printf(TEXT("round %d: at %s %.0f cm from him, %.0f from the foe (he is %.0f away), along %.0f side %.0f, water %d"),
						R, P->HasCoverSpot() ? TEXT("cover") : TEXT("stand-off"), ToHero, ToFoe, FVector::Dist2D(H, Ep), Along, Side, Water(Pp)));
				// Peeking picture for the first round.
				if (R == 0) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T12") / TEXT("cover_peek.png")), false, false); }
				return true; });
			if (R == 0)
			{
				// A closer look: from behind the puppy, toward the fight, him and the foe beyond.
				T->Steps.Add([this, Pup, Foe](float) { if (ACMPuppy* P = Pup()) { if (const ACMEnemy* E = Foe->Get()) { WatchActor = P; const float ArmYaw = (E->GetActorLocation() - P->GetActorLocation()).Rotation().Yaw + 20.f; WatchYaw = P->GetActorRotation().Yaw + 180.f - ArmYaw; WatchPitch = -24.f; WatchDistance = 520.f; } } return true; });
				T->Steps.Add(Wait(0.5f));
				T->Steps.Add([](float) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T12") / TEXT("cover_close.png")), false, false); return true; });
				T->Steps.Add(Wait(0.3f));
				T->Steps.Add([this](float) { WatchActor = nullptr; return true; });
			}
			T->Steps.Add(Wait(1.5f));
			// Every foe that could keep the fight going (again each frame: one in its hit stun shrugs off a blow).
			T->Steps.Add([this, Pup, Menu](float In) { CMKillNear(3000.f); const ACMPuppy* P = Pup(); if (Menu && Menu->IsOpen()) { Menu->Close(); } // a level-up from the kills pauses the game
				const bool bDone = !P || (In > 1.f && P->ActivityName() != TEXT("Cover") && !P->IsFightNear()) || In > 12.f;
				if (bDone && P && P->IsFightNear()) { for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It) { const float D = FVector::Dist2D(It->GetActorLocation(), GetActorLocation()); if (!It->IsDead() && D < 1500.f) { UE_LOG(LogCrystal, Log, TEXT("T071   still alive: %s at %.0f cm (hidden %d)"), *It->GetName(), D, It->IsHidden() ? 1 : 0); } } }
				return bDone; });
			// It waits 2 s of calm, then comes back to him.
			// v0.8.0 (Matt): it may first bring him the coins the fight left (up to 16 s).
			T->Steps.Add([this, Pup, Menu](float In) { if (Menu && Menu->IsOpen()) { Menu->Close(); } const ACMPuppy* P = Pup();
				if (P && P->IsGathering() && FMath::Fmod(In, 2.f) < 0.05f) { UE_LOG(LogCrystal, Log, TEXT("T071   gathering, %d brought so far"), P->GatheredForTest); }
				return !P || (In > 1.f && P->ActivityName() != TEXT("Cover") && !P->IsGathering() && FVector::Dist2D(P->GetActorLocation(), GetActorLocation()) < 450.f) || In > 24.f; });
			T->Steps.Add([this, T, Pup, R](float) { const ACMPuppy* P = Pup(); const float D = P ? FVector::Dist2D(P->GetActorLocation(), GetActorLocation()) : -1.f;
				T->Check(P && P->ActivityName() != TEXT("Cover") && D < 450.f, FString::Printf(TEXT("round %d: after the fight it comes back (%.0f cm, %s) [%s]"), R, D, P ? *P->ActivityName().ToString() : TEXT("-"), P ? *P->Describe() : TEXT("-"))); return true; });
		}
		// Go Home in the Meadow (out of any fight): it runs off and is away, and Follow brings it back.
		T->Steps.Add([this, Pup, Menu](float In) { CMKillNear(3000.f); if (Menu && Menu->IsOpen()) { Menu->Close(); } const ACMPuppy* P = Pup(); return !P || (!P->IsFightNear() && P->ActivityName() == TEXT("None")) || In > 10.f; });
		T->Steps.Add([this, Pup](float) { if (ACMPuppy* P = Pup()) { P->Command(this, ACMPuppy::ECmd::Home); } return true; });
		T->Steps.Add([this, Pup](float In) { const ACMPuppy* P = Pup(); if (P && FMath::Fmod(In, 1.f) < 0.02f) { UE_LOG(LogCrystal, Log, TEXT("T071   home +%.1f %s | %s"), In, *P->Describe(), *P->InteractBlockForTest(this)); } return !P || P->IsAway() || In > 12.f; });
		T->Steps.Add([T, Pup](float) { const ACMPuppy* P = Pup(); T->Check(P && P->IsAway(), TEXT("meadow: Go Home runs off and fades out")); return true; });
		T->Steps.Add([this](float) { FCMHeroState S; SaveState(S); PuppyOrder = 0; LoadState(S); return true; });
		T->Steps.Add([T, Pup, this](float) { T->Check(PuppyOrder == 2, TEXT("meadow: the Home order survives a trip (saved and loaded)")); return true; });
		T->Steps.Add([this, Pup](float) { if (ACMPuppy* P = Pup()) { P->Command(this, ACMPuppy::ECmd::Follow); } return true; });
		T->Steps.Add(Wait(2.5f));
		T->Steps.Add([this, T, Pup](float) { const ACMPuppy* P = Pup(); T->Check(P && !P->IsAway() && P->GetOrder() == ACMPuppy::EOrder::Follow, TEXT("meadow: Follow brings it back")); return true; });
	}

	else if (Which == 13)
	{
		// --- v0.8.0 puppy pictures (frames, not checks) into Saved/Screenshots/T13: the wheel open,
		// a fetch strip, a trick strip, the puppy at its bed. ---
		TSharedRef<int32> Seq = MakeShared<int32>(0);
		auto Shot = [Seq](const FString& Name) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T13") / FString::Printf(TEXT("%03d_%s.png"), (*Seq)++, *Name)), false, false); };
		auto Pup = [this]() { return ACMPuppy::Get(GetWorld()); };
		auto Place = [this, Pup]() { if (ACMPuppy* P = Pup()) { P->SetActorLocation(GetActorLocation() + GetFacing().GetSafeNormal2D() * 110.f - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight())); } };
		auto Every = [Shot](const FString& Name, int32 N, float Gap) { TSharedRef<int32> Got = MakeShared<int32>(0); return [Shot, Name, N, Gap, Got](float In) -> bool { if (*Got < N && In >= *Got * Gap) { Shot(FString::Printf(TEXT("%s_%d"), *Name, *Got)); ++*Got; } return *Got >= N && In >= N * Gap; }; };
		auto Wedge = [Menu, Key](int32 W) { return [Menu, Key, W](float In) { if (In < 0.05f) { Menu->DevFocus = FName(*FString::Printf(TEXT("Wedge%d"), W)); return false; } if (In < 0.3f) return false; Key(EKeys::Enter); return true; }; };
		auto Open = [this, Menu](float In) {
			// Interact on the puppy; a player whose press did nothing presses again, so retry a few
			// times (logging why it was refused). A press that throws the ball counts as done.
			ACMPuppy* P = ACMPuppy::Get(GetWorld());
			if (Menu->IsPupWheelOpen() || !P) return true;
			if (In > 3.f) { UE_LOG(LogCrystal, Warning, TEXT("T071   the wheel would not open")); return true; }
			if (FMath::Fmod(In, 0.5f) >= 0.02f && In > 0.f) return false;
			const int32 Throws = P->ThrowsForTest;
			InteractTarget = P; OnInteract(FInputActionValue(true));
			if (Menu->IsPupWheelOpen() || P->ThrowsForTest != Throws) return true;
			UE_LOG(LogCrystal, Log, TEXT("T071   Interact refused at +%.1f: %s (menu open %d)"), In, *P->InteractBlockForTest(this), Menu->IsOpen() ? 1 : 0);
			// As a player would: step up to it and face it before pressing again.
			const FVector To = P->GetActorLocation(); FVector D = (To - GetActorLocation()).GetSafeNormal2D(); if (D.IsNearlyZero()) { D = FVector(1, 0, 0); }
			SetActorLocation(FVector(To.X, To.Y, GetActorLocation().Z) - D * 85.f, false, nullptr, ETeleportType::TeleportPhysics);
			BodyYaw = D.Rotation().Yaw; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
			return false; };
		UCMGameInstance* GI = Cast<UCMGameInstance>(GetGameInstance());
		T->Steps.Add([this, GI](float) { Health = MaxHealth = FMath::Max(MaxHealth, 400.f); CMGoto(38, 60); BodyYaw = 60.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); Bones = 5; PuppyFood = 3; PuppyOrder = 0; if (GI) { GI->PupFedUntil = -1.f; } CMZoom(2); return true; });
		T->Steps.Add(Wait(1.5f));
		T->Steps.Add([Place](float) { Place(); return true; });
		T->Steps.Add(Wait(0.8f));
		// The wheel, focus moved round so one wedge is lit, a greyed one shown too.
		T->Steps.Add([this](float) { Bones = 0; return true; });
		T->Steps.Add(Open);
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([Menu](float) { Menu->DevFocus = TEXT("Wedge6"); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add(Every(TEXT("wheel"), 1, 0.2f));
		T->Steps.Add([Menu](float) { Menu->DevFocus = TEXT("Wedge4"); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add(Every(TEXT("wheel_grey"), 1, 0.2f));
		T->Steps.Add([Key, this](float) { Key(EKeys::Escape); Bones = 5; return true; });
		T->Steps.Add(Wait(0.5f));
		// Tricks: a strip each for three bones.
		for (int32 K = 0; K < 3; ++K)
		{
			T->Steps.Add([Place](float) { Place(); return true; });
			T->Steps.Add(Wait(0.4f));
			T->Steps.Add(Open);
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add(Wedge(4));
			T->Steps.Add(Every(FString::Printf(TEXT("trick%d"), K), 8, 0.35f));
			T->Steps.Add([Pup](float In) { const ACMPuppy* P = Pup(); return !P || P->ActivityName() == TEXT("None") || In > 20.f; });
		}
		// Fetch strip.
		T->Steps.Add([Place, Pup](float) { Place(); if (ACMPuppy* P = Pup()) { P->ForceGame = TEXT("Fetch"); } return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this](float) { CMZoom(1); return true; });
		T->Steps.Add(Open);
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add(Wedge(6));
		T->Steps.Add(Every(TEXT("fetch"), 16, 0.4f));
		T->Steps.Add([Pup](float In) { const ACMPuppy* P = Pup(); return !P || P->ActivityName() == TEXT("None") || In > 30.f; });
		// Home: it trots to its bed; a picture there.
		T->Steps.Add([this, Place](float) { CMZoom(2); Place(); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add(Open);
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add(Wedge(2));
		T->Steps.Add([Pup](float In) { const ACMPuppy* P = Pup(); return !P || P->IsAtHomeSpot() || In > 40.f; });
		T->Steps.Add([this, Pup](float) { if (const ACMPuppy* P = Pup()) { const FVector B = P->GetBedSpot(); SetActorLocation(B + FVector(-260.f, -120.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics); BodyYaw = (B - GetActorLocation()).Rotation().Yaw; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); } return true; });
		T->Steps.Add(Wait(4.f));
		T->Steps.Add(Every(TEXT("home"), 3, 1.5f));
		T->Steps.Add([this, T, Pup](float) { if (ACMPuppy* P = Pup()) { P->Command(this, ACMPuppy::ECmd::Follow); } T->Check(true, TEXT("puppy pictures done")); return true; });
	}

	else if (Which == 14)
	{
		// --- Naps: many sleeps and wake-ups with different inputs at different moments; he must end
		// upright, facing the way he was, on his own spot. Then no nap against a wall or on a step,
		// and the arms hold still while he sleeps. ---
		IConsoleVariable* SleepAfter = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Sleep.After"));
		IConsoleVariable* SnugAfter = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Pup.SnuggleAfter"));
		T->Steps.Add([this, SleepAfter, SnugAfter](float) { if (SleepAfter) { SleepAfter->Set(2.f, ECVF_SetByConsole); } if (SnugAfter) { SnugAfter->Set(3.f, ECVF_SetByConsole); }
			Health = MaxHealth = FMath::Max(MaxHealth, 400.f); CMGoto(38, 60); BodyYaw = 60.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); CMZoom(2); return true; });
		T->Steps.Add(Wait(1.5f));
		if (!HasClip(TEXT("Sleeping"))) { T->Steps.Add([T](float) { T->Check(true, TEXT("no Sleeping clip: nap test skipped")); return true; }); }
		else
		{
			static const TCHAR* Inputs[] = { TEXT("move"), TEXT("attack"), TEXT("roll"), TEXT("interact"), TEXT("tool"), TEXT("menu then move"), TEXT("hit") };
			static const TCHAR* Whens[] = { TEXT("dozing off"), TEXT("first second asleep"), TEXT("snuggled") };
			TSharedRef<float> Yaw0 = MakeShared<float>(0.f);
			TSharedRef<FVector> Spot0 = MakeShared<FVector>();
			TSharedRef<float> MaxArmJump = MakeShared<float>(0.f);
			TSharedRef<FQuat> PrevArm = MakeShared<FQuat>(FQuat::Identity);
			TSharedRef<FIntPoint> Open = MakeShared<FIntPoint>(38, 60);
			T->Steps.Add([this, T, Open](float) {
				// An open spot near the plaza where he has room to lie down whichever way he faces.
				for (int32 R = 0; R < 12; ++R) for (int32 DY = -R; DY <= R; ++DY) for (int32 DX = -R; DX <= R; ++DX)
				{
					if (FMath::Max(FMath::Abs(DX), FMath::Abs(DY)) != R) continue;
					CMGoto(38 + DX, 60 + DY);
					bool bAll = true;
					for (int32 K = 0; K < 8 && bAll; ++K) { BodyYaw = K * 45.f; bAll = CanNapHere(); }
					if (bAll) { *Open = FIntPoint(38 + DX, 60 + DY); UE_LOG(LogCrystal, Log, TEXT("T071   nap spot %d,%d"), Open->X, Open->Y); return true; }
				}
				T->Check(false, TEXT("an open spot to nap in"));
				return true; });
			int32 Cycle = 0;
			for (int32 W = 0; W < 3; ++W)
			{
				for (int32 I = 0; I < 7; ++I, ++Cycle)
				{
					const int32 In = (I + W * 3) % 7;
					// Stand still facing a fresh way; wait for the nap to reach the moment.
					T->Steps.Add([this, Cycle, Yaw0, Spot0, Open, SleepAfter](float) { if (SleepAfter) { SleepAfter->Set(2.f, ECVF_SetByConsole); } CMGoto(Open->X, Open->Y); BodyYaw = FRotator::NormalizeAxis(60.f + Cycle * 47.f); BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); return true; });
					T->Steps.Add(Wait(0.4f));
					T->Steps.Add([this, Yaw0, Spot0](float) { *Yaw0 = BodyYaw; *Spot0 = GetActorLocation(); return true; });
					T->Steps.Add([this, W, PrevArm, MaxArmJump](float In) -> bool {
						if (W == 0) return SleepStageForTest() == 1 && In > 0.5f || In > 15.f;
						if (SleepStageForTest() == 2 && ArmR)
						{
							// The arms while asleep: how far ArmR turns from one frame to the next.
							const FQuat Q = ArmR->GetRelativeRotation().Quaternion();
							if (AsleepFor() > 0.3f) { *MaxArmJump = FMath::Max(*MaxArmJump, FMath::RadiansToDegrees(Q.AngularDistance(*PrevArm))); }
							*PrevArm = Q;
						}
						if (W == 1) return (SleepStageForTest() == 2 && AsleepFor() > 0.6f) || In > 15.f;
						const ACMPuppy* P = ACMPuppy::Get(GetWorld());
						return (P && P->IsSnuggling() && AsleepFor() > 7.f) || In > 25.f; });
					T->Steps.Add([this, T, In, W](float Tm) -> bool {
						if (Tm < 0.01f)
						{
							// No dozing off again while the result is looked at.
							if (IConsoleVariable* SA = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Sleep.After"))) { SA->Set(60.f, ECVF_SetByConsole); }
							UE_LOG(LogCrystal, Log, TEXT("T071   nap: wake by %s while %s (stage %d)"), Inputs[In], Whens[W], SleepStageForTest());
							switch (In)
							{
							case 0: InputUp = 1.f; break;
							case 1: OnAttackPressed(FInputActionValue(true)); OnAttackReleased(FInputActionValue(false)); break;
							case 2: OnDodge(FInputActionValue(true)); break;
							case 3: InteractTarget = FindInteractTarget(); OnInteract(FInputActionValue(true)); break;
							case 4: OnSlot(1, true); OnSlot(1, false); break;
							case 5: if (ACMPlayerController* C = Cast<ACMPlayerController>(GetController())) { C->CMMenu(0); } break;
							case 6: { FCMHit H; H.Damage = 1.f; H.Source = this; H.Direction = FVector(1, 0, 0); H.Knockback = 0.f; ReceiveHit(H); break; }
							}
						}
						if (In == 0 && Tm >= 0.3f) { InputUp = 0.f; }
						if (In == 5 && Tm >= 0.5f && Tm < 0.6f) { if (ACMPlayerController* C = Cast<ACMPlayerController>(GetController())) { C->CMCloseMenu(); } InputUp = 1.f; }
						if (In == 5 && Tm >= 0.8f) { InputUp = 0.f; }
						return Tm >= 1.0f; });
					// Up and settled.
					T->Steps.Add([this](float Tm) { return (!IsAsleep() && Tm > 1.2f) || Tm > 5.f; });
					T->Steps.Add([this, T, In, W, Yaw0, Spot0](float) {
						const FRotator Tilt = BodyTiltForTest();
						const FRotator A = GetActorRotation();
						const bool bMoved = In == 0 || In == 2 || In == 5 || In == 6;
						const float Off = FVector::Dist2D(GetActorLocation(), *Spot0);
						const float YawErr = FMath::Abs(FMath::FindDeltaAngleDegrees(*Yaw0, BodyYaw));
						T->Check(!IsAsleep() && FMath::Abs(Tilt.Pitch) < 3.f && FMath::Abs(Tilt.Roll) < 3.f && FMath::Abs(Tilt.Yaw) < 3.f && FMath::IsNearlyZero(A.Pitch, 0.5f) && FMath::IsNearlyZero(A.Roll, 0.5f)
							// Interact wakes him and he turns to what he interacts with (the puppy beside him, say).
							&& (bMoved || (Off < 40.f && (YawErr < 5.f || In == 3))),
							FString::Printf(TEXT("nap: %s while %s -> upright (pitch %.1f roll %.1f, body yaw off %.1f, actor %.1f/%.1f), moved %.0f cm, facing off %.0f"),
								Inputs[In], Whens[W], Tilt.Pitch, Tilt.Roll, Tilt.Yaw, A.Pitch, A.Roll, Off, YawErr));
						InputUp = 0.f; return true; });
					T->Steps.Add(Wait(0.5f));
				}
			}
			T->Steps.Add([T, MaxArmJump](float) { T->Check(*MaxArmJump < 2.f, FString::Printf(TEXT("the right arm holds still while he sleeps (largest frame-to-frame turn %.2f deg)"), *MaxArmJump)); return true; });
			// No nap with something in the way: his back to a wall or cliff, on a step.
			for (int32 Kind = 0; Kind < 2; ++Kind)
			{
				TSharedRef<bool> Found = MakeShared<bool>(false);
				T->Steps.Add([this, T, Kind, Found, Area, SleepAfter](float) {
					if (SleepAfter) { SleepAfter->Set(2.f, ECVF_SetByConsole); }
					const FCMTileMap& M = Area->GetMap();
					for (int32 Y = 3; Y < M.Height - 3 && !*Found; ++Y)
					{
						for (int32 X = 3; X < M.Width - 3 && !*Found; ++X)
						{
							const TCHAR C = M.TerrainAt(X, Y);
							if (C == TEXT('W') || C == TEXT('w') || C == TEXT('E') || C == TEXT('H')) continue;
							const int32 H0 = M.HeightAt(X, Y);
							const int32 Hb = M.HeightAt(X - 1, Y);
							const bool bWant = Kind == 0 ? (Hb >= H0 + 3 || M.TerrainAt(X - 1, Y) == TEXT('H')) : (Hb == H0 + 1 && M.HeightAt(X + 1, Y) == H0);
							if (!bWant || (X * 7 + Y * 3) % 5 != 0) continue;
							CMGoto(X, Y);
							// Back to the -X side, standing near that edge of the tile.
							SetActorLocation(GetActorLocation() - FVector(25.f, 0, 0), false, nullptr, ETeleportType::TeleportPhysics);
							BodyYaw = 0.f; BodyRoot->SetRelativeRotation(FRotator(0, 0, 0));
							*Found = true;
							UE_LOG(LogCrystal, Log, TEXT("T071   nap block test at %d,%d (%s)"), X, Y, Kind == 0 ? TEXT("wall") : TEXT("step"));
						}
					}
					if (!*Found) { T->Check(false, FString::Printf(TEXT("a %s to test against"), Kind == 0 ? TEXT("wall") : TEXT("step"))); }
					return true; });
				T->Steps.Add([this](float Tm) { return IsAsleep() || Tm > 8.f; });
				T->Steps.Add([this, T, Kind, Found](float) { FString Why; const bool bRoom = CanNapHere(&Why);
					if (*Found) { T->Check(!IsAsleep() && !bRoom, FString::Printf(TEXT("no nap with his back to a %s (%s)"), Kind == 0 ? TEXT("wall") : TEXT("step"), *Why)); }
					NudgeAwake(TEXT("test")); return true; });
				T->Steps.Add(Wait(2.5f));
			}
			// Someone standing behind him: no nap either.
			TSharedRef<TWeakObjectPtr<ACMNPC>> Npc = MakeShared<TWeakObjectPtr<ACMNPC>>();
			TSharedRef<FVector> NpcAt = MakeShared<FVector>();
			T->Steps.Add([this, Open, Npc, NpcAt, SleepAfter](float) {
				if (SleepAfter) { SleepAfter->Set(2.f, ECVF_SetByConsole); }
				CMGoto(Open->X, Open->Y); BodyYaw = 0.f; BodyRoot->SetRelativeRotation(FRotator(0, 0, 0));
				for (TActorIterator<ACMNPC> It(GetWorld()); It; ++It) { if (!It->IsHidden()) { *Npc = *It; *NpcAt = It->GetActorLocation(); It->SetActorLocation(GetActorLocation() - FVector(110.f, 0, 0)); break; } }
				return true; });
			T->Steps.Add([this](float Tm) { return IsAsleep() || Tm > 7.f; });
			T->Steps.Add([this, T, Npc, NpcAt](float) { FString Why; const bool bRoom = CanNapHere(&Why);
				T->Check(Npc->IsValid() && !IsAsleep() && !bRoom, FString::Printf(TEXT("no nap with a villager standing behind him (%s)"), *Why));
				if (Npc->IsValid()) { (*Npc)->SetActorLocation(*NpcAt); }
				NudgeAwake(TEXT("test")); return true; });
			T->Steps.Add(Wait(2.5f));
			// And in the open he does nap.
			T->Steps.Add([this, Open, SleepAfter](float) { if (SleepAfter) { SleepAfter->Set(2.f, ECVF_SetByConsole); } CMGoto(Open->X, Open->Y); BodyYaw = 60.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); return true; });
			T->Steps.Add([this](float Tm) { return IsAsleep() || Tm > 10.f; });
			T->Steps.Add([this, T](float) { FString Why; T->Check(IsAsleep(), FString::Printf(TEXT("in the open he naps (%s)"), CanNapHere(&Why) ? TEXT("room") : *Why)); NudgeAwake(TEXT("test")); return true; });
			T->Steps.Add(Wait(2.5f));
		}
		T->Steps.Add([SleepAfter, SnugAfter](float) { if (SleepAfter) { SleepAfter->Set(30.f, ECVF_SetByConsole); } if (SnugAfter) { SnugAfter->Set(10.f, ECVF_SetByConsole); } return true; });
	}
	else if (Which == 17)
	{
		// --- Leafy trees: round crowns of their own that rustle, drop a leaf now and then, and a few
		// more when someone pushes past. Run in the Meadow. ---
		ACMTreeSway* Sway = nullptr;
		for (TActorIterator<ACMTreeSway> It(GetWorld()); It; ++It) { Sway = *It; }
		TSharedRef<FVector> Tree = MakeShared<FVector>(FVector::ZeroVector);
		TSharedRef<FRotator> Rot0 = MakeShared<FRotator>();
		TSharedRef<int32> Brushed0 = MakeShared<int32>(0), Wind0 = MakeShared<int32>(0);
		TWeakObjectPtr<ACMTreeSway> WSway(Sway);
		T->Steps.Add([this, T, WSway, Tree, Wind0](float) {
			T->Check(WSway.IsValid() && WSway->NumBroadleaf() > 20, FString::Printf(TEXT("broadleaf crowns are their own meshes (%d of %d trees)"), WSway.IsValid() ? WSway->NumBroadleaf() : 0, WSway.IsValid() ? WSway->Num() : 0));
			if (!WSway.IsValid() || !WSway->NearestBroadleaf(GetActorLocation(), *Tree)) return true;
			*Wind0 = WSway->LeavesWind;
			// Stand back from it, looking at it.
			const FVector Back = (GetActorLocation() - *Tree).GetSafeNormal2D();
			SetActorLocation(FVector(Tree->X, Tree->Y, GetActorLocation().Z) + (Back.IsNearlyZero() ? FVector(-1, 0, 0) : Back) * 320.f + FVector(0, 0, 200.f), false, nullptr, ETeleportType::TeleportPhysics);
			CMZoom(1);
			return true; });
		T->Steps.Add(Wait(1.0f));
		T->Steps.Add([this, T, WSway, Tree, Rot0](float Tm) {
			// Does the crown move by itself? Sample its turn over a second.
			UProceduralMeshComponent* M = nullptr; float Best = MAX_flt;
			if (WSway.IsValid()) { for (UActorComponent* C : WSway->GetComponents()) { if (UProceduralMeshComponent* P = Cast<UProceduralMeshComponent>(C)) { const float D = FVector::DistSquared2D(P->GetComponentLocation(), *Tree); if (D < Best) { Best = D; M = P; } } } }
			if (!M) { T->Check(false, TEXT("the crown's mesh")); return true; }
			if (Tm < 0.01f)
			{
				*Rot0 = M->GetRelativeRotation();
				const FVector O = M->Bounds.Origin - *Tree;
				UE_LOG(LogCrystal, Log, TEXT("T071   crown pivot %s, bounds centre offset %s, extent %s, hero %s"), *Tree->ToString(), *O.ToString(), *M->Bounds.BoxExtent.ToString(), *(GetActorLocation() - *Tree).ToString());
				return false;
			}
			if (Tm < 0.6f) return false;
			const float Moved = FMath::Abs(M->GetRelativeRotation().Pitch - Rot0->Pitch) + FMath::Abs(M->GetRelativeRotation().Roll - Rot0->Roll) + FMath::Abs(M->GetRelativeRotation().Yaw - Rot0->Yaw);
			T->Check(Moved > 0.05f && Moved < 4.f, FString::Printf(TEXT("the crown rustles a little in the wind (%.2f deg in 0.6 s)"), Moved));
			return true; });
		// Brush past it, close by the trunk, at a run.
		T->Steps.Add([this, WSway, Tree, Brushed0](float) {
			*Brushed0 = WSway.IsValid() ? WSway->LeavesBrushed : 0;
			const FVector Dir(1, 0, 0);
			SetActorLocation(FVector(Tree->X, Tree->Y, GetActorLocation().Z) - Dir * 260.f + FVector(0, 70.f, 150.f), false, nullptr, ETeleportType::TeleportPhysics);
			return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([this](float Tm) {
			GetCharacterMovement()->Velocity = FVector(420.f, 0, GetCharacterMovement()->Velocity.Z);
			AddMovementInput(FVector(1, 0, 0), 1.f);
			if (Tm > 0.35f && Tm < 0.45f) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T17") / TEXT("brush_0.png")), false, false); }
			return Tm > 1.3f; });
		for (int32 K = 1; K <= 3; ++K)
		{
			T->Steps.Add(Wait(0.35f));
			T->Steps.Add([K](float) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T17") / FString::Printf(TEXT("brush_%d.png"), K)), false, false); return true; });
		}
		T->Steps.Add([T, WSway, Brushed0](float) {
			const int32 N = WSway.IsValid() ? WSway->LeavesBrushed - *Brushed0 : 0;
			T->Check(N > 0, FString::Printf(TEXT("brushing past shakes leaves loose (%d times)"), N)); return true; });
		// Leaves fall on their own too: give the wood half a minute.
		T->Steps.Add([WSway, Wind0](float Tm) { return (WSway.IsValid() && WSway->LeavesWind > *Wind0) || Tm > 30.f; });
		T->Steps.Add([T, WSway, Wind0](float) {
			const int32 N = WSway.IsValid() ? WSway->LeavesWind - *Wind0 : 0;
			T->Check(N > 0, FString::Printf(TEXT("a leaf falls on its own now and then (%d so far)"), N)); return true; });
	}
	else if (Which == 18)
	{
		// --- Meadow: the reworked fire: a flame clump with a long trail that, untargeted, flies
		// until it hits a wall (well past the old 10 m), and bursts on an enemy in its path. ---
		TSharedRef<float> Yaw = MakeShared<float>(0.f), Expect = MakeShared<float>(0.f);
		auto ClearRun = [Area](const FVector& From, float Yw) -> float
		{
			const FVector Dir = FRotator(0, Yw, 0).Vector();
			for (float D = 50.f; D < 9000.f; D += 25.f)
			{
				const FVector P = From + Dir * D;
				const FIntPoint Tl = Area->WorldToTile(P);
				const FCMTileMap& M = Area->GetMap();
				if (!M.InBounds(Tl.X, Tl.Y)) return D;
				const TCHAR C = M.TerrainAt(Tl.X, Tl.Y);
				if (C == 'R' || C == 'E' || C == 'O' || C == 'H' || C == 'F' || C == 'C' || C == 'Q' || C == 'M') return D;
				if (Area->TileToWorld(Tl).Z + 30.f > P.Z) return D;
			}
			return 9000.f;
		};
		T->Steps.Add([this](float) { CMGoto(14, 40); MP = MaxMP; CMLockOn(0); return true; });
		T->Steps.Add(Wait(1.0f));
		T->Steps.Add([this, T, Yaw, Expect, ClearRun](float) {
			for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It) { if (FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 6000.f) { It->Destroy(); } }
			// The direction with the longest clear flight that still ends at something solid.
			const FVector From = GetActorLocation() + FVector(0, 0, 10.f);
			float Best = 0.f;
			for (int32 K = 0; K < 16; ++K)
			{
				const float D = ClearRun(From, K * 22.5f);
				if (D > Best && D < 8000.f) { Best = D; *Yaw = K * 22.5f; }
			}
			*Expect = Best;
			UE_LOG(LogCrystal, Log, TEXT("T071   fire: clear run %.0f cm at yaw %.1f"), Best, *Yaw);
			T->Check(Best > 1300.f, FString::Printf(TEXT("a long clear line to fire along (%.0f cm)"), Best));
			ACMProjectile::LastFireEnd.Reset(); ACMProjectile::LastFireTravel = 0.f;
			CMCameraYaw(*Yaw - 90.f); CMZoom(1);
			return true; });
		T->Steps.Add(Wait(0.8f));
		T->Steps.Add([this, Yaw](float) { MP = MaxMP; CMUse(TEXT("Fire"), *Yaw); return true; });
		for (int32 K = 0; K < 4; ++K)
		{
			T->Steps.Add(Wait(K == 0 ? 0.12f : 0.1f));
			T->Steps.Add([K](float) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T18") / FString::Printf(TEXT("fire_%d.png"), K)), false, false); return true; });
		}
		T->Steps.Add([](float Tm) { return !ACMProjectile::LastFireEnd.IsEmpty() || Tm > 10.f; });
		T->Steps.Add([T, Expect](float) {
			const float Tr = ACMProjectile::LastFireTravel;
			T->Check(ACMProjectile::LastFireEnd == TEXT("wall"), FString::Printf(TEXT("untargeted fire flies on until it hits a wall (ended: %s)"), ACMProjectile::LastFireEnd.IsEmpty() ? TEXT("not yet") : *ACMProjectile::LastFireEnd));
			T->Check(Tr > 1100.f && FMath::Abs(Tr - *Expect) < 250.f, FString::Printf(TEXT("it flew %.0f cm, past the old 10 m, to the wall %.0f cm away"), Tr, *Expect));
			return true; });
		// An enemy in its path stops it.
		T->Steps.Add([this, Yaw](float) {
			CMSpawn(TEXT("Slime"), 500.f);
			ACMEnemy* B = nullptr; float Best = 1e9f;
			for (TActorIterator<ACMEnemy> It(GetWorld()); It; ++It) { const float D = FVector::Dist(It->GetActorLocation(), GetActorLocation()); if (!It->IsDead() && D < Best) { Best = D; B = *It; } }
			if (B) { const FVector P = GetActorLocation() + FRotator(0, *Yaw, 0).Vector() * 600.f; B->SetActorLocation(FVector(P.X, P.Y, B->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics); }
			ACMProjectile::LastFireEnd.Reset();
			return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([this, Yaw](float) { MP = MaxMP; CMUse(TEXT("Fire"), *Yaw); return true; });
		T->Steps.Add([](float Tm) { return !ACMProjectile::LastFireEnd.IsEmpty() || Tm > 5.f; });
		T->Steps.Add([T](float) {
			T->Check(ACMProjectile::LastFireEnd == TEXT("enemy"), FString::Printf(TEXT("fire bursts on an enemy in its path (ended: %s after %.0f cm)"), *ACMProjectile::LastFireEnd, ACMProjectile::LastFireTravel));
			return true; });
	}
	else if (Which == 16)
	{
		// --- The Town Layout Editor's file (cm-layout v1), applied to a fresh copy of the town map:
		// a building moved and turned, a lamp deleted, a sign moved with its text, a stale ref
		// skipped, a suggestion read, and a fingerprint from another map file still applies. ---
		T->Steps.Add([T](float) {
			const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("LayoutTest"));
			const FString Json = TEXT(R"({"format":"cm-layout","version":1,"tool":"test","savedAt":"now","region":"Tidewell",
				"baseMap":{"file":"Tidewell.txt","size":[100,100],"fingerprint":"deadbeef"},"frame":{"units":"tile","tileSize_cm":100,"origin":[0,0],"axes":"x east, y south"},
				"changes":[
				 {"op":"move","name":"Home 1","ref":{"section":"props","type":"Building","rect":[40,36,46,40]},"to":{"rect":[80,80,84,86],"turn":90}},
				 {"op":"delete","name":"a lamp","ref":{"section":"spawns","type":"Lamp","tile":[39,55]}},
				 {"op":"move","name":"gate sign","ref":{"section":"spawns","type":"Sign","tile":[72,63]},"also":[{"section":"props","type":"SignText","rect":[72,63,72,63]}],"to":{"tile":[73,63],"turn":45}},
				 {"op":"delete","name":"ghost","ref":{"section":"spawns","type":"Lamp","tile":[1,1]}}],
				"suggestions":[{"id":"s1","label":"Fountain","note":"here?","center":[47.5,60.5],"size":[3,3],"turn":0,"color":"#33aaff"}]})");
			FFileHelper::SaveStringToFile(Json, *(Dir / TEXT("Tidewell.cmlayout.json")));
			IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Layout.ExchangeDir"));
			const FString Was = V->GetString();
			V->Set(*Dir, ECVF_SetByConsole);
			FCMTileMap M0, M; FString Err;
			M0.LoadFromFile(FCMTileMap::MapDataPath(TEXT("Tidewell")), Err); M.LoadFromFile(FCMTileMap::MapDataPath(TEXT("Tidewell")), Err);
			TArray<CMLayout::FSuggestion> Sug;
			const bool bOk = CMLayout::Apply(M, TEXT("Tidewell"), &Sug, true);
			V->Set(*Was, ECVF_SetByConsole);
			T->Check(bOk, TEXT("the layout file is read"));
			auto CountH = [](const FCMTileMap& Mp, FIntPoint A, FIntPoint B) { int32 N = 0; for (int32 Y = A.Y; Y <= B.Y; ++Y) for (int32 X = A.X; X <= B.X; ++X) { N += Mp.TerrainAt(X, Y) == 'H'; } return N; };
			const int32 Old = CountH(M0, { 40, 36 }, { 46, 40 });
			const FCMPropEntry* B = M.Props.FindByPredicate([](const FCMPropEntry& P) { return P.Get(TEXT("name")) == TEXT("Home 1"); });
			T->Check(B && B->Min == FIntPoint(80, 80) && B->Max == FIntPoint(84, 86), TEXT("Home 1's props line has its new, turned rect"));
			T->Check(CountH(M, { 40, 36 }, { 46, 40 }) == 0 && CountH(M, { 80, 80 }, { 84, 86 }) == Old && Old > 0, FString::Printf(TEXT("its footprint moved: %d house tiles at the new place, none left at the old"), CountH(M, { 80, 80 }, { 84, 86 })));
			bool bGround = true; for (int32 Y = 36; Y <= 40; ++Y) for (int32 X = 40; X <= 46; ++X) { const TCHAR C = M.TerrainAt(X, Y); bGround &= C == 'G' || C == 'g' || C == 'T' || C == 'P' || C == 'D' || C == 'S' || C == 'V'; }
			T->Check(bGround, TEXT("the old footprint is ground again"));
			T->Check(!M.Spawns.ContainsByPredicate([](const FCMSpawnEntry& E) { return E.Type == TEXT("Lamp") && E.Tile == FIntPoint(39, 55); }) && M.Spawns.Num() == M0.Spawns.Num() - 1, TEXT("the lamp is deleted (and nothing else)"));
			const FCMSpawnEntry* S = M.Spawns.FindByPredicate([](const FCMSpawnEntry& E) { return E.Type == TEXT("Sign") && E.Tile == FIntPoint(73, 63); });
			T->Check(S && FMath::IsNearlyEqual(S->Turn, 45.f), TEXT("the sign moved one tile east and turned 45"));
			T->Check(M.FindPropAt(TEXT("SignText"), FIntPoint(73, 63)) != nullptr && M.FindPropAt(TEXT("SignText"), FIntPoint(72, 63)) == nullptr, TEXT("its text went with it"));
			T->Check(Sug.Num() == 1 && Sug[0].Label == TEXT("Fountain") && Sug[0].Size == FVector2D(3, 3), TEXT("the suggestion box is read"));
			const TArray<FString>& R = CMLayout::LastReport();
			T->Check(R.ContainsByPredicate([](const FString& L) { return L.Contains(TEXT("skipped 'ghost'")); }), TEXT("a ref that is not in the map is skipped and reported"));
			T->Check(R.ContainsByPredicate([](const FString& L) { return L.StartsWith(TEXT("WARNING")); }), TEXT("a different fingerprint warns but still applies"));
			FString Text; FFileHelper::LoadFileToString(Text, *FCMTileMap::MapDataPath(TEXT("Tidewell")));
			UE_LOG(LogCrystal, Log, TEXT("T071   Tidewell.txt fingerprint %s"), *CMLayout::Fingerprint(Text));
			return true; });
	}
	else if (Which == 15)
	{
		// --- The two background options, through the options screen: they take effect at once and
		// are saved. Ends with both as they were. ---
		UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
		ACMPlayerController* OPC = Cast<ACMPlayerController>(GetController());
		TSharedRef<TPair<bool, bool>> Was = MakeShared<TPair<bool, bool>>(GI->bBackgroundPad, GI->bBackgroundAudio);
		auto PadCvar = []() { const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("Slate.RequireFocusForGamepadInput")); return V ? V->GetInt() : -1; };
		auto Idle = []() { const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("t.IdleWhenNotForeground")); return V ? V->GetInt() : -1; };
		T->Steps.Add([GI](float) { GI->bBackgroundPad = GI->bBackgroundAudio = false; GI->ApplyBackground(); GI->SaveSettings(); return true; });
		T->Steps.Add([T, PadCvar](float) {
			T->Check(PadCvar() == 1 && FApp::GetUnfocusedVolumeMultiplier() == 0.f, FString::Printf(TEXT("both off: pad needs focus (%d), muted behind other windows (%.2f)"), PadCvar(), FApp::GetUnfocusedVolumeMultiplier())); return true; });
		for (int32 K = 0; K < 2; ++K)
		{
			const FName Id = K == 0 ? FName(TEXT("OptBgPad")) : FName(TEXT("OptBgAudio"));
			T->Steps.Add([OPC, Id](float) { OPC->CMOptions(Id); return true; });
			T->Steps.Add(Wait(0.6f));
			T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Enter")); return true; });
			T->Steps.Add(Wait(0.4f));
		}
		T->Steps.Add([T, GI, PadCvar, Idle](float) {
			T->Check(GI->bBackgroundPad && PadCvar() == 0 && Idle() == 0, FString::Printf(TEXT("controller in background: on at once (pad cvar %d, idle %d)"), PadCvar(), Idle()));
			T->Check(GI->bBackgroundAudio && FApp::GetUnfocusedVolumeMultiplier() == 1.f, FString::Printf(TEXT("sound in background: on at once (%.2f)"), FApp::GetUnfocusedVolumeMultiplier()));
			return true; });
		T->Steps.Add([OPC](float) { OPC->CMOptions(TEXT("OptBgPad")); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([](float) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T15") / TEXT("options_background.png")), true, false); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([T, GI](float) {
			GI->bBackgroundPad = GI->bBackgroundAudio = false; GI->LoadSettings();
			T->Check(GI->bBackgroundPad && GI->bBackgroundAudio, TEXT("both on are saved in the settings"));
			GI->bBackgroundAudio = false; GI->ApplyBackground(); GI->SaveSettings(); GI->bBackgroundAudio = true; GI->LoadSettings();
			T->Check(GI->bBackgroundPad && !GI->bBackgroundAudio, TEXT("each is saved on its own (pad on, sound off)"));
			return true; });
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Escape")); return true; });
		T->Steps.Add([GI, Was](float) { GI->bBackgroundPad = Was->Key; GI->bBackgroundAudio = Was->Value; GI->ApplyBackground(); GI->SaveSettings(); return true; });

		// --- v0.7.8: lock-on, HUD display, button prompts and rumble, through the (scrolling) options list. ---
		struct FWas2 { int32 Lock, Hud, Prompt; bool bRumble; };
		TSharedRef<FWas2> W2 = MakeShared<FWas2>(FWas2{ GI->LockOnMode, GI->HudMode, GI->PromptStyle, GI->bRumble });
		auto Shot15 = [](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T15") / FString::Printf(TEXT("%s.png"), Name)), true, false); };
		auto HudOf = [OPC]() { return OPC ? Cast<ACMHUD>(OPC->GetHUD()) : nullptr; };
		T->Steps.Add([GI](float) { GI->LockOnMode = 1; GI->HudMode = 0; GI->PromptStyle = 0; GI->ApplyPromptStyle(); GI->bRumble = true; GI->SaveSettings(); return true; });
		// Lock-on: right steps Auto -> Hold -> Off, left steps back.
		T->Steps.Add([OPC](float) { OPC->CMOptions(TEXT("OptLockOn")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Right")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, GI, Shot15](float) { T->Check(GI->LockOnMode == 2, FString::Printf(TEXT("lock-on: right from Auto gives Hold (%d)"), GI->LockOnMode)); Shot15(TEXT("options_lock_on")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Right")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, GI, OPC](float) { T->Check(GI->LockOnMode == 0, FString::Printf(TEXT("lock-on: then Off (%d)"), GI->LockOnMode)); OPC->CMMenuKey(TEXT("Left")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Left")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, GI](float) { T->Check(GI->LockOnMode == 1, FString::Printf(TEXT("lock-on: left twice goes back to Auto (%d)"), GI->LockOnMode)); return true; });
		// The list scrolls: the last row (resolution) is reachable and shows.
		T->Steps.Add([OPC](float) { OPC->CMOptions(TEXT("OptRes")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([Shot15](float) { Shot15(TEXT("options_scrolled")); return true; });
		T->Steps.Add(Wait(0.5f));
		// Button prompts: PlayStation style everywhere at once, the controller picture in both styles.
		T->Steps.Add([OPC](float) { OPC->CMOptions(TEXT("OptPrompts")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Enter")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, GI, Shot15](float) {
			T->Check(GI->PromptStyle == 1 && UCMUIKit::PromptStyle == 1 && UCMUIKit::StyleLabel(TEXT("LB")) == TEXT("L1"), TEXT("button prompts: PlayStation style takes effect at once (LB shows as L1)"));
			Shot15(TEXT("options_prompts_ps")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([OPC](float) { OPC->CMOptions(TEXT("OptControls")); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Enter")); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([Shot15](float) { Shot15(TEXT("controls_ps")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([GI](float) { GI->PromptStyle = 0; GI->ApplyPromptStyle(); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Shot15](float) { Shot15(TEXT("controls_xbox")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Escape")); return true; });
		T->Steps.Add(Wait(0.3f));
		// Rumble off: the controller's force feedback is turned off.
		T->Steps.Add([OPC](float) { OPC->CMOptions(TEXT("OptRumble")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Enter")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, GI, OPC](float) { T->Check(!GI->bRumble && OPC && !OPC->bForceFeedbackEnabled, FString::Printf(TEXT("controller rumble off: force feedback is off (option %d, pad %d, focus %s)"), GI->bRumble ? 1 : 0, OPC && OPC->bForceFeedbackEnabled ? 1 : 0, OPC && OPC->GetMenu() ? *OPC->GetMenu()->GetFocusForTest().ToString() : TEXT("?"))); return true; });
		// HUD display: Off hides it, On shows it, Dynamic fades it when quiet and brings it back.
		T->Steps.Add([OPC](float) { OPC->CMOptions(TEXT("OptHud")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Right")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, GI, Shot15](float) { T->Check(GI->HudMode == 1, FString::Printf(TEXT("HUD display: right from On gives Off (%d)"), GI->HudMode)); Shot15(TEXT("options_hud")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Escape")); return true; });
		T->Steps.Add(Wait(2.f));
		T->Steps.Add([T, HudOf, Shot15](float) { const ACMHUD* Hd = HudOf(); T->Check(Hd && Hd->GetHudShown() < 0.02f, FString::Printf(TEXT("HUD Off: hidden in play (%.2f)"), Hd ? Hd->GetHudShown() : -1.f)); Shot15(TEXT("hud_off")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([GI](float) { GI->HudMode = 0; return true; });
		T->Steps.Add(Wait(1.f));
		T->Steps.Add([T, HudOf, Shot15](float) { const ACMHUD* Hd = HudOf(); T->Check(Hd && Hd->GetHudShown() > 0.98f, FString::Printf(TEXT("HUD On: shown (%.2f)"), Hd ? Hd->GetHudShown() : -1.f)); Shot15(TEXT("hud_on")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([GI](float) { GI->HudMode = 2; return true; });
		T->Steps.Add(Wait(6.5f));
		T->Steps.Add([T, HudOf, Shot15](float) { const ACMHUD* Hd = HudOf(); T->Check(Hd && Hd->GetHudShown() < 0.2f, FString::Printf(TEXT("HUD Dynamic: faded after a quiet while (%.2f)"), Hd ? Hd->GetHudShown() : -1.f)); Shot15(TEXT("hud_dynamic_faded")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([this](float) { Arrows = FMath::Max(0, Arrows - 1); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([this, T, HudOf, Shot15](float) { const ACMHUD* Hd = HudOf(); T->Check(Hd && Hd->GetHudShown() > 0.9f, FString::Printf(TEXT("HUD Dynamic: back when the arrows change (%.2f)"), Hd ? Hd->GetHudShown() : -1.f)); Shot15(TEXT("hud_dynamic_back")); Arrows += 1; return true; });
		T->Steps.Add(Wait(0.5f));
		// All four are saved.
		T->Steps.Add([T, GI](float) {
			GI->LockOnMode = 2; GI->HudMode = 1; GI->PromptStyle = 1; GI->bRumble = false; GI->SaveSettings();
			GI->LockOnMode = 0; GI->HudMode = 0; GI->PromptStyle = 0; GI->bRumble = true; GI->LoadSettings(); GI->ApplyPromptStyle();
			T->Check(GI->LockOnMode == 2 && GI->HudMode == 1 && GI->PromptStyle == 1 && !GI->bRumble && UCMUIKit::PromptStyle == 1, TEXT("lock-on, HUD display, prompts and rumble are saved"));
			return true; });
		T->Steps.Add([GI, OPC, W2](float) {
			GI->LockOnMode = W2->Lock; GI->HudMode = W2->Hud; GI->PromptStyle = W2->Prompt; GI->bRumble = W2->bRumble; GI->ApplyPromptStyle(); GI->SaveSettings();
			if (OPC) { OPC->bForceFeedbackEnabled = GI->bRumble; }
			return true; });
	}
	else if (Which == 20)
	{
		// --- v0.7.8: photos of every waterfall in this area (for before / after), two zooms each,
		// day; with cm.Test.Night 1 at night. The tag in the file names comes from cm.Test.Tag. ---
		const ACMArea* A = nullptr;
		A = ACMArea::Current(this);
		TArray<FIntPoint> Spots;
		if (A) { Spots = A->GetWaterfallTiles(); }
		UE_LOG(LogCrystal, Log, TEXT("T071   %d waterfalls here"), Spots.Num());
		T->Check(Spots.Num() > 0, FString::Printf(TEXT("waterfalls found: %d"), Spots.Num()));
		const FString Tag = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Test.Tag")) ? IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Test.Tag"))->GetString() : TEXT("now");
		const FString MapTag = A ? A->GetMapName() : TEXT("map");
		for (const FIntPoint& Sp : Spots)
		{
			for (int32 Z : { 0, 1, 2 })
			{
				T->Steps.Add([this, Sp, Z](float) { CMGoto(Sp.X, Sp.Y + (Z == 2 ? 3 : 4)); CameraYaw = -90.f; ZoomLevel = Z; return true; });
				T->Steps.Add(Wait(2.5f));
				if (Z == 2)
				{
					// Frame rate at the closest zoom, looking at the fall.
					T->Steps.Add([this, Sp, Tag](float) { if (ACMPlayerController* PC = Cast<ACMPlayerController>(GetController())) { PC->CMPerf(3.f, FString::Printf(TEXT("fall_%d_%d_%s"), Sp.X, Sp.Y, *Tag)); } return true; });
					T->Steps.Add(Wait(3.6f));
				}
				T->Steps.Add([Sp, Z, Tag, MapTag](float) {
					FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T20") / FString::Printf(TEXT("%s_%d_%d_z%d_%s.png"), *MapTag, Sp.X, Sp.Y, Z, *Tag)), false, false);
					return true; });
				T->Steps.Add(Wait(0.8f));
			}
		}
	}
	else if (Which == 21)
	{
		// --- v0.7.8 (Tidewell): a house opens up only with him inside, stays open however the camera
		// turns; the camera pulls in front of a cliff and eases back out. ---
		ACMArea* A = nullptr;
		A = ACMArea::Current(this);
		if (!A || A->GetHouses().Num() == 0) { T->Check(false, TEXT("no houses here")); }
		else
		{
			// The largest house (most room to look in).
			int32 HI = 0, Best = 0;
			for (int32 I = 0; I < A->GetHouses().Num(); ++I)
			{
				const CMWorld::FHouse& Hs = A->GetHouses()[I];
				const int32 Ar = (Hs.Max.X - Hs.Min.X + 1) * (Hs.Max.Y - Hs.Min.Y + 1);
				if (Ar > Best) { Best = Ar; HI = I; }
			}
			const CMWorld::FHouse Hs = A->GetHouses()[HI];
			const FIntPoint In((Hs.Min.X + Hs.Max.X) / 2, (Hs.Min.Y + Hs.Max.Y) / 2);
			auto Shot21 = [](const FString& N) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T21") / (N + TEXT(".png"))), false, false); };
			// Behind it (north), outside: the roof stays.
			T->Steps.Add([this, Hs](float) { CMGoto((Hs.Min.X + Hs.Max.X) / 2, Hs.Min.Y - 2); CameraYaw = -90.f; ZoomLevel = 1; return true; });
			T->Steps.Add(Wait(1.5f));
			T->Steps.Add([this, T, A, HI, Shot21](float) { T->Check(A->GetHousePieceFade(HI, 0) < 0.01f, FString::Printf(TEXT("behind the house, outside: the roof stays (%.2f); camera tilt %.0f, pull %.2f"), A->GetHousePieceFade(HI, 0), GetCameraLift(), GetCameraPullIn())); Shot21(TEXT("behind_outside")); return true; });
			T->Steps.Add(Wait(0.5f));
			T->Steps.Add([this, In](float) { CMGoto(In.X, In.Y); return true; });
			T->Steps.Add(Wait(1.0f));
			for (const float Yaw : { -90.f, 0.f, 90.f, 180.f, -45.f })
			{
				T->Steps.Add([this, Yaw](float) { CameraYaw = Yaw; return true; });
				T->Steps.Add(Wait(0.9f));
				T->Steps.Add([T, A, HI, Yaw, Shot21](float) {
					T->Check(A->GetHousePieceFade(HI, 0) > 0.99f, FString::Printf(TEXT("inside, camera at %.0f: roof and gables gone (%.2f)"), Yaw, A->GetHousePieceFade(HI, 0)));
					Shot21(FString::Printf(TEXT("inside_yaw_%d"), (int32)Yaw)); return true; });
				T->Steps.Add(Wait(0.4f));
			}
			// Night inside, roof gone.
			T->Steps.Add([this](float) { CameraYaw = -90.f; if (APlayerController* PC = Cast<APlayerController>(GetController())) { PC->ConsoleCommand(TEXT("CMHour 22")); } return true; });
			T->Steps.Add(Wait(2.f));
			T->Steps.Add([Shot21](float) { Shot21(TEXT("inside_night")); return true; });
			T->Steps.Add(Wait(0.5f));
			T->Steps.Add([this](float) { if (APlayerController* PC = Cast<APlayerController>(GetController())) { PC->ConsoleCommand(TEXT("CMHour 12")); } return true; });
			// Out the door: it closes up again.
			T->Steps.Add([this, Hs](float) { CMGoto((Hs.Min.X + Hs.Max.X) / 2, Hs.Door == 1 ? Hs.Min.Y - 2 : Hs.Max.Y + 2); return true; });
			T->Steps.Add(Wait(1.f));
			T->Steps.Add([T, A, HI](float) { T->Check(A->GetHousePieceFade(HI, 0) < 0.01f, FString::Printf(TEXT("outside again: the roof is back (%.2f)"), A->GetHousePieceFade(HI, 0))); return true; });
		}
		// The camera and the cliff by the east waterfall: turned so the cliff is between them.
		T->Steps.Add([this](float) { CMGoto(54, 16); CameraYaw = -90.f; ZoomLevel = 1; return true; });
		T->Steps.Add(Wait(1.5f));
		T->Steps.Add([this, T](float) { T->Check(GetCameraPullIn() > 0.95f, FString::Printf(TEXT("camera south of him, open ground: not pulled in (%.2f)"), GetCameraPullIn())); CameraYaw = 90.f; return true; });
		T->Steps.Add(Wait(1.2f));
		T->Steps.Add([this, T](float) {
			T->Check(GetCameraPullIn() < 0.8f || GetCameraLift() > 5.f, FString::Printf(TEXT("camera turned behind the cliff: tilted up %.0f deg and pulled in to %.2f"), GetCameraLift(), GetCameraPullIn()));
			FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T21") / TEXT("camera_cliff.png")), false, false);
			return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([this](float) { CameraYaw = -90.f; return true; });
		T->Steps.Add(Wait(2.f));
		T->Steps.Add([this, T](float) { T->Check(GetCameraPullIn() > 0.95f && GetCameraLift() < 1.f, FString::Printf(TEXT("turned back: eased out again (%.2f, tilt %.1f)"), GetCameraPullIn(), GetCameraLift())); return true; });
	}
	else if (Which == 22)
	{
		// --- v0.7.8 (Meadow): the puppy's jaw and tongue: the tongue hidden at rest, out with the
		// clips that show it, and Panting after a long run. Pictures into T22. ---
		auto Pup = [this]() { return ACMPuppy::Get(GetWorld()); };
		auto Shot22 = [](const FString& N) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T22") / (N + TEXT(".png"))), false, false); };
		static const FName Jaw(TEXT("Jaw")), Tongue(TEXT("Tongue"));
		T->Steps.Add([this](float) { CMGoto(38, 60); BodyYaw = 60.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); CMZoom(2); return true; });
		T->Steps.Add(Wait(1.5f));
		T->Steps.Add([this, Pup](float) { if (ACMPuppy* P = Pup()) { P->SetActorLocation(GetActorLocation() + GetFacing().GetSafeNormal2D() * 110.f - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight())); P->Command(this, ACMPuppy::ECmd::Stay); WatchActor = P; WatchDistance = 150.f; WatchPitch = -10.f; WatchYaw = 150.f; } return true; });
		T->Steps.Add(Wait(1.5f));
		T->Steps.Add([Pup](float In) { const ACMPuppy* P = Pup(); return !P || P->CurrentReaction().IsNone() || In > 8.f; }); // a growl or a hop first
		// Look at its face: it faces him, the camera in front of its head, a little to one side.
		T->Steps.Add([this, Pup](float) { if (ACMPuppy* P = Pup()) { const float ArmYaw = P->GetHeadYaw() + 180.f + 35.f; WatchYaw = P->GetActorRotation().Yaw + 180.f - ArmYaw; } return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([T, Pup, Shot22](float) { const ACMPuppy* P = Pup(); T->Check(P && P->HasPart(Jaw) && P->HasPart(Tongue), TEXT("the puppy has a Jaw and a Tongue")); T->Check(P && !P->IsPartShown(Tongue), TEXT("at rest the tongue is in")); Shot22(TEXT("rest")); return true; });
		for (const TCHAR* C : { TEXT("Panting"), TEXT("Yawn"), TEXT("BarkAlert") })
		{
			const FString Clip = C;
			T->Steps.Add([Pup, Clip](float) { if (ACMPuppy* P = Pup()) { P->ForceReact(FName(*Clip)); } return true; });
			for (int32 K = 0; K < 4; ++K)
			{
				T->Steps.Add(Wait(Clip == TEXT("Yawn") ? 0.5f : 0.3f));
				T->Steps.Add([T, Pup, Shot22, Clip, K](float) {
					const ACMPuppy* P = Pup();
					if (K == 1 && Clip == TEXT("Panting")) { T->Check(P && P->IsPartShown(Tongue), TEXT("panting: the tongue is out")); }
					if (K == 1 && Clip == TEXT("BarkAlert")) { T->Check(P && !P->IsPartShown(Tongue), TEXT("barking (no tongue track): the tongue stays in")); }
					Shot22(FString::Printf(TEXT("%s_%d"), *Clip, K)); return true; });
			}
			T->Steps.Add(Wait(2.f));
		}
		T->Steps.Add([T, Pup](float) { const ACMPuppy* P = Pup(); T->Check(P && !P->IsPartShown(Tongue), TEXT("clips over: the tongue is in again")); return true; });
		// The jaw held wide open (-40) from three sides, for the pictures.
		for (const float Side : { 0.f, 40.f, -55.f })
		{
			T->Steps.Add([this, Pup, Side](float) {
				IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Pup.JawTest"))->Set(-40.f);
				if (ACMPuppy* P = Pup()) { const float ArmYaw = P->GetHeadYaw() + 180.f + Side; WatchYaw = P->GetActorRotation().Yaw + 180.f - ArmYaw; WatchPitch = -22.f; WatchDistance = 190.f; }
				return true; });
			T->Steps.Add(Wait(0.8f));
			T->Steps.Add([Shot22, Side](float) { Shot22(FString::Printf(TEXT("jaw40_side%d"), (int32)Side)); return true; });
			T->Steps.Add(Wait(0.3f));
		}
		T->Steps.Add([](float) { IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Pup.JawTest"))->Set(0.f); return true; });
		T->Steps.Add(Wait(0.5f));
		// At the game camera's own angles (close zoom looks down 22 degrees, normal 40), in front of
		// the puppy: the mouth held open, shut, then the three clips.
		// Him well off to one side so he is not in the shot.
		T->Steps.Add([this, Pup](float) { if (ACMPuppy* P = Pup()) { SetActorLocation(P->GetActorLocation() + FVector(0.f, 450.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.f), false, nullptr, ETeleportType::TeleportPhysics); } return true; });
		T->Steps.Add(Wait(1.2f));
		for (const int32 Zm : { 2, 1 })
		{
			T->Steps.Add([this, Pup, Zm](float) {
				if (ACMPuppy* P = Pup()) { WatchActor = P; const float ArmYaw = P->GetHeadYaw() + 180.f + 25.f; WatchYaw = P->GetActorRotation().Yaw + 180.f - ArmYaw; WatchPitch = Zm == 2 ? -22.f : -40.f; WatchDistance = Zm == 2 ? 230.f : 330.f; }
				IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Pup.JawTest"))->Set(-40.f); return true; });
			T->Steps.Add(Wait(0.7f));
			T->Steps.Add([Shot22, Zm](float) { Shot22(FString::Printf(TEXT("game_z%d_open"), Zm)); return true; });
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add([](float) { IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Pup.JawTest"))->Set(0.f); return true; });
			T->Steps.Add(Wait(0.4f));
			T->Steps.Add([Shot22, Zm](float) { Shot22(FString::Printf(TEXT("game_z%d_shut"), Zm)); return true; });
			T->Steps.Add(Wait(0.3f));
		}
		for (const TCHAR* C : { TEXT("Yawn"), TEXT("BarkAlert"), TEXT("Panting") })
		{
			const FString Clip = C;
			T->Steps.Add([this, Pup, Clip](float) { if (ACMPuppy* P = Pup()) { const float ArmYaw = P->GetHeadYaw() + 180.f + 25.f; WatchYaw = P->GetActorRotation().Yaw + 180.f - ArmYaw; WatchPitch = -22.f; WatchDistance = 230.f; P->ForceReact(FName(*Clip)); } return true; });
			T->Steps.Add(Wait(Clip == TEXT("Yawn") ? 0.9f : 0.4f));
			T->Steps.Add([Shot22, Clip](float) { Shot22(TEXT("game_") + Clip); return true; });
			T->Steps.Add(Wait(2.f));
		}
		T->Steps.Add([this, Pup](float) { if (ACMPuppy* P = Pup()) { P->Command(this, ACMPuppy::ECmd::Follow); } return true; });
		T->Steps.Add(Wait(1.5f));
		// A long run, then a stop: it pants.
		T->Steps.Add([Pup](float In) { const ACMPuppy* P = Pup(); return !P || P->CurrentReaction().IsNone() || In > 10.f; });
		T->Steps.Add([Pup](float) { if (ACMPuppy* P = Pup()) { P->TestLongRun(30.f); } return true; });
		T->Steps.Add([Pup](float In) { const ACMPuppy* P = Pup(); return !P || P->CurrentReaction() == FName(TEXT("Panting")) || In > 6.f; });
		T->Steps.Add([T, Pup](float) { const ACMPuppy* P = Pup(); T->Check(P && P->CurrentReaction() == FName(TEXT("Panting")), FString::Printf(TEXT("after a long run it pants (%s)"), P ? *P->CurrentReaction().ToString() : TEXT("-"))); return true; });
		T->Steps.Add(Wait(2.f));
		T->Steps.Add([T, Pup](float) { const ACMPuppy* P = Pup(); T->Check(P && P->CurrentReaction() == FName(TEXT("Panting")), TEXT("still panting after 2 s (it loops a while)")); return true; });
		T->Steps.Add(Wait(3.5f));
		T->Steps.Add([this, T, Pup](float) { const ACMPuppy* P = Pup(); T->Check(P && P->CurrentReaction().IsNone(), FString::Printf(TEXT("then back to idle (%s)"), P ? *P->CurrentReaction().ToString() : TEXT("-"))); WatchActor = nullptr; if (ACMPuppy* Q = Pup()) { Q->Command(this, ACMPuppy::ECmd::Follow); } return true; });
	}
	else if (Which == 27)
	{
		// --- The Behemoth's joints in a real fight: a camera on a front knee, then on the neck,
		// a frame every 0.4 s through walking, lunges, bites and roars; its fps; then its death. ---
		auto Shot = [](const FString& N) { IConsoleVariable* Tg = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Test.Tag")); FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T27") / (N + TEXT("_") + (Tg ? Tg->GetString() : FString()) + TEXT(".png"))), false, false); };
		TSharedRef<TWeakObjectPtr<ACMCrystalSnapper>> Boss = MakeShared<TWeakObjectPtr<ACMCrystalSnapper>>();
		TSharedRef<TWeakObjectPtr<ACameraActor>> Cam = MakeShared<TWeakObjectPtr<ACameraActor>>();
		// Joint ranges for the gap check: per joint, the frames where each turn axis (as a rotation
		// vector in the parent's frame) is at its most, the largest turn, and the largest shift.
		struct FJointRec { FTransform Pose[8]; float Score[8] = { -1, -1, -1, -1, -1, -1, -1, -1 }; };
		TSharedRef<TMap<FName, FJointRec>> Recs = MakeShared<TMap<FName, FJointRec>>();
		auto Rec = [Recs, Boss]() {
			const ACMCrystalSnapper* B = Boss->Get();
			if (!B || B->IsDead()) return;
			TArray<TPair<FName, FTransform>> D; B->JointDeltasForTest(D);
			for (const auto& J : D)
			{
				FJointRec& R = Recs->FindOrAdd(J.Key);
				const FVector V = J.Value.GetRotation().ToRotationVector() * (180.f / PI);
				const float S[8] = { V.X, -V.X, V.Y, -V.Y, V.Z, -V.Z, V.Size(), (float)J.Value.GetTranslation().Size() };
				for (int32 K = 0; K < 8; ++K) { if (S[K] > R.Score[K]) { R.Score[K] = S[K]; R.Pose[K] = J.Value; } }
			}
		};
		TSharedRef<FVector> Home = MakeShared<FVector>(FVector::ZeroVector);
		T->Steps.Add([this, T, Boss, Home](float) {
			for (TActorIterator<ACMCrystalSnapper> It(GetWorld()); It; ++It) { *Boss = *It; }
			T->Check(Boss->IsValid(), TEXT("the Snapper is here")); if (Boss->IsValid()) { *Home = (*Boss)->GetActorLocation(); }
			Health = MaxHealth = FMath::Max(MaxHealth, 400.f); LevelUpHoldUntil = 1e9f;
			CMGoto(128, 25); return true; });
		T->Steps.Add(Wait(1.0f));
		// Wake it and keep him in its face so it walks, lunges, bites and roars.
		auto Follow = [this, Boss, Cam, Shot, Rec](int32 What, float Secs) { return [this, Boss, Cam, Shot, What, Secs, Rec](float In) -> bool {
			Health = MaxHealth; Rec();
			ACMCrystalSnapper* B = Boss->Get();
			APlayerController* PC = Cast<APlayerController>(GetController());
			if (!B || !PC) return true;
			const FVector Fw = FRotator(0, B->GetFacingYawForTest(), 0).Vector();
			if (FVector::Dist2D(GetActorLocation(), B->GetActorLocation()) > 700.f || FMath::Fmod(In, 3.f) < 0.02f)
			{
				const FVector To = B->GetActorLocation() + Fw * 430.f;
				SetActorLocation(FVector(To.X, To.Y, GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
			}
			if (!Cam->IsValid()) { FActorSpawnParameters Sp; *Cam = GetWorld()->SpawnActor<ACameraActor>(Sp); if (Cam->IsValid()) { (*Cam)->GetCameraComponent()->SetFieldOfView(40.f); } }
			ACameraActor* C = Cam->Get();
			const USceneComponent* P = What == 0 ? B->KneeForTest(0) : B->NeckForTest(0);
			if (C && P)
			{
				if (PC->GetViewTarget() != C) { PC->SetViewTarget(C); }
				const FVector At = P->Bounds.Origin;
				const FVector Side = FVector::CrossProduct(FVector::UpVector, Fw);
				// The knee from its outer side and a little ahead; the neck from the side and above.
				const FVector Eye = What == 0 ? At - Side * 480.f + Fw * 60.f + FVector(0, 0, 10.f) : At - Side * 700.f + Fw * 150.f + FVector(0, 0, 30.f);
				C->SetActorLocation(Eye); C->SetActorRotation((At - Eye).Rotation());
			}
			static float NextShot = 0.f; if (In < 0.01f) { NextShot = 0.5f; }
			if (In >= NextShot) { NextShot += 0.4f; Shot(FString::Printf(TEXT("%s_%02d"), What == 0 ? TEXT("knee") : (What == 1 ? TEXT("neck") : TEXT("death")), FMath::RoundToInt(In / 0.4f))); }
			return In > Secs; }; };
		T->Steps.Add(Follow(0, 14.f));
		T->Steps.Add(Follow(1, 14.f));
		// The back hip at the top of its step (its leg lifted ~12 voxels into the shell): at the normal
		// game camera, then close up from the side. Mode 0 game camera, 1 close.
		// A joint at its extreme in the fight, beside a neutral moment: at the normal game camera (Mode 0),
		// then close up from the part's outer side (Mode 1). The extreme is a slide (bShift, voxels) or a turn
		// (degrees) past Hi; neutral is below Lo. The left back hip at the top of its step (its leg lifts
		// ~12 voxels into the shell), the head in its bite lunge (~10 voxels), the worst knee bent (~30 deg).
		TSharedRef<FVector> HeadAt = MakeShared<FVector>(FVector::ZeroVector);
		TSharedRef<TArray<TWeakObjectPtr<UPrimitiveComponent>>> Hidden = MakeShared<TArray<TWeakObjectPtr<UPrimitiveComponent>>>();
		auto JointShot = [this, Boss, Cam, Shot, Rec, Home, HeadAt, Hidden](FName Joint, bool bShift, float Hi, float Lo, int32 Mode, FString Tag) { return [this, Boss, Cam, Shot, Rec, Home, HeadAt, Hidden, Joint, bShift, Hi, Lo, Mode, Tag](float In) -> bool {
			Health = MaxHealth; Rec();
			ACMCrystalSnapper* B = Boss->Get();
			APlayerController* PC = Cast<APlayerController>(GetController());
			if (!B || !PC) return true;
			// Close-ups start with it back in the open middle of the meadow (where it slept), clear of trees.
			if (Mode == 1 && In < 0.01f) { B->SetActorLocation(*Home, false, nullptr, ETeleportType::TeleportPhysics); }
			const FVector Fw = FRotator(0, B->GetFacingYawForTest(), 0).Vector();
			const FVector Side = FVector::CrossProduct(FVector::UpVector, Fw);
			if (FVector::Dist2D(GetActorLocation(), B->GetActorLocation()) > 700.f || FMath::Fmod(In, 3.f) < 0.02f)
			{
				const FVector To = B->GetActorLocation() + Fw * 430.f;
				SetActorLocation(FVector(To.X, To.Y, GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
			}
			TArray<TPair<FName, FTransform>> D; B->JointDeltasForTest(D);
			float V = 0.f;
			for (const auto& J : D) { if (J.Key == Joint) { V = bShift ? J.Value.GetTranslation().Size() : FMath::RadiansToDegrees(J.Value.GetRotation().GetAngle()); } }
			if (Mode == 1)
			{
				if (!Cam->IsValid()) { FActorSpawnParameters Sp; *Cam = GetWorld()->SpawnActor<ACameraActor>(Sp); if (Cam->IsValid()) { (*Cam)->GetCameraComponent()->SetFieldOfView(40.f); } }
				ACameraActor* C = Cam->Get();
				TArray<USceneComponent*> Kids; B->GetRootComponent()->GetChildrenComponents(true, Kids);
				USceneComponent* P = nullptr; for (USceneComponent* K : Kids) { if (K && K->GetFName() == Joint) { P = K; } }
				if (C)
				{
					if (PC->GetViewTarget() != C) { PC->SetViewTarget(C); }
					FVector At, Eye;
					if (P)
					{
						const FVector Out = (Joint.ToString().EndsWith(TEXT("R")) ? Side : -Side);
						// The head and hip: where they were at the start (fixed, so the lunge or lift shows); a knee: its middle.
						const bool bFixed = Joint == FName(TEXT("Head")) || Joint == FName(TEXT("HipBL"));
						if (bFixed && In < 0.01f) { *HeadAt = P->Bounds.Origin - B->GetActorLocation(); }
						At = bFixed ? B->GetActorLocation() + *HeadAt : P->Bounds.Origin;
						Eye = At + (Joint == FName(TEXT("Head")) ? -Side * 650.f + Fw * 80.f + FVector(0, 0, 90.f) : Out * 480.f + Fw * 60.f + FVector(0, 0, 10.f));
					}
					else { At = B->GetActorLocation(); Eye = At - Side * 700.f; }
					// Trees, rocks and terrain in the way: hide them for the picture (shown again at the end).
					{
						FCollisionQueryParams Q(TEXT("T27Eye"), true, B); Q.AddIgnoredActor(this);
						for (int32 K = 0; K < 8; ++K)
						{
							FHitResult H;
							if (!GetWorld()->LineTraceSingleByChannel(H, Eye, At, ECC_Visibility, Q) || !H.GetComponent()) break;
							UPrimitiveComponent* HC = H.GetComponent();
							HC->SetVisibility(false); Hidden->Add(HC); Q.AddIgnoredComponent(HC);
						}
					}
					C->SetActorLocation(Eye); C->SetActorRotation((At - Eye).Rotation());
				}
			}
			else if (PC->GetViewTarget() != this) { PC->SetViewTarget(this); }
			static int32 Taken = 0; if (In < 0.01f) { Taken = 0; }
			if (In > 1.f && !(Taken & 1) && V > Hi) { Taken |= 1; Shot(Tag + TEXT("_extreme")); UE_LOG(LogCrystal, Log, TEXT("T071   %s: %s at %.1f %s"), *Tag, *Joint.ToString(), V, bShift ? TEXT("voxels") : TEXT("deg")); }
			if (In > 1.f && (Taken & 1) && !(Taken & 2) && V < Lo) { Taken |= 2; Shot(Tag + TEXT("_neutral")); }
			if (In > 20.f) { UE_LOG(LogCrystal, Log, TEXT("T071   %s: gave up (%d)"), *Tag, Taken); }
			return Taken == 3 || In > 20.f; }; };
		T->Steps.Add(JointShot(TEXT("HipBL"), true, 9.5f, 1.f, 0, TEXT("hip_game")));
		T->Steps.Add(JointShot(TEXT("HipBL"), true, 9.5f, 1.f, 1, TEXT("hip_close")));
		T->Steps.Add(JointShot(TEXT("Head"), true, 8.5f, 1.f, 0, TEXT("head_game")));
		T->Steps.Add(JointShot(TEXT("Head"), true, 8.5f, 1.f, 1, TEXT("head_close")));
		T->Steps.Add(JointShot(TEXT("KneeFR"), false, 24.f, 3.f, 0, TEXT("knee_game")));
		T->Steps.Add(JointShot(TEXT("KneeFR"), false, 24.f, 3.f, 1, TEXT("knee_close")));
		T->Steps.Add([Hidden](float) { for (const TWeakObjectPtr<UPrimitiveComponent>& HC : *Hidden) { if (HC.IsValid()) { HC->SetVisibility(true); } } Hidden->Reset(); return true; });
		T->Steps.Add([this, Cam](float) { if (APlayerController* PC = Cast<APlayerController>(GetController())) { PC->SetViewTarget(this); } return true; });
		T->Steps.Add([this, Boss, Rec](float In) { Health = MaxHealth; Rec(); if (ACMCrystalSnapper* B = Boss->Get()) { if (FVector::Dist2D(GetActorLocation(), B->GetActorLocation()) > 700.f) { const FVector To = B->GetActorLocation() + FRotator(0, B->GetFacingYawForTest(), 0).Vector() * 450.f; SetActorLocation(FVector(To.X, To.Y, GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics); } }
			if (In < 0.01f) { if (ACMPlayerController* PC = Cast<ACMPlayerController>(GetController())) { PC->CMPerf(4.f, TEXT("snapper_joints")); } }
			return In > 4.5f; });
		T->Steps.Add([this](float) { CMKillNear(4000.f, 99999.f); return true; });
		T->Steps.Add([this, Boss, Cam, Shot](float In) -> bool {
			ACMCrystalSnapper* B = Boss->Get();
			APlayerController* PC = Cast<APlayerController>(GetController());
			ACameraActor* C = Cam->Get();
			if (B && PC && C && B->KneeForTest(0))
			{
				if (PC->GetViewTarget() != C) { PC->SetViewTarget(C); }
				const FVector At = B->GetActorLocation();
				const FVector Fw = FRotator(0, B->GetFacingYawForTest(), 0).Vector();
				const FVector Eye = At - FVector::CrossProduct(FVector::UpVector, Fw) * 700.f + FVector(0, 0, 220.f);
				C->SetActorLocation(Eye); C->SetActorRotation((At - Eye).Rotation());
			}
			static float NextShot = 0.f; if (In < 0.01f) { NextShot = 0.2f; }
			if (In >= NextShot) { NextShot += 0.4f; Shot(FString::Printf(TEXT("death_%02d"), FMath::RoundToInt(In / 0.4f))); }
			return In > 4.f; });
		T->Steps.Add([this, T, Cam, Recs](float) { if (APlayerController* PC = Cast<APlayerController>(GetController())) { PC->SetViewTarget(this); } if (Cam->IsValid()) { (*Cam)->Destroy(); } T->Check(true, TEXT("joint pictures taken"));
			// For Tools/model_workshop/joint_gaps.mjs: the poses each joint reached in this fight.
			static const TCHAR* Why[8] = { TEXT("+x turn"), TEXT("-x turn"), TEXT("+y turn"), TEXT("-y turn"), TEXT("+z turn"), TEXT("-z turn"), TEXT("largest turn"), TEXT("largest shift") };
			FString J = TEXT("{\n");
			int32 N = 0;
			for (const auto& It : *Recs)
			{
				J += FString::Printf(TEXT("%s \"%s\": ["), N++ ? TEXT(",\n") : TEXT(""), *It.Key.ToString());
				for (int32 K = 0; K < 8; ++K)
				{
					const FQuat Q = It.Value.Pose[K].GetRotation(); const FVector O = It.Value.Pose[K].GetTranslation();
					J += FString::Printf(TEXT("%s{\"why\": \"%s\", \"q\": [%.6f, %.6f, %.6f, %.6f], \"off\": [%.4f, %.4f, %.4f], \"deg\": %.2f}"), K ? TEXT(", ") : TEXT(""), Why[K], Q.X, Q.Y, Q.Z, Q.W, O.X, O.Y, O.Z, FMath::RadiansToDegrees(Q.GetAngle()));
				}
				J += TEXT("]");
			}
			J += TEXT("\n}\n");
			const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("snapper_joint_ranges.json"));
			FFileHelper::SaveStringToFile(J, *Path);
			UE_LOG(LogCrystal, Log, TEXT("T071   joint ranges for %d joints -> %s"), Recs->Num(), *Path);
			return true; });
	}
	else if (Which == 26)
	{
		// --- The fringe (v0.7.8): three bang bones swaying under every clip, smooth while he runs,
		// slashes, rolls and sleeps; pictures at both zooms, at rest and mid-sway, and close up. ---
		auto Shot = [](const FString& N) { IConsoleVariable* Tg = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Test.Tag")); FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T26") / (N + TEXT("_") + (Tg ? Tg->GetString() : FString()) + TEXT(".png"))), false, false); };
		IConsoleVariable* SleepAfter = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Sleep.After"));
		IConsoleVariable* BScale = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Bangs.Scale"));
		// BangC against Head, as the skinned body draws it (degrees of pitch and roll).
		auto BangAngles = [this](FName B) -> FVector2D {
			if (!SkelBody || SkelBody->GetBoneIndex(B) == INDEX_NONE) return FVector2D::ZeroVector;
			const FTransform H = SkelBody->GetBoneTransformByName(TEXT("Head"), EBoneSpaces::ComponentSpace);
			const FTransform X = SkelBody->GetBoneTransformByName(B, EBoneSpaces::ComponentSpace);
			const FRotator R = (H.GetRotation().Inverse() * X.GetRotation()).Rotator();
			return FVector2D(R.Pitch, R.Roll); };
		T->Steps.Add([this, T, SleepAfter](float) {
			if (SleepAfter) { SleepAfter->Set(60.f, ECVF_SetByConsole); }
			Health = MaxHealth = FMath::Max(MaxHealth, 400.f); CMGoto(38, 60); CMZoom(1);
			int32 NB = 0; for (const FName& N : BangNames) { NB += SkelBody && SkelBody->GetBoneIndex(N) != INDEX_NONE ? 1 : 0; }
			T->Check(BangNames.Num() == 3 && NB == 3, FString::Printf(TEXT("three bang bones in the hero (%d parts, %d bones in %s)"), BangNames.Num(), NB, SkelBody ? *GetNameSafe(SkelBody->GetSkinnedAsset()) : TEXT("no body")));
			return true; });
		T->Steps.Add(Wait(1.0f));
		T->Steps.Add([this, T](float) { T->Check(AnimBangs.Current == TEXT("BangsSway") && AnimBangs.Weight > 0.9f, FString::Printf(TEXT("BangsSway plays on its own layer (%s, weight %.2f)"), *AnimBangs.Current.ToString(), AnimBangs.Weight)); return true; });
		// Phases: standing, running, slashing, rolling, asleep. Smooth: no frame-to-frame kink.
		static const TCHAR* Ph[] = { TEXT("standing"), TEXT("running"), TEXT("slashing"), TEXT("rolling"), TEXT("asleep") };
		for (int32 K = 0; K < 5; ++K)
		{
			TSharedRef<TArray<FVector2D>> Smp = MakeShared<TArray<FVector2D>>();
			T->Steps.Add([this, K, SleepAfter](float) {
				InputUp = InputRight = 0.f;
				if (K == 4) { CMGoto(38, 60); if (SleepAfter) { SleepAfter->Set(1.f, ECVF_SetByConsole); } }
				return true; });
			if (K == 4) { T->Steps.Add([this](float In) { return (SleepStageForTest() == 2 && AsleepFor() > 0.5f) || In > 12.f; }); }
			T->Steps.Add([this, K, Smp, BangAngles](float In) -> bool {
				Health = MaxHealth;
				if (K == 1) { InputUp = 1.f; InputRight = FMath::Sin(In * 1.3f) > 0.f ? 0.4f : -0.4f; }
				if (K == 2 && FMath::Fmod(In, 0.7f) < 0.02f) { OnAttackPressed(FInputActionValue(true)); OnAttackReleased(FInputActionValue(false)); }
				if (K == 3 && FMath::Fmod(In, 0.9f) < 0.02f) { InputUp = 1.f; OnDodge(FInputActionValue(true)); }
				Smp->Add(BangAngles(TEXT("BangC")));
				return In > 3.f; });
			T->Steps.Add([this, T, K, Smp, SleepAfter](float) {
				InputUp = InputRight = 0.f;
				if (K == 4) { if (SleepAfter) { SleepAfter->Set(60.f, ECVF_SetByConsole); } NudgeAwake(TEXT("test")); }
				float Lo = 1e9f, Hi = -1e9f, Kink = 0.f;
				for (int32 I = 0; I < Smp->Num(); ++I)
				{
					Lo = FMath::Min(Lo, (*Smp)[I].X); Hi = FMath::Max(Hi, (*Smp)[I].X);
					if (I >= 2) { Kink = FMath::Max(Kink, (float)(((*Smp)[I] - 2.f * (*Smp)[I - 1] + (*Smp)[I - 2]).GetAbsMax())); }
				}
				T->Check(Hi - Lo > 4.f && Hi - Lo < 20.f && Kink < 1.5f, FString::Printf(TEXT("%s: the fringe sways %.1f..%.1f deg, largest kink %.2f deg (%d frames)"), Ph[K], Lo, Hi, Kink, Smp->Num()));
				return true; });
			T->Steps.Add(Wait(K == 4 ? 3.f : 0.5f));
		}
		// Pictures: the game camera at normal and close zoom, at rest and at the forward extreme.
		auto Freeze = [this, BangAngles](float Want) { return [this, BangAngles, Want](float In) -> bool {
			AnimBangs.Rate = 1.f;
			if (FMath::Abs(BangAngles(TEXT("BangC")).X - Want) < 0.35f || In > 5.f) { AnimBangs.Rate = 0.f; return true; }
			return false; }; };
		for (int32 Z = 1; Z <= 2; ++Z)
		{
			T->Steps.Add([this, Z](float) { CMGoto(38, 60); CMZoom(Z); BodyYaw = FRotator::NormalizeAxis(Camera->GetComponentRotation().Yaw + 180.f); BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); return true; });
			T->Steps.Add(Wait(1.2f));
			T->Steps.Add(Freeze(0.f)); T->Steps.Add(Wait(0.3f));
			T->Steps.Add([Shot, Z](float) { Shot(FString::Printf(TEXT("zoom%d_rest"), Z)); return true; }); T->Steps.Add(Wait(0.3f));
			T->Steps.Add(Freeze(7.6f)); T->Steps.Add(Wait(0.3f)); // the extreme of the Studio's 8 deg sway
			T->Steps.Add([Shot, Z](float) { Shot(FString::Printf(TEXT("zoom%d_sway"), Z)); return true; }); T->Steps.Add(Wait(0.3f));
		}
		// Close up on the face, the swing doubled (8 deg) both ways, and from behind: no hole.
		T->Steps.Add([this, BScale](float) { CMZoom(1); WatchActor = this; WatchYaw = 0.f; WatchPitch = -8.f; WatchDistance = 230.f; if (BScale) { BScale->Set(2.f, ECVF_SetByConsole); } AnimBangs.Rate = 1.f; return true; });
		T->Steps.Add(Wait(1.0f));
		T->Steps.Add(Freeze(7.6f)); T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Shot](float) { Shot(TEXT("face_fwd8")); return true; }); T->Steps.Add(Wait(0.3f));
		T->Steps.Add(Freeze(-7.6f)); T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Shot](float) { Shot(TEXT("face_back8")); return true; }); T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this](float) { WatchYaw = 35.f; WatchPitch = -30.f; return true; }); T->Steps.Add(Wait(0.6f));
		T->Steps.Add(Freeze(7.6f)); T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Shot](float) { Shot(TEXT("above_fwd8")); return true; }); T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this](float) { WatchYaw = 180.f; WatchPitch = -12.f; return true; }); T->Steps.Add(Wait(0.6f));
		T->Steps.Add([Shot](float) { Shot(TEXT("back_of_head")); return true; }); T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, T, BScale](float) { WatchActor = nullptr; AnimBangs.Rate = 1.f; if (BScale) { BScale->Set(1.f, ECVF_SetByConsole); } T->Check(true, TEXT("pictures taken")); return true; });
	}
	else if (Which == 33)
	{
		// --- v0.8.0 (Matt): the puppy's needs and the character card's Puppy page. Needs wear down and
		// come back (petting, food); worn out it goes home and Call waits for rest; the white arrows (Z / C)
		// flip the card; Call brings it back; after a fight it gathers coins and hearts. Pictures in T33. ---
		UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
		ACMPlayerController* OPC = Cast<ACMPlayerController>(GetController());
		auto Pup = [this]() { return ACMPuppy::Get(GetWorld()); };
		auto Shot = [](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T33") / FString::Printf(TEXT("%s.png"), Name)), false, false); };
		auto Need = [this](ECMPupNeed N) { return PupStats.Need(N); };
		TSharedRef<float> Before = MakeShared<float>(0.f);
		TSharedRef<int32> GoldBefore = MakeShared<int32>(0), GatheredBefore = MakeShared<int32>(0);
		auto Place = [this, Pup]() { if (ACMPuppy* P = Pup()) { P->SetActorLocation(GetActorLocation() + GetFacing().GetSafeNormal2D() * 110.f - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight())); } };
		T->Steps.Add([this, GI, Place](float) {
			Health = MaxHealth;
			CMGoto(38, 60); BodyYaw = 60.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
			PuppyOrder = 0; PuppyFood = 3; if (GI) { GI->PupFedUntil = -1.f; }
			SetActivePet(0);
			PupStats = FCMPupState();
			return true; });
		T->Steps.Add(Wait(1.f));
		T->Steps.Add([Place](float) { Place(); return true; });
		T->Steps.Add(Wait(0.8f));
		// Ten minutes of play: each need loses its rate (it is awake and following, not resting).
		T->Steps.Add([this, T, Pup, Need](float) {
			ACMPuppy* P = Pup();
			if (!P) { T->Check(false, TEXT("a puppy")); return true; }
			const float H0 = Need(ECMPupNeed::Hunger), L0 = Need(ECMPupNeed::Love), Pl0 = Need(ECMPupNeed::Play);
			P->SkipNeeds(this, 10.f);
			const float DH = H0 - Need(ECMPupNeed::Hunger), DL = L0 - Need(ECMPupNeed::Love), DP = Pl0 - Need(ECMPupNeed::Play);
			T->Check(FMath::IsNearlyEqual(DH, 12.f, 1.5f) && FMath::IsNearlyEqual(DL, 8.f, 1.5f) && FMath::IsNearlyEqual(DP, 15.f, 1.5f),
				FString::Printf(TEXT("ten minutes: hunger -%.1f (12), love -%.1f (8), playfulness -%.1f (15)"), DH, DL, DP));
			return true; });
		// Petting fills Love, food fills Hunger.
		T->Steps.Add([this, Pup, Before](float) { PupStats.SetNeed(ECMPupNeed::Love, 30.f); *Before = 30.f; if (ACMPuppy* P = Pup()) { P->Command(this, ACMPuppy::ECmd::Pet); } return true; });
		T->Steps.Add([Need](float In) { return Need(ECMPupNeed::Love) >= 30.f + CMPup::PetLove - 1.f || In > 6.f; }); // he may walk over first
		T->Steps.Add([T, Need](float) { T->Check(Need(ECMPupNeed::Love) >= 30.f + CMPup::PetLove - 1.f, FString::Printf(TEXT("a pet: Love 30 -> %.0f"), Need(ECMPupNeed::Love))); return true; });
		T->Steps.Add([this](float In) { return (!IsPettingPup(ACMPuppy::Get(GetWorld())) && In > 1.f) || In > 8.f; });
		T->Steps.Add([this, Pup](float) { PupStats.SetNeed(ECMPupNeed::Hunger, 20.f); if (ACMPuppy* P = Pup()) { P->Command(this, ACMPuppy::ECmd::Feed); } return true; });
		T->Steps.Add([Pup](float In) { const ACMPuppy* P = Pup(); return !P || (In > 1.f && P->ActivityName() != TEXT("Eat")) || In > 14.f; });
		T->Steps.Add([T, Need](float) { T->Check(Need(ECMPupNeed::Hunger) >= 20.f + CMPup::FeedHunger - 2.f, FString::Printf(TEXT("a meal: Hunger 20 -> %.0f"), Need(ECMPupNeed::Hunger))); return true; });
		// The card: Hero page first; C (or the right arrow) to the puppy, Z back.
		T->Steps.Add([OPC, Menu](float) { Menu->DevSetCharPage(0); OPC->CMMenu(UCMMenu::TabEquipment); return true; });
		T->Steps.Add(Wait(0.8f));
		// A screenshot is taken at the end of the frame, so each picture gets a step of its own, with the
		// camera settled, before the next key flips the page.
		T->Steps.Add([Shot](float) { Shot(TEXT("hero_page")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, Menu, Key](float) { T->Check(Menu->DevGetCharPage() == 0, TEXT("the card opens on the hero")); Key(EKeys::C); return true; });
		T->Steps.Add(Wait(1.2f));
		T->Steps.Add([Shot](float) { Shot(TEXT("puppy_page")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, Menu, Key](float) { T->Check(Menu->DevGetCharPage() == 1, TEXT("C flips to the puppy page")); Key(EKeys::Z); return true; });
		T->Steps.Add(Wait(0.3f));
		// v0.8.0 (Matt): the arrows, bottom right, pick the pet: the puppy walks off and round to the back,
		// Felix walks forward to Hiro's side; Felix's stats come out and the pet in the world becomes him.
		TSharedRef<int32> PupLevel = MakeShared<int32>(0);
		T->Steps.Add([this, T, Menu, PupLevel](float) { T->Check(Menu->DevGetCharPage() == 0, TEXT("Z flips back to the hero")); PupStats.Level = 3; *PupLevel = 3; Menu->DevFocus = TEXT("CharNext"); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([Key](float) { Key(EKeys::Enter); return true; });
		T->Steps.Add(Wait(0.9f));
		T->Steps.Add([Shot](float) { Shot(TEXT("pet_swap_walk")); return true; });
		T->Steps.Add(Wait(2.4f));
		T->Steps.Add([Shot](float) { Shot(TEXT("felix_hero_page")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, T, Menu, Key, Pup](float) { const ACMPuppy* P = Pup();
			T->Check(ActivePet == 1 && Menu->DevGetCharPage() == 0 && P && P->GetPetKind() == 1 && PupStats.Level == 1,
				FString::Printf(TEXT("the right arrow picks Felix: active %d, page %d, world pet %s, his level %d"), ActivePet, Menu->DevGetCharPage(), P ? P->PetName() : TEXT("-"), PupStats.Level));
			Key(EKeys::C); return true; });
		T->Steps.Add(Wait(1.2f));
		T->Steps.Add([Shot](float) { Shot(TEXT("felix_page")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Menu](float) { Menu->DevFocus = TEXT("CharPrev"); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([Key](float) { Key(EKeys::Enter); return true; });
		T->Steps.Add(Wait(3.5f));
		T->Steps.Add([this, T, Pup, PupLevel, OPC, Key](float) { const ACMPuppy* P = Pup();
			T->Check(ActivePet == 0 && P && P->GetPetKind() == 0 && PupStats.Level == *PupLevel,
				FString::Printf(TEXT("the left arrow brings the puppy back with its own level (%d, want %d)"), PupStats.Level, *PupLevel));
			OPC->CMMenuKey(TEXT("Escape")); return true; }); // the card stays on the pet's page, where Call shows next
		T->Steps.Add(Wait(0.4f));
		// Worn out: home it goes, and Call waits until it has rested.
		T->Steps.Add([this, Place](float) { Place(); PupStats.SetNeed(ECMPupNeed::Energy, CMPup::TiredBelow - 1.f); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([this, T, Pup](float) { const ACMPuppy* P = Pup();
			T->Check(P && P->GetOrder() == ACMPuppy::EOrder::Home && PupStats.bTiredHome && !P->CallBlocked(this).IsEmpty(),
				FString::Printf(TEXT("worn out it heads home, Call greyed (%s; %s)"), P ? *P->StatusLine() : TEXT("-"), P ? *P->CallBlocked(this) : TEXT("-"))); return true; });
		T->Steps.Add([OPC](float) { OPC->CMMenu(UCMMenu::TabEquipment); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([Menu](float) { Menu->DevFocus = TEXT("PupCall"); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, Menu, Key, Shot](float) { Shot(TEXT("call_greyed")); T->Check(Menu->DevGetFocus() == TEXT("PupCall"), TEXT("Call shows on the puppy page while it is home")); Key(EKeys::Enter); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, T, Pup](float) { const ACMPuppy* P = Pup(); T->Check(P && P->GetOrder() == ACMPuppy::EOrder::Home, TEXT("greyed Call leaves it resting")); PupStats.SetNeed(ECMPupNeed::Energy, CMPup::CallFromEnergy + 5.f); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([Menu, Key, Shot](float) { Shot(TEXT("call_ready")); Menu->DevFocus = TEXT("PupCall"); return true; });
		T->Steps.Add(Wait(0.2f));
		T->Steps.Add([Key](float) { Key(EKeys::Enter); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, T, Pup, OPC](float) { const ACMPuppy* P = Pup();
			T->Check(P && P->GetOrder() == ACMPuppy::EOrder::Follow && !PupStats.bTiredHome, TEXT("rested, Call brings it back")); OPC->CMMenuKey(TEXT("Escape")); return true; });
		T->Steps.Add([this, Pup](float In) { const ACMPuppy* P = Pup(); return !P || (In > 1.f && P->ActivityName() == TEXT("None") && FVector::Dist2D(P->GetActorLocation(), GetActorLocation()) < 450.f) || In > 10.f; });
		// After a fight: coins (and a heart, as he is hurt) left lying about; it brings them to him.
		T->Steps.Add([this, T, Pup, GoldBefore, GatheredBefore](float) {
			ACMPuppy* P = Pup();
			if (P) { *GatheredBefore = P->GatheredForTest; }
			FVector Spot;
			if (!P || !P->FindThrowSpot(this, Spot)) { T->Check(false, TEXT("open ground for the coins")); return true; }
			Health = FMath::Max(1.f, MaxHealth - 10.f);
			*GoldBefore = Gold;
			const FVector Side = FVector::CrossProduct(FVector::UpVector, (Spot - GetActorLocation()).GetSafeNormal2D());
			for (int32 I = 0; I < 3; ++I) { ACMPickup::SpawnPickup(GetWorld(), Spot + Side * (I - 1) * 90.f + FVector(0, 0, 30.f), ECMPickupType::Gold, 5); }
			ACMPickup::SpawnPickup(GetWorld(), Spot + FVector(0, 0, 30.f) - (Spot - GetActorLocation()).GetSafeNormal2D() * 80.f, ECMPickupType::Heart, 4);
			return true; });
		T->Steps.Add(Wait(1.f));
		T->Steps.Add([this, T, Pup](float) { ACMPuppy* P = Pup(); T->Check(P && P->StartGatherForTest(this), TEXT("it sets off for the coins")); return true; });
		T->Steps.Add([Pup, Shot](float In) { const ACMPuppy* P = Pup(); if (FMath::IsNearlyEqual(In, 1.f, 0.03f)) { Shot(TEXT("gathering")); } return !P || (!P->IsGathering() && In > 0.5f) || In > 18.f; });
		T->Steps.Add([this, T, Pup, GoldBefore, GatheredBefore](float) { const ACMPuppy* P = Pup(); const int32 N = P ? P->GatheredForTest - *GatheredBefore : -1;
			T->Check(N >= 4 && Gold >= *GoldBefore + 15, FString::Printf(TEXT("it brought %d of 4 (gold +%d, health %.0f / %.0f)"), N, Gold - *GoldBefore, Health, MaxHealth)); return true; });
		// The puppy-head button (D-pad down / 3): a whistle from a Stay, and from home.
		T->Steps.Add([this, T, Pup](float) { Health = MaxHealth; T->Check(GetBinding(BindDDown) == TEXT("CallPup"), FString::Printf(TEXT("D-pad down holds the puppy call (%s)"), *GetBinding(BindDDown).ToString()));
			if (FindBinding(TEXT("CallPup")) < 0) { BindAbility(TEXT("CallPup"), BindDDown); }
			if (ACMPuppy* P = Pup()) { P->Command(this, ACMPuppy::ECmd::Stay); } return true; });
		T->Steps.Add(Wait(1.5f));
		T->Steps.Add([this](float) { OnSlot(FindBinding(TEXT("CallPup")), true); OnSlot(FindBinding(TEXT("CallPup")), false); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, T, Pup](float) { const ACMPuppy* P = Pup(); T->Check(P && P->GetOrder() == ACMPuppy::EOrder::Follow, TEXT("the puppy button calls it out of a Stay")); return true; });
		T->Steps.Add([this, Pup](float In) { const ACMPuppy* P = Pup(); return !P || (In > 1.f && P->ActivityName() == TEXT("None")) || In > 6.f; });
		T->Steps.Add([this, Pup](float) { if (ACMPuppy* P = Pup()) { P->Command(this, ACMPuppy::ECmd::Home); } return true; });
		T->Steps.Add(Wait(2.f));
		T->Steps.Add([this](float) { OnSlot(FindBinding(TEXT("CallPup")), true); OnSlot(FindBinding(TEXT("CallPup")), false); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, T, Pup](float) { const ACMPuppy* P = Pup(); T->Check(P && P->GetOrder() == ACMPuppy::EOrder::Follow && !P->IsAway(), TEXT("the puppy button calls it back from home")); return true; });
		T->Steps.Add([this, Pup](float In) { const ACMPuppy* P = Pup(); return !P || (In > 1.f && P->ActivityName() == TEXT("None")) || In > 10.f; });
		// With Felix along, the same button whistles him back.
		T->Steps.Add([this, Pup](float) { SetActivePet(1); if (ACMPuppy* P = Pup()) { P->Command(this, ACMPuppy::ECmd::Stay); } return true; });
		T->Steps.Add(Wait(1.5f));
		T->Steps.Add([this](float) { OnSlot(FindBinding(TEXT("CallPup")), true); OnSlot(FindBinding(TEXT("CallPup")), false); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, T, Pup](float) { const ACMPuppy* P = Pup(); T->Check(P && P->GetPetKind() == 1 && P->GetOrder() == ACMPuppy::EOrder::Follow, TEXT("D-pad down calls Felix out of a Stay")); return true; });
		T->Steps.Add([this, Pup](float In) { const ACMPuppy* P = Pup(); return !P || (In > 1.f && P->ActivityName() == TEXT("None")) || In > 6.f; });
		T->Steps.Add([Shot](float) { Shot(TEXT("felix_in_world")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this](float) { SetActivePet(0); Health = MaxHealth; PupStats = FCMPupState(); return true; });
	}
	else if (Which == 31)
	{
		// --- v0.8.0 Options rebuild (Matt): submenus down the left, the panel on the right. A row opens
		// its submenu; Esc steps back to the list; presets and per-setting graphics take effect; the
		// new options save; Save / Load and System show. Pictures in Saved/Screenshots/T31. Ends with
		// every setting as it was. ---
		UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
		ACMPlayerController* OPC = Cast<ACMPlayerController>(GetController());
		UGameUserSettings* GUS = UGameUserSettings::GetGameUserSettings();
		auto Shot = [](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T31") / FString::Printf(TEXT("%s.png"), Name)), true, false); };
		struct FWas { Scalability::FQualityLevels Q; int32 Shake, Text; bool bFps, bMBlur; float Bright, Master; };
		TSharedRef<FWas> Was = MakeShared<FWas>(FWas{ GUS->ScalabilityQuality, GI->CameraShake, GI->TextSpeed, GI->bShowFps, GI->bMotionBlur, GI->Brightness, GI->MasterVolume });
		auto Section = [Menu]() { return Menu->DevGetOptSection(); };
		// Each submenu opens and draws.
		const TCHAR* Probe[UCMMenu::OptSectionCount] = { TEXT("OptLockOn"), TEXT("OptWindow"), TEXT("OptPreset"), TEXT("OptMaster"), TEXT("OptPrompts"), TEXT("OptShake"), TEXT("OptSec6"), TEXT("SysQuit") };
		for (int32 K = 0; K < UCMMenu::OptSectionCount; ++K)
		{
			const FName Id(Probe[K]);
			T->Steps.Add([OPC, Id](float) { OPC->CMOptions(Id); return true; });
			if (K == UCMMenu::SecFiles) { T->Steps.Add([Menu](float) { Menu->DevFocus = TEXT("OptSec6"); return true; }); }
			T->Steps.Add(Wait(0.6f));
			T->Steps.Add([T, Menu, Section, K, Id, Shot](float) {
				if (K == UCMMenu::SecFiles) { Menu->HandleKey(EKeys::Enter, IE_Pressed); Menu->HandleKey(EKeys::Enter, IE_Released); }
				T->Check(Section() == K && Menu->IsOptionsOpen(), FString::Printf(TEXT("options: %s opens submenu %d (shows %d, focus %s)"), *Id.ToString(), K, Section(), *Menu->DevGetFocus().ToString()));
				Shot(*FString::Printf(TEXT("section_%d"), K)); return true; });
			T->Steps.Add(Wait(0.4f));
		}
		// Esc in a panel goes back to the submenu list, not out of the menu.
		T->Steps.Add([OPC](float) { OPC->CMOptions(TEXT("OptShadow")); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Escape")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, Menu](float) { T->Check(Menu->IsOptionsOpen() && Menu->DevGetFocus() == TEXT("OptSec2"), FString::Printf(TEXT("Esc in the Graphics panel focuses the Graphics submenu (%s)"), *Menu->DevGetFocus().ToString())); return true; });
		// Down on the list opens the next submenu.
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Down")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, Section](float) { T->Check(Section() == UCMMenu::SecAudio, FString::Printf(TEXT("Down on the list opens Audio (%d)"), Section())); return true; });
		// Preset: Low, then a per-setting change makes it Custom.
		T->Steps.Add([OPC, GUS](float) { GUS->SetOverallScalabilityLevel(1); OPC->CMOptions(TEXT("OptPreset")); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Left")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([T, GUS, Shot](float) {
			const bool bAllLow = GUS->GetShadowQuality() == 0 && GUS->GetGlobalIlluminationQuality() == 0 && GUS->GetReflectionQuality() == 0 && GUS->GetViewDistanceQuality() == 0 && GUS->GetFoliageQuality() == 0 && GUS->GetTextureQuality() == 0 && GUS->GetPostProcessingQuality() == 0 && GUS->GetShadingQuality() == 0;
			T->Check(bAllLow, FString::Printf(TEXT("preset Low sets every group (shadows %d, GI %d, shading %d)"), GUS->GetShadowQuality(), GUS->GetGlobalIlluminationQuality(), GUS->GetShadingQuality()));
			const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.ShadowQuality"));
			T->Check(V && V->GetInt() == 0, FString::Printf(TEXT("and it is applied (sg.ShadowQuality %d)"), V ? V->GetInt() : -1));
			Shot(TEXT("preset_low")); return true; });
		T->Steps.Add([OPC](float) { OPC->CMOptions(TEXT("OptGI")); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Right")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([T, GUS](float) { T->Check(GUS->GetGlobalIlluminationQuality() == 1 && GUS->GetOverallScalabilityLevel() == -1, FString::Printf(TEXT("GI up one: Medium, and the preset reads Custom (GI %d, overall %d)"), GUS->GetGlobalIlluminationQuality(), GUS->GetOverallScalabilityLevel())); return true; });
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Left")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([OPC](float) { OPC->CMOptions(TEXT("OptPreset")); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([T, Shot](float) { Shot(TEXT("preset_row_low")); T->Check(true, TEXT("preset row picture (should read Low)")); return true; });
		// Camera shake off, text speed, FPS counter, brightness: in effect and saved.
		T->Steps.Add([OPC, GI](float) { GI->CameraShake = 0; GI->bShowFps = false; OPC->CMOptions(TEXT("OptShake")); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Left")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([OPC](float) { OPC->CMOptions(TEXT("OptFps")); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Enter")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([T, GI, Shot](float) {
			T->Check(GI->CameraShake == 2 && GI->CameraShakeScale() == 0.f, FString::Printf(TEXT("camera shake: Left from Full wraps to Off (%d)"), GI->CameraShake));
			T->Check(GI->bShowFps, TEXT("FPS counter on"));
			Shot(TEXT("fps_counter"));
			GI->TextSpeed = 3; GI->Brightness = 0.7f; GI->ApplyGraphics();
			T->Check(ACMGameMode::TypeSpeed > 1000.f && GEngine && FMath::IsNearlyEqual(GEngine->DisplayGamma, 2.4f, 0.01f), FString::Printf(TEXT("text speed Instant and brightness 70 take effect (speed %.0f, gamma %.2f)"), ACMGameMode::TypeSpeed, GEngine ? GEngine->DisplayGamma : 0.f));
			GI->SaveSettings();
			GI->CameraShake = 0; GI->TextSpeed = 1; GI->bShowFps = false; GI->Brightness = 0.5f; GI->LoadSettings();
			T->Check(GI->CameraShake == 2 && GI->TextSpeed == 3 && GI->bShowFps && FMath::IsNearlyEqual(GI->Brightness, 0.7f), TEXT("the new options are saved"));
			return true; });
		// System: About / Credits opens and Esc closes it.
		T->Steps.Add([OPC](float) { OPC->CMOptions(TEXT("SysCredits")); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Enter")); return true; });
		T->Steps.Add(Wait(0.6f));
		T->Steps.Add([T, Menu, Shot](float) { T->Check(Menu->DevGetFocus() == TEXT("CredBack"), FString::Printf(TEXT("About / Credits opens (focus %s)"), *Menu->DevGetFocus().ToString())); Shot(TEXT("credits")); return true; });
		T->Steps.Add([OPC](float) { OPC->CMMenuKey(TEXT("Escape")); return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([T, Menu](float) { T->Check(Menu->DevGetFocus() == TEXT("SysCredits") && Menu->IsOptionsOpen(), FString::Printf(TEXT("Esc closes the credits (focus %s)"), *Menu->DevGetFocus().ToString())); return true; });
		// Put everything back.
		T->Steps.Add([GI, GUS, Was, Menu](float) {
			GUS->ScalabilityQuality = Was->Q; // every group as it was
			GUS->ApplyNonResolutionSettings(); GUS->SaveSettings();
			GI->CameraShake = Was->Shake; GI->TextSpeed = Was->Text; GI->bShowFps = Was->bFps; GI->bMotionBlur = Was->bMBlur; GI->Brightness = Was->Bright; GI->MasterVolume = Was->Master;
			GI->ApplyGraphics(); GI->SaveSettings();
			Menu->Close();
			return true; });
	}
	else if (Which == 30)
	{
		// --- v0.7.8 L3 / R run toggle: on, off, cleared when the stick rests, a roll keeps it, lock-on
		// strafes at the usual pace, a pause (a menu) clears it. Speeds measured on flat ground. ---
		TSharedRef<TArray<float>> Sp = MakeShared<TArray<float>>();
		auto Measure = [this, Sp](float In, float Dur) -> bool { InputUp = 1.f; InputRight = 0.f; if (In > 0.8f) { Sp->Add(GetVelocity().Size2D()); } return In > Dur; };
		auto Avg = [Sp]() { float A = 0.f; for (float V : *Sp) { A += V; } const float R = Sp->Num() ? A / Sp->Num() : 0.f; Sp->Reset(); return R; };
		TSharedRef<float> WalkV = MakeShared<float>(0.f);
		T->Steps.Add([this](float) { Health = MaxHealth = FMath::Max(MaxHealth, 400.f); CMGoto(38, 60); CMZoom(1); bRunToggle = false; return true; });
		T->Steps.Add(Wait(1.f));
		T->Steps.Add([Measure](float In) { return Measure(In, 1.6f); });
		T->Steps.Add([this, T, Avg, WalkV](float) { *WalkV = Avg(); T->Check(*WalkV > 400.f, FString::Printf(TEXT("full stick, walking: %.0f cm/s"), *WalkV)); OnRunToggle(FInputActionValue(true)); T->Check(IsRunning(), TEXT("L3 turns running on")); return true; });
		T->Steps.Add([Measure](float In) { return Measure(In, 1.6f); });
		T->Steps.Add([this, T, Avg, WalkV](float) { const float V = Avg(); T->Check(V > *WalkV * 1.3f && IsRunning(), FString::Printf(TEXT("running: %.0f cm/s (%.2fx)"), V, V / FMath::Max(1.f, *WalkV))); OnRunToggle(FInputActionValue(true)); T->Check(!IsRunning(), TEXT("L3 again turns it off")); return true; });
		T->Steps.Add([Measure](float In) { return Measure(In, 1.6f); });
		T->Steps.Add([this, T, Avg, WalkV](float) { const float V = Avg(); T->Check(FMath::Abs(V - *WalkV) < 40.f, FString::Printf(TEXT("back to walking: %.0f cm/s"), V)); OnRunToggle(FInputActionValue(true)); return true; });
		// Let go of the stick: it clears.
		T->Steps.Add([this](float In) { InputUp = 0.f; return In > 0.7f; });
		T->Steps.Add([this, T](float) { T->Check(!IsRunning(), TEXT("letting go of the stick for a moment turns running off")); OnRunToggle(FInputActionValue(true)); return true; });
		// A roll mid-run.
		TSharedRef<bool> Rolled = MakeShared<bool>(false);
		T->Steps.Add([this, Rolled](float In) { InputUp = 1.f; if (In > 0.6f && !*Rolled) { *Rolled = true; OnDodge(FInputActionValue(true)); } return In > 2.4f; });
		T->Steps.Add([this, T, Rolled](float) { T->Check(*Rolled && IsRunning() && RunSpeedNow() > WalkSpeed * 1.3f, TEXT("a roll mid-run: he is still running after it")); return true; });
		// Lock-on: strafes at the usual pace, running resumes after.
		T->Steps.Add([this, T](float) {
			ACMPuppy* Pup = ACMPuppy::Get(GetWorld());
			LockTarget = Pup;
			T->Check(Pup && FMath::IsNearlyEqual(RunSpeedNow(), WalkSpeed), FString::Printf(TEXT("locked on: the usual pace (%.0f), running still on: %d"), RunSpeedNow(), IsRunning() ? 1 : 0));
			LockTarget = nullptr; return true; });
		// A pause (the menu): running is off after it.
		T->Steps.Add([this](float) {
			UGameplayStatics::SetGamePaused(this, true);
			TWeakObjectPtr<ACMHero> Me = this; const double At = FPlatformTime::Seconds();
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Me, At](float) { if (FPlatformTime::Seconds() - At < 0.6) return true; if (Me.IsValid()) { UGameplayStatics::SetGamePaused(Me.Get(), false); } return false; }));
			return true; });
		T->Steps.Add([this](float In) { InputUp = 1.f; return !UGameplayStatics::IsGamePaused(this) && In > 0.05f; });
		T->Steps.Add([this](float In) { InputUp = 1.f; return In > 0.3f; });
		T->Steps.Add([this, T](float) { T->Check(!IsRunning(), TEXT("after a pause (a menu) he walks")); InputUp = 0.f; return true; });
	}
	else if (Which == 29)
	{
		// --- v0.7.8 boss title card (Matt's art): walk up to the Snapper, and through its wake-up
		// scene follow the card: it fades in, holds, fades out on time; a key fades it out early
		// (tag contains "skip"; the key still reaches the game); HUD Off ("hudoff") still shows it;
		// the fight starts as before. Pictures at full card, in the tag. ---
		TSharedRef<TWeakObjectPtr<ACMEnemy>> Boss = MakeShared<TWeakObjectPtr<ACMEnemy>>();
		IConsoleVariable* Tg = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Test.Tag"));
		const FString Tag = Tg ? Tg->GetString() : FString();
		struct FCardRec { double Start = -1, Full = -1, End = -1, Skip = -1, Unlock = -1, PrevFull = -1; bool bShot = false; float FullDur = 0.f; int32 ExitShots = 0; };
		TSharedRef<FCardRec> R = MakeShared<FCardRec>();
		T->Steps.Add([this, T, Boss, Tag](float) {
			for (TActorIterator<ACMCrystalSnapper> It(GetWorld()); It; ++It) { *Boss = *It; }
			T->Check(Boss->IsValid(), TEXT("the Snapper is asleep in its clearing"));
			if (Tag.Contains(TEXT("hudoff"))) { if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->HudMode = 1; } }
			Health = MaxHealth = FMath::Max(MaxHealth, 400.f);
			CMGoto(128, 25); return true; });
		T->Steps.Add(Wait(1.f));
		auto Sample = [this, R, Tag]()
		{
			ACMGameMode* G = GetWorld()->GetAuthGameMode<ACMGameMode>();
			const double Now = GetWorld()->GetRealTimeSeconds();
			const float A = G ? G->GetTitleCardAlpha() : -1.f;
			if (A >= 0.f && R->Start < 0) { R->Start = Now; }
			if (A >= 0.99f) { if (R->Full < 0) { R->Full = Now; } if (R->PrevFull >= 0) { R->FullDur += (float)(Now - R->PrevFull); } R->PrevFull = Now; } else { R->PrevFull = -1; }
			if (R->Start >= 0 && A < 0.f && R->End < 0) { R->End = Now; }
			if (A >= 0.99f && !R->bShot && Now - R->Full > 0.5) { R->bShot = true; FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T29") / (TEXT("card_") + Tag + TEXT(".png"))), false, false); }
			if (Tag.Contains(TEXT("skip")) && R->Skip < 0 && R->Full >= 0 && Now - R->Full > 0.8)
			{
				R->Skip = Now;
				FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(EKeys::LeftShift, FModifierKeysState(), 0, false, 0, 0));
				FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(EKeys::LeftShift, FModifierKeysState(), 0, false, 0, 0));
			}
			if (R->Start >= 0 && R->Unlock < 0 && !bCutsceneLock) { R->Unlock = Now; }
			// The exit, in four pictures.
			const float Ex = G ? G->GetTitleCardExit() : 0.f;
			static const float Marks[4] = { 0.15f, 0.4f, 0.65f, 0.88f };
			for (int32 K = 0; K < 4; ++K)
			{
				if (Ex >= Marks[K] && !(R->ExitShots & (1 << K)))
				{
					R->ExitShots |= 1 << K;
					FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T29") / FString::Printf(TEXT("exit%d_%s.png"), K, *Tag)), false, false);
					break;
				}
			}
		};
		T->Steps.Add([this, Boss, R, Sample](float In) -> bool {
			Sample();
			if (!Boss->IsValid()) return true;
			const FVector D = (*Boss)->GetActorLocation() - GetActorLocation();
			InputRight = 0.f; InputUp = D.Size2D() > 700.f && R->Start < 0 ? 1.f : 0.f;
			return D.Size2D() <= 700.f || R->Start >= 0 || In > 12.f; });
		T->Steps.Add([this, R, Sample](float In) -> bool {
			InputUp = 0.f; Health = MaxHealth; Sample();
			return (R->End >= 0 && R->Unlock >= 0) || In > 25.f; });
		T->Steps.Add([this, T, R, Tag](float) {
			const bool bSkip = Tag.Contains(TEXT("skip"));
			T->Check(R->Start >= 0, TEXT("the boss card shows (not the plain name)"));
			T->Check(R->Full >= 0 && R->Full - R->Start < 1.2, FString::Printf(TEXT("it fades in, fully shown %.2f s after it starts"), R->Full - R->Start));
			if (bSkip) { T->Check(R->Skip >= 0 && R->End - R->Skip < 0.6, FString::Printf(TEXT("a key sends it away: gone %.2f s after the press"), R->End - R->Skip)); }
			else
			{
				const FCMBossCard* C = FCMBossCard::Find(TEXT("BehemothSnapper"));
				const float Hold = C ? C->Hold : 0.f, Tot = C ? C->Total() : 0.f;
				T->Check(R->FullDur > Hold - 0.3f && FMath::Abs(R->End - R->Start - Tot) < 0.25, FString::Printf(TEXT("it holds %.2f s and is gone %.2f s after it starts (fade in %.2f + hold %.2f + fade out %.2f)"), R->FullDur, R->End - R->Start, C ? C->FadeIn : 0.f, Hold, C ? C->FadeOut : 0.f));
			}
			T->Check(R->Unlock >= 0, FString::Printf(TEXT("the fight starts: control comes back %.2f s after the card starts"), R->Unlock - R->Start));
			if (UCMGameInstance* GI = GetGameInstance<UCMGameInstance>()) { GI->HudMode = 0; }
			return true; });
		T->Steps.Add([this, T, Boss](float In) -> bool {
			Health = MaxHealth;
			if (In < 0.1f) { CMKillNear(4000.f, 99999.f); }
			if (Boss->IsValid() && !(*Boss)->IsDead()) { if (FMath::Fmod(In, 1.f) < 0.06f) { CMKillNear(4000.f, 99999.f); } return In > 10.f; }
			T->Check(true, TEXT("beat the Snapper")); return true; });
	}
	else if (Which == 28)
	{
		// --- The crown hair (v0.7.8, Matt: "super jiggly like jello"): its spring's tilt every frame
		// while he runs, stops dead, rolls and slashes. Worst frame-to-frame change, largest tilt, and how
		// long it takes to settle (under 1 degree for good) after a sudden stop; game camera pictures
		// mid-run and just after the stop. ---
		auto Shot = [](const FString& N) { IConsoleVariable* Tg = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Test.Tag")); FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T28") / (N + TEXT("_") + (Tg ? Tg->GetString() : FString()) + TEXT(".png"))), false, false); };
		IConsoleVariable* SleepAfter = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Sleep.After"));
		auto Tilt = [this]() { return SkelBody ? SkelBody->SpringTiltDegForTest(TEXT("Hair")) : 0.f; };
		struct FHairRec { float Prev = -1.f, Worst = 0.f, Most = 0.f, LastOver = 0.f; int32 N = 0; };
		TSharedRef<FHairRec> R = MakeShared<FHairRec>();
		auto Sample = [R, Tilt](float In) { const float A = Tilt(); if (R->Prev >= 0.f) { R->Worst = FMath::Max(R->Worst, FMath::Abs(A - R->Prev)); } R->Prev = A; R->Most = FMath::Max(R->Most, A); if (A > 1.f) { R->LastOver = In; } ++R->N; };
		T->Steps.Add([this, SleepAfter](float) {
			if (SleepAfter) { SleepAfter->Set(60.f, ECVF_SetByConsole); }
			Health = MaxHealth = FMath::Max(MaxHealth, 400.f); CMGoto(38, 60); CMZoom(1);
			BodyYaw = FRotator::NormalizeAxis(Camera->GetComponentRotation().Yaw - 90.f); BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
			InputUp = InputRight = 0.f; return true; });
		T->Steps.Add(Wait(1.5f));
		for (int32 Rep = 0; Rep < 2; ++Rep)
		{
			// Run across the screen, then stop dead.
			T->Steps.Add([this, R, Sample, Shot, Rep](float In) -> bool {
				Health = MaxHealth; InputUp = 0.f; InputRight = Rep == 0 ? 1.f : -1.f;
				if (In < 0.01f) { *R = FHairRec(); }
				Sample(In);
				static bool bShot = false; if (In < 0.01f) { bShot = false; }
				if (Rep == 0 && !bShot && In > 1.6f) { bShot = true; Shot(TEXT("mid_run")); }
				return In > 2.4f; });
			T->Steps.Add([this, T, R, Rep](float) { T->Check(R->Most < 12.f, FString::Printf(TEXT("run %d: the crown tilts at most %.1f deg, worst change %.2f deg a frame (%d frames)"), Rep + 1, R->Most, R->Worst, R->N)); *R = FHairRec(); return true; });
			T->Steps.Add([this, R, Sample, Shot, Rep](float In) -> bool {
				InputUp = InputRight = 0.f; Sample(In);
				static bool bShot = false; if (In < 0.01f) { bShot = false; }
				if (Rep == 0 && !bShot && In > 0.15f) { bShot = true; Shot(TEXT("just_stopped")); }
				return In > 2.5f; });
			T->Steps.Add([this, T, R, Rep](float) { T->Check(R->LastOver < 0.7f, FString::Printf(TEXT("stop %d: the crown settles (under 1 deg for good) %.2f s after he stops dead; at most %.1f deg, worst change %.2f deg a frame"), Rep + 1, R->LastOver, R->Most, R->Worst)); *R = FHairRec(); return true; });
		}
		// Rolls and slashes.
		T->Steps.Add([this, R, Sample](float In) -> bool {
			Health = MaxHealth; Sample(In);
			if (FMath::Fmod(In, 1.2f) < 0.02f) { InputUp = 1.f; OnDodge(FInputActionValue(true)); }
			if (FMath::Fmod(In + 0.6f, 1.2f) < 0.02f) { InputUp = 0.f; OnAttackPressed(FInputActionValue(true)); OnAttackReleased(FInputActionValue(false)); }
			return In > 4.8f; });
		T->Steps.Add([this, T, R](float) { InputUp = 0.f; T->Check(R->Most < 12.f, FString::Printf(TEXT("rolling and slashing: the crown tilts at most %.1f deg, worst change %.2f deg a frame"), R->Most, R->Worst)); return true; });
	}
	else if (Which == 25)
	{
		// --- Naps, many ways (Matt: "sometimes stays horizontal after waking"): random wake inputs
		// at random moments of dozing, sleeping and getting up; afterwards he walks a little and his
		// torso and head must be upright, the actor square, facing the way he walks. ---
		IConsoleVariable* SleepAfter = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Sleep.After"));
		TSharedRef<FRandomStream> Rng = MakeShared<FRandomStream>(7801);
		TSharedRef<int32> Fails = MakeShared<int32>(0);
		T->Steps.Add([this](float) { Health = MaxHealth = FMath::Max(MaxHealth, 400.f); CMGoto(38, 60); CMZoom(2); return true; });
		T->Steps.Add(Wait(1.5f));
		static const TCHAR* Ways[] = { TEXT("move"), TEXT("attack"), TEXT("roll"), TEXT("interact"), TEXT("jump"), TEXT("knock-back hit"), TEXT("menu then move"), TEXT("tool") };
		for (int32 Cy = 0; Cy < 32; ++Cy)
		{
			TSharedRef<int32> Way = MakeShared<int32>(0), Stage = MakeShared<int32>(0);
			TSharedRef<float> At = MakeShared<float>(0.f);
			T->Steps.Add([this, Rng, Way, Stage, At, SleepAfter, Cy](float) {
				if (SleepAfter) { SleepAfter->Set(1.5f, ECVF_SetByConsole); }
				CMGoto(38, 60); BodyYaw = FRotator::NormalizeAxis(Cy * 73.f); BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0));
				*Way = Rng->RandRange(0, 7); *Stage = Rng->RandRange(1, 3); *At = Rng->FRandRange(0.f, *Stage == 3 ? 1.6f : 2.5f);
				InputUp = InputRight = 0.f; return true; });
			// Wait for the stage (1 dozing, 2 asleep, 3 getting up: woken by a move first), then the moment.
			T->Steps.Add([this, Stage](float In) -> bool {
				if (In > 20.f) return true;
				if (*Stage == 3 && SleepStageForTest() == 2 && AsleepFor() > 0.5f) { NudgeAwake(TEXT("test: up")); return false; }
				return SleepStageForTest() == *Stage; });
			T->Steps.Add([At](float In) { return In >= *At; });
			T->Steps.Add([this, Way, Stage, Cy](float Tm) -> bool {
				const int32 W = *Way;
				if (Tm < 0.01f)
				{
					UE_LOG(LogCrystal, Log, TEXT("T071   cycle %d: %s at stage %d (now %d)"), Cy, Ways[W], *Stage, SleepStageForTest());
					switch (W)
					{
					case 0: InputUp = 1.f; break;
					case 1: OnAttackPressed(FInputActionValue(true)); OnAttackReleased(FInputActionValue(false)); break;
					case 2: OnDodge(FInputActionValue(true)); break;
					case 3: InteractTarget = FindInteractTarget(); OnInteract(FInputActionValue(true)); break;
					case 4: OnJumpPressed(FInputActionValue(true)); break;
					case 5: { FCMHit H; H.Damage = 1.f; H.Source = this; H.Direction = FRotator(0, BodyYaw + 90.f, 0).Vector(); H.Knockback = 600.f; ReceiveHit(H); break; }
					case 6: if (ACMPlayerController* C = Cast<ACMPlayerController>(GetController())) { C->CMMenu(0); } break;
					case 7: OnSlot(1, true); OnSlot(1, false); break;
					}
				}
				if (W == 0 && Tm >= 0.4f) { InputUp = 0.f; }
				if (W == 6 && Tm >= 0.5f && Tm < 0.6f) { if (ACMPlayerController* C = Cast<ACMPlayerController>(GetController())) { C->CMCloseMenu(); } InputUp = 1.f; }
				if (W == 6 && Tm >= 0.9f) { InputUp = 0.f; }
				return Tm >= 1.0f; });
			T->Steps.Add([this, SleepAfter](float Tm) { if (SleepAfter) { SleepAfter->Set(60.f, ECVF_SetByConsole); } return (!IsAsleep() && Tm > 1.0f) || Tm > 6.f; });
			// He walks off a little; look at him mid-walk.
			T->Steps.Add([this](float Tm) { InputRight = 1.f; InputUp = 0.f; return Tm > 1.6f; }); // getting up can only be cut short after 0.9 s
			T->Steps.Add([this, T, Way, Stage, Cy, Fails](float) {
				auto UpOf = [](const USceneComponent* C) { return C ? FVector::DotProduct(C->GetComponentQuat().GetUpVector(), FVector::UpVector) : 1.f; };
				const FRotator Tilt = BodyTiltForTest(); const FRotator A = GetActorRotation();
				const float TorsoUp = UpOf(Torso), RootUp = UpOf(BodyRoot);
				const bool bOk = !IsAsleep() && RootUp > 0.97f && TorsoUp > 0.85f && FMath::IsNearlyZero(A.Pitch, 0.5f) && FMath::IsNearlyZero(A.Roll, 0.5f);
				if (!bOk) { ++*Fails; }
				T->Check(bOk, FString::Printf(TEXT("cycle %d: %s at stage %d -> body up %.2f torso up %.2f (tilt p%.0f r%.0f y%.0f, actor %.0f/%.0f, asleep %d)"),
					Cy, Ways[*Way], *Stage, RootUp, TorsoUp, Tilt.Pitch, Tilt.Roll, Tilt.Yaw, A.Pitch, A.Roll, IsAsleep() ? 1 : 0));
				InputRight = 0.f; return true; });
			T->Steps.Add(Wait(0.6f));
		}
	}
	else if (Which == 24)
	{
		// --- v0.7.8 puppy wheel pictures (Tidewell) into T24: the wheel open over the game, a trick
		// up close, a fetch from the game camera. ---
		auto Pup = [this]() { return ACMPuppy::Get(GetWorld()); };
		auto Shot24 = [](const FString& N) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T24") / (N + TEXT(".png"))), false, false); };
		auto Place = [this, Pup]() { if (ACMPuppy* P = Pup()) { P->SetActorLocation(GetActorLocation() + GetFacing().GetSafeNormal2D() * 110.f - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight())); } };
		auto Open = [this, Menu, Pup](float In) -> bool {
			ACMPuppy* P = Pup();
			if (Menu->IsPupWheelOpen() || !P || In > 3.f) return true;
			if (FMath::Fmod(In, 0.5f) >= 0.02f && In > 0.f) return false;
			const FVector To = P->GetActorLocation(); FVector D = (To - GetActorLocation()).GetSafeNormal2D(); if (D.IsNearlyZero()) { D = FVector(1, 0, 0); }
			if (In > 0.f) { SetActorLocation(FVector(To.X, To.Y, GetActorLocation().Z) - D * 85.f, false, nullptr, ETeleportType::TeleportPhysics); BodyYaw = D.Rotation().Yaw; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); }
			InteractTarget = P; OnInteract(FInputActionValue(true));
			return Menu->IsPupWheelOpen(); };
		auto Pick = [Menu, Key](int32 W) { return [Menu, Key, W](float In) {
			if (In < 0.05f) { Menu->DevFocus = FName(*FString::Printf(TEXT("Wedge%d"), W)); return false; }
			if (In < 0.3f) return false;
			Key(EKeys::Enter); return true; }; };
		T->Steps.Add([this](float) { Health = MaxHealth = FMath::Max(MaxHealth, 400.f); CMGoto(38, 60); BodyYaw = 60.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); Bones = 5; PuppyFood = 3; PuppyOrder = 0; CMZoom(2); return true; });
		T->Steps.Add(Wait(1.5f));
		T->Steps.Add([Place](float) { Place(); return true; });
		T->Steps.Add(Wait(0.8f));
		T->Steps.Add(Open);
		T->Steps.Add([Menu](float In) { if (In < 0.05f) { Menu->DevFocus = TEXT("Wedge4"); } return In > 0.6f; });
		T->Steps.Add([Shot24](float) { Shot24(TEXT("wheel_open")); return true; });
		T->Steps.Add(Wait(0.4f));
		// A trick for a bone, up close.
		T->Steps.Add(Pick(4));
		TSharedRef<int32> N = MakeShared<int32>(0);
		T->Steps.Add([this, Pup, Shot24, N](float In) -> bool {
			if (ACMPuppy* P = Pup()) { WatchActor = P; const float ArmYaw = P->GetHeadYaw() + 180.f + 80.f; WatchYaw = P->GetActorRotation().Yaw + 180.f - ArmYaw; WatchPitch = -20.f; WatchDistance = 340.f; /* from its side: he stands in front of it */ }
			if (In >= *N * 0.3f && In > 0.5f) { Shot24(FString::Printf(TEXT("trick_%02d_%s"), *N, Pup() ? *Pup()->LastTrick.ToString() : TEXT("-"))); ++*N; }
			return In > 4.5f; });
		T->Steps.Add([this, Pup](float In) { WatchActor = nullptr; const ACMPuppy* P = Pup(); return !P || (In > 0.5f && P->ActivityName() == TEXT("None")) || In > 20.f; });
		// Fetch, from the game camera (the near zoom).
		T->Steps.Add([Pup, Place](float) { Place(); if (ACMPuppy* P = Pup()) { P->ForceGame = TEXT("Fetch"); } return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add(Open);
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add(Pick(6));
		TSharedRef<int32> F = MakeShared<int32>(0);
		T->Steps.Add([this, Shot24, F](float In) -> bool { CMZoom(1); if (In >= *F * 0.4f) { Shot24(FString::Printf(TEXT("fetch_%02d"), *F)); ++*F; } return In > 9.f; });
		T->Steps.Add([T](float) { T->Check(true, TEXT("pictures taken")); return true; });
	}
	else if (Which == 23)
	{
		// --- v0.7.8 (Meadow): pictures of the Snapper into T23 (tag cm.Test.Tag): asleep, waking with
		// its roar, then the fight from the game camera; fps during the fight. ---
		TSharedRef<TWeakObjectPtr<ACMCrystalSnapper>> Boss = MakeShared<TWeakObjectPtr<ACMCrystalSnapper>>();
		auto Shot23 = [](const FString& N) { IConsoleVariable* Tg = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.Test.Tag")); FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T23") / (N + TEXT("_") + (Tg ? Tg->GetString() : FString()) + TEXT(".png"))), false, false); };
		T->Steps.Add([this, T, Boss](float) {
			for (TActorIterator<ACMCrystalSnapper> It(GetWorld()); It; ++It) { *Boss = *It; }
			T->Check(Boss->IsValid(), TEXT("the Snapper is here"));
			Health = MaxHealth = FMath::Max(MaxHealth, 400.f);
			CMGoto(128, 25); return true; });
		T->Steps.Add(Wait(1.5f));
		// Asleep, from in front and a little to the side.
		T->Steps.Add([this, Boss](float) { if (ACMCrystalSnapper* B = Boss->Get()) { WatchActor = B; const float ArmYaw = B->GetFacingYawForTest() + 180.f + 30.f; WatchYaw = B->GetActorRotation().Yaw + 180.f - ArmYaw; WatchPitch = -18.f; WatchDistance = 900.f; } return true; });
		T->Steps.Add(Wait(1.2f));
		T->Steps.Add([Shot23](float) { Shot23(TEXT("asleep")); return true; });
		T->Steps.Add(Wait(0.4f));
		T->Steps.Add([this](float) { WatchActor = nullptr; return true; });
		T->Steps.Add([this, Boss](float In) -> bool {
			if (!Boss->IsValid()) return true;
			const FVector D = (*Boss)->GetActorLocation() - GetActorLocation();
			InputRight = 0.f; InputUp = D.Size2D() > 700.f ? 1.f : 0.f;
			return D.Size2D() <= 700.f || In > 8.f; });
		// The wake-up scene (its own camera) with the roar, then the fight.
		TSharedRef<int32> N = MakeShared<int32>(0);
		T->Steps.Add([this, Shot23, N](float In) -> bool {
			InputUp = 0.f; Health = MaxHealth;
			if (In >= *N * 0.5f) { Shot23(FString::Printf(TEXT("wake_%02d"), *N)); ++*N; }
			return In > 12.f; });
		T->Steps.Add([this](float) { if (ACMPlayerController* PC = Cast<ACMPlayerController>(GetController())) { PC->CMPerf(4.f, TEXT("snapper_fight")); } return true; });
		TSharedRef<int32> F = MakeShared<int32>(0);
		T->Steps.Add([this, Shot23, F](float In) -> bool {
			Health = MaxHealth;
			if (In >= *F * 1.f) { Shot23(FString::Printf(TEXT("fight_%02d"), *F)); ++*F; }
			return In > 10.f; });
		// Close-ups from in front and to one side (the hero in the frame for scale): bites, roars,
		// the jaw open. The camera follows its head round.
		TSharedRef<int32> C = MakeShared<int32>(0);
		T->Steps.Add([this, Boss, Shot23, C](float In) -> bool {
			Health = MaxHealth;
			if (ACMCrystalSnapper* B = Boss->Get())
			{
				WatchActor = B;
				const float ArmYaw = B->GetFacingYawForTest() + 180.f + 50.f;
				WatchYaw = B->GetActorRotation().Yaw + 180.f - ArmYaw; WatchPitch = -24.f; WatchDistance = 1300.f;
			}
			if (In >= *C * 0.3f && In > 0.6f) { Shot23(FString::Printf(TEXT("close_%02d"), *C)); ++*C; }
			return In > 12.f; });
		T->Steps.Add([this](float) { WatchActor = nullptr; return true; });
		// The roar and bites up close: a camera of its own in front of the head, a frame whenever
		// the jaw is wide open (and a few regardless).
		TSharedRef<TWeakObjectPtr<ACameraActor>> HeadCam = MakeShared<TWeakObjectPtr<ACameraActor>>();
		TSharedRef<int32> J = MakeShared<int32>(0);
		TSharedRef<float> MaxJaw = MakeShared<float>(0.f);
		T->Steps.Add([this, Boss, HeadCam, Shot23, J, MaxJaw](float In) -> bool {
			Health = MaxHealth;
			ACMCrystalSnapper* B = Boss->Get();
			APlayerController* PC = Cast<APlayerController>(GetController());
			if (!B || !B->HeadForTest() || !PC) return true;
			if (!HeadCam->IsValid()) { FActorSpawnParameters Sp; *HeadCam = GetWorld()->SpawnActor<ACameraActor>(Sp); if (HeadCam->IsValid()) { (*HeadCam)->GetCameraComponent()->SetFieldOfView(45.f); PC->SetViewTarget(HeadCam->Get()); } }
			if (ACameraActor* C = HeadCam->Get())
			{
				const USceneComponent* Hd = B->HeadForTest();
				const FVector H = Hd->Bounds.Origin;
				const FVector Fw = FRotator(0, B->GetFacingYawForTest(), 0).Vector();
				const FVector At = H + Fw * 330.f + FVector::CrossProduct(FVector::UpVector, Fw) * 140.f + FVector(0, 0, 35.f);
				C->SetActorLocation(At); C->SetActorRotation((H - At).Rotation());
			}
			const float Jw = B->JawForTest(); *MaxJaw = FMath::Max(*MaxJaw, Jw);
			if (In > 0.5f && ((Jw > 30.f && FMath::Fmod(In, 0.2f) < 0.02f) || (In >= *J * 1.f)) && *J < 40) { Shot23(FString::Printf(TEXT("head_%02d_jaw%02d"), *J, FMath::RoundToInt(Jw))); ++*J; }
			return In > 14.f; });
		T->Steps.Add([this, T, HeadCam, MaxJaw](float) { if (APlayerController* PC = Cast<APlayerController>(GetController())) { PC->SetViewTarget(this); } if (HeadCam->IsValid()) { (*HeadCam)->Destroy(); }
			UE_LOG(LogCrystal, Log, TEXT("T071   widest jaw %.0f deg"), *MaxJaw); return true; });
		// Behind it from the game camera: the parts in the way fade so he can be seen (three spots).
		for (int32 K = 0; K < 3; ++K)
		{
			T->Steps.Add([this, Boss, K](float In) {
				if (ACMCrystalSnapper* B = Boss->Get())
				{
					const APlayerCameraManager* Cm = UGameplayStatics::GetPlayerCameraManager(this, 0);
					const FVector F = Cm ? Cm->GetCameraRotation().Vector().GetSafeNormal2D() : FVector(1, 0, 0);
					const FVector Side = FVector::CrossProduct(FVector::UpVector, F);
					const FVector To = B->GetActorLocation() + F * (190.f + K * 35.f) + Side * (K - 1) * 60.f;
					SetActorLocation(FVector(To.X, To.Y, GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
				}
				Health = MaxHealth; return In > 0.8f; }); // held behind it while it turns
			
			// The same moment from the same camera, silhouette off then on (the boss is never faded).
			IConsoleVariable* SeeOut = IConsoleManager::Get().FindConsoleVariable(TEXT("cm.SeeThrough.Outline"));
			T->Steps.Add([this, T, Boss, Shot23, K, SeeOut](float) {
				const ACMCrystalSnapper* B = Boss->Get();
				int32 NF = 0, NP = 0; if (B) { for (const float X : B->SeeFadesForTest()) { ++NP; NF += X > 0.05f ? 1 : 0; } }
				T->Check(NF == 0 && IsOutlineShownForTest(), FString::Printf(TEXT("behind it (spot %d): gold silhouette on, all %d parts solid (%d faded)"), K, NP, NF));
				if (ACMCrystalSnapper* Bm = Boss->Get()) { Bm->CustomTimeDilation = 0.f; }
				Shot23(FString::Printf(TEXT("behind_%d_on"), K)); return true; });
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add([SeeOut](float) { if (SeeOut) { SeeOut->Set(0, ECVF_SetByConsole); } return true; });
			T->Steps.Add(Wait(0.15f));
			T->Steps.Add([this, Shot23, K](float) { Shot23(FString::Printf(TEXT("behind_%d_off"), K)); return true; });
			T->Steps.Add(Wait(0.3f));
			T->Steps.Add([Boss, SeeOut](float) { if (SeeOut) { SeeOut->Set(1, ECVF_SetByConsole); } if (ACMCrystalSnapper* Bm = Boss->Get()) { Bm->CustomTimeDilation = 1.f; } return true; });
			T->Steps.Add(Wait(0.3f));
		}
		// Back in the open: solid again.
		T->Steps.Add([this, Boss](float) { if (ACMCrystalSnapper* B = Boss->Get()) { const APlayerCameraManager* Cm = UGameplayStatics::GetPlayerCameraManager(this, 0); const FVector F = Cm ? Cm->GetCameraRotation().Vector().GetSafeNormal2D() : FVector(1, 0, 0); const FVector To = B->GetActorLocation() - F * 500.f; SetActorLocation(FVector(To.X, To.Y, GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics); } return true; });
		T->Steps.Add([this](float In) { Health = MaxHealth; return In > 1.2f; });
		T->Steps.Add([this, T, Boss, Shot23](float) { const ACMCrystalSnapper* B = Boss->Get(); const float F = B ? B->SeeThroughForTest() : 1.f; T->Check(F < 0.05f && !IsOutlineShownForTest(), FString::Printf(TEXT("in front of it: solid, no silhouette (%.2f)"), F)); Shot23(TEXT("clear")); return true; });
		T->Steps.Add([T](float) { T->Check(true, TEXT("pictures taken")); return true; });
	}
	else if (Which == 19)
	{
		// --- v0.7.8: the HUD behind the menu, items flying to their buttons, the bag's empty rows. ---
		ACMPlayerController* OPC = Cast<ACMPlayerController>(GetController());
		auto HudOf = [OPC]() { return OPC ? Cast<ACMHUD>(OPC->GetHUD()) : nullptr; };
		TSharedRef<int32> Seq = MakeShared<int32>(0);
		auto Shot19 = [Seq](const FString& Name) { FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots") / TEXT("T19") / FString::Printf(TEXT("%02d_%s.png"), (*Seq)++, *Name)), false, false); };
		TSharedRef<FName> Was = MakeShared<FName>(GetBinding(BindX));
		T->Steps.Add([OPC](float) { OPC->CMMenu(UCMMenu::TabItems); return true; });
		T->Steps.Add(Wait(0.8f));
		T->Steps.Add([Shot19](float) { Shot19(TEXT("items_tab")); return true; });
		T->Steps.Add(Wait(0.5f));
		T->Steps.Add([OPC](float) { OPC->CMMenu(UCMMenu::TabEquipment); return true; });
		T->Steps.Add(Wait(0.8f));
		T->Steps.Add([Shot19](float) { Shot19(TEXT("equipment_tab_hud_behind")); return true; });
		T->Steps.Add(Wait(0.5f));
		// Put the fire spell on X (it was the bow): it flies in, the bow is pushed out.
		T->Steps.Add([this](float) { BindAbility(TEXT("Fire"), BindX); return true; });
		for (int32 K = 0; K < 6; ++K)
		{
			T->Steps.Add([T, HudOf, Shot19, K](float) {
				if (K == 0) { const ACMHUD* Hd = HudOf(); T->Check(Hd && Hd->NumAssigning() >= 1, FString::Printf(TEXT("a new assignment flies in (%d running, a swap moves both)"), Hd ? Hd->NumAssigning() : -1)); }
				Shot19(FString::Printf(TEXT("assign_%d"), K)); return true; });
			T->Steps.Add(Wait(0.06f));
		}
		T->Steps.Add(Wait(0.8f));
		T->Steps.Add([this, T, HudOf](float) {
			const ACMHUD* Hd = HudOf();
			T->Check(Hd && Hd->NumAssigning() == 0 && Hd->GetShownBind(BindX) == TEXT("Fire"), TEXT("it lands and the slot shows the fire spell"));
			return true; });
		T->Steps.Add([this, Was, OPC](float) { BindAbility(*Was, BindX); OPC->CMMenuKey(TEXT("Escape")); return true; });
	}

	// The runner: one step at a time at 20 Hz, on the core ticker so it keeps going while a menu
	// pauses the game.
	TWeakObjectPtr<ACMHero> WHero(this);
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WHero, T, Which](float Dt) -> bool
	{
		if (!WHero.IsValid()) return false;
		if (T->Step >= T->Steps.Num())
		{
			UE_LOG(LogCrystal, Log, TEXT("T071 DONE test %d: %d passed, %d failed"), Which, T->Pass, T->Fail);
			return false;
		}
		if (T->Steps[T->Step](T->InStep)) { ++T->Step; T->InStep = 0.f; }
		else { T->InStep += 0.05f; }
		return true;
	}), 0.05f);
	UE_LOG(LogCrystal, Log, TEXT("T071 START test %d (%d steps)"), Which, T->Steps.Num());
#endif
}
