// Scripted checks for v0.7.1 (dev builds): drive the real menus, dialogue and movement and log
// PASS/FAIL lines tagged "T071".
#include "Characters/CMHero.h"
#include "Characters/CMNPC.h"
#include "Game/CMMenu.h"
#include "Game/CMItems.h"
#include "Combat/CMProjectile.h"
#include "Game/CMGameMode.h"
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

void ACMHero::CMTest071(int32 Which)
{
#if !UE_BUILD_SHIPPING
	TSharedRef<FT071> T = MakeShared<FT071>();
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
		T->Steps.Add([FocusIs, Menu](float) { FocusIs(TEXT("Bag3_0"), TEXT("d-pad down comes back to the tools")); Menu->DevFocus = TEXT("Bag3_9"); return true; });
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
		struct FShot { bool bLock; FName Ability; const TCHAR* Name; };
		const TArray<FShot> Shots = { { true, TEXT("Bow"), TEXT("arrow, lock-on on") }, { false, TEXT("Bow"), TEXT("arrow, lock-on off") },
			{ true, TEXT("Fire"), TEXT("fire, lock-on on") }, { false, TEXT("Fire"), TEXT("fire, lock-on off") } };
		T->Steps.Add([this](float) { CMGoto(8, 40); Arrows = MaxArrows; return true; });
		T->Steps.Add(Wait(1.0f));
		for (const FShot& Sh : Shots)
		{
			TSharedRef<float> FaceYaw = MakeShared<float>(0.f);
			T->Steps.Add([this, Sh, SpawnFoe, FaceYaw](float) {
				for (TActorIterator<ACMProjectile> It(GetWorld()); It; ++It) { It->Destroy(); }
				BodyYaw = 0.f; BodyRoot->SetRelativeRotation(FRotator(0, BodyYaw, 0)); *FaceYaw = BodyYaw;
				SpawnFoe(); CMLockOn(Sh.bLock ? 1 : 0); MP = MaxMP; Arrows = MaxArrows;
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
		}
		T->Steps.Add([this, T](float) {
			UCMGameInstance* GI = GetGameInstance<UCMGameInstance>();
			CMLockOn(0); GI->SaveSettings(); GI->bProjectileLockOn = true; GI->LoadSettings();
			T->Check(!GI->bProjectileLockOn, TEXT("lock-on off is saved in the settings"));
			CMLockOn(1); GI->SaveSettings(); GI->bProjectileLockOn = false; GI->LoadSettings();
			T->Check(GI->bProjectileLockOn, TEXT("lock-on on is saved in the settings"));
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
		T->Steps.Add([this, T](float In) -> bool {
			if (!HasClip(TEXT("Sleeping"))) { UE_LOG(LogCrystal, Log, TEXT("T071   no Sleeping clip here: sleep checks skipped")); return true; }
			if (SleepStageForTest() == 0 && In < 20.f) return false;
			T->Check(SleepStageForTest() > 0 && (OnceBase == TEXT("FallAsleep") || OnceBase == TEXT("Sleeping")),
				FString::Printf(TEXT("standing idle a while: he falls asleep (%s, after %.1f s)"), *OnceBase.ToString(), In));
			return true; });
		T->Steps.Add([this, T](float In) -> bool {
			if (!HasClip(TEXT("Sleeping"))) return true;
			if (OnceBase != TEXT("Sleeping") && In < 8.f) return false;
			T->Check(OnceBase == TEXT("Sleeping") && AnimBase.Current == TEXT("Sleeping"), FString::Printf(TEXT("then the Sleeping loop (%s)"), *AnimBase.Current.ToString()));
			return true; });
		T->Steps.Add(Wait(3.5f)); // a Zzz and the nose bubble (frames for the pictures)
		T->Steps.Add([this](float) { InputUp = 1.f; return true; });
		T->Steps.Add(Wait(0.3f));
		T->Steps.Add([this, T, SleepAfter, OldSleepAfter](float) {
			InputUp = 0.f;
			if (SleepAfter) { SleepAfter->Set(OldSleepAfter, ECVF_SetByConsole); }
			if (!HasClip(TEXT("Sleeping"))) return true;
			T->Check(!IsAsleep() && OnceBase.IsNone(), FString::Printf(TEXT("any input wakes him (%s)"), *OnceBase.ToString()));
			return true; });
		T->Steps.Add(Wait(0.6f));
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
		T->Steps.Add(Wait(2.8f));
		T->Steps.Add([this, T, Pup, Hearts0](float) {
			ACMPuppy* P = Pup();
			if (!HasClip(TEXT("PetaDog")) || !P) return true;
			T->Check(P->HeartsForTest - *Hearts0 >= 3, FString::Printf(TEXT("hearts on the clip's Heart events (%d)"), P->HeartsForTest - *Hearts0));
			T->Check(P->IsBeingPetted(), TEXT("the puppy is still there being petted"));
			return true; });
		T->Steps.Add(Wait(1.2f));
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
