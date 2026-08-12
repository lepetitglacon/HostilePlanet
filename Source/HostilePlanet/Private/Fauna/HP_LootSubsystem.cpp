#include "Fauna/HP_LootSubsystem.h"

#include "Fauna/HP_LootPickup.h"

#include "FGItemPickup.h"
#include "Resources/FGItemDescriptor.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPLoot, Log, All);

void AHP_LootSubsystem::BeginPlay()
{
	Super::BeginPlay();

	// Serveur uniquement : collision, inventaires et spawns font autorité là-bas.
	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(SweepTimerHandle, this, &AHP_LootSubsystem::Sweep, SweepPeriod, /*bLoop=*/true);
		UE_LOG(LogHPLoot, Log, TEXT("[HP] Loot : subsystem pret (conversion + hitbox fantomes toutes les %.1f s)."), SweepPeriod);
	}
}

void AHP_LootSubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SweepTimerHandle);
	Super::EndPlay(EndPlayReason);
}

void AHP_LootSubsystem::Sweep()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Collecte d'abord, conversion ensuite : on ne détruit pas d'acteur sous un itérateur.
	TArray<AFGItemPickup*> ToConvert;

	for (TActorIterator<AFGItemPickup> It(World); It; ++It)
	{
		AFGItemPickup* Pickup = *It;
		if (!IsValid(Pickup) || Pickup->HasAnyFlags(RF_WasLoaded))
		{
			continue; // placé dans la carte (baies, limaces, minerai) : jamais touché
		}

		// --- Hitbox fantômes, pour TOUT loot runtime (les nôtres compris) ---
		if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Pickup->GetRootComponent()))
		{
			Root->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		}

		// --- Candidats à la conversion : les drops VANILLA posés au sol ---
		if (Pickup->IsA<AHP_LootPickup>() ||       // déjà à nous
			Pickup->IsPickedUp() ||                 // vidé, en cours de ramassage
			Pickup->IsHidden() ||                   // en cours d'aspiration par le vacuum
			Pickup->GetAttachParentActor())         // viande ATTACHÉE à un cadavre : on ne l'arrache pas
		{
			continue;
		}

		ToConvert.Add(Pickup);
	}

	int32 Converted = 0;
	for (AFGItemPickup* Pickup : ToConvert)
	{
		const FInventoryStack Stack = Pickup->GetPickupItems();
		if (!Stack.HasItems())
		{
			continue;
		}

		// Le helper vanilla avec NOTRE classe : il fait l'inventaire, le mesh et la sauvegarde.
		// Même stack, même endroit — puis un petit bond, pour que la conversion se VOIE.
		AFGItemPickup_Spawnable* Spawned = AFGItemPickup_Spawnable::CreateItemDrop(
			World, Stack, Pickup->GetActorLocation() + FVector(0.f, 0.f, 15.f),
			FRotator(0.f, FMath::FRand() * 360.f, 0.f), AHP_LootPickup::StaticClass());
		if (!Spawned)
		{
			continue; // on n'a PAS détruit l'original : le loot vanilla reste, rien n'est perdu
		}

		if (AHP_LootPickup* LootPickup = Cast<AHP_LootPickup>(Spawned))
		{
			const float Angle = FMath::FRand() * 2.f * PI;
			LootPickup->Launch(FVector(
				FMath::Cos(Angle) * ConvertPopSpeed * 0.5f,
				FMath::Sin(Angle) * ConvertPopSpeed * 0.5f,
				ConvertPopSpeed));
		}

		Pickup->Destroy();
		++Converted;
	}

	if (Converted > 0)
	{
		UE_LOG(LogHPLoot, Log, TEXT("[HP] Loot : %d drop(s) vanilla converti(s) en HP_LootPickup."), Converted);
	}
}

void AHP_LootSubsystem::SpawnLootFountain(const FVector& Location, const FHP_LootTable& Table)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (const FHP_LootDrop& Drop : Table.Drops)
	{
		if (!Drop.ItemClass || FMath::FRand() > Drop.Chance)
		{
			continue;
		}

		const int32 Count = FMath::RandRange(FMath::Max(1, Drop.MinCount), FMath::Max(1, Drop.MaxCount));

		AFGItemPickup_Spawnable* Spawned = AFGItemPickup_Spawnable::CreateItemDrop(
			World, FInventoryStack(Count, Drop.ItemClass), Location, FRotator(0.f, FMath::FRand() * 360.f, 0.f),
			AHP_LootPickup::StaticClass());

		if (AHP_LootPickup* LootPickup = Cast<AHP_LootPickup>(Spawned))
		{
			const float Angle = FMath::FRand() * 2.f * PI;
			const float Side = FountainSideSpeed * (0.5f + FMath::FRand() * 0.5f);
			LootPickup->Launch(FVector(
				FMath::Cos(Angle) * Side,
				FMath::Sin(Angle) * Side,
				FountainUpSpeed * (0.85f + FMath::FRand() * 0.3f)));
		}
	}
}
