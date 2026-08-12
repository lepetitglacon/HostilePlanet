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
	if (!HasAuthority())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// LE HOOK : appelé à chaque spawn d'acteur du monde. Le filtre est trivial (un IsA), et un
	// acteur SPAWNÉ est runtime par définition — les placés dans la carte ne passent jamais ici.
	ActorSpawnedHandle = World->AddOnActorSpawnedHandler(
		FOnActorSpawned::FDelegate::CreateUObject(this, &AHP_LootSubsystem::OnActorSpawned));

	// Le filet : hitbox fantômes + tout ce que le hook aurait raté (pickups d'avant nous, cas tordus).
	World->GetTimerManager().SetTimer(SweepTimerHandle, this, &AHP_LootSubsystem::Sweep, SweepPeriod, /*bLoop=*/true);

	UE_LOG(LogHPLoot, Log, TEXT("[HP] Loot : subsystem pret (hook de spawn + filet toutes les %.1f s)."), SweepPeriod);
}

void AHP_LootSubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->RemoveOnActorSpawnedHandler(ActorSpawnedHandle);
		World->GetTimerManager().ClearTimer(SweepTimerHandle);
		World->GetTimerManager().ClearTimer(ConvertTimerHandle);
	}

	// Personne ne doit rester invisible : ce que le hook a caché et qu'on ne convertira plus
	// est ré-affiché tel quel.
	for (const TWeakObjectPtr<AFGItemPickup>& Weak : PendingConversions)
	{
		if (AFGItemPickup* Pickup = Weak.Get())
		{
			Pickup->SetActorHiddenInGame(false);
		}
	}
	PendingConversions.Empty();

	Super::EndPlay(EndPlayReason);
}

void AHP_LootSubsystem::OnActorSpawned(AActor* SpawnedActor)
{
	AFGItemPickup* Pickup = Cast<AFGItemPickup>(SpawnedActor);
	if (!Pickup || Pickup->IsA<AHP_LootPickup>())
	{
		return;
	}

	// CACHÉ SUR-LE-CHAMP : on est PENDANT le spawn, avant le premier rendu — le pickup vanilla
	// n'apparaîtra jamais à l'écran. C'est notre équivalent de l'annulation des hooks de
	// spawners (#69), impossible ici (SpawnDeathItem est un event Blueprint, rien à intercepter).
	Pickup->SetActorHiddenInGame(true);

	// La conversion attend le TICK SUIVANT : le stack et l'attache éventuelle au cadavre se
	// posent dans la suite du même appel de spawn. On ne détruit pas un acteur en train de naître.
	PendingConversions.Add(Pickup);
	GetWorldTimerManager().SetTimerForNextTick(this, &AHP_LootSubsystem::ProcessPendingConversions);
}

void AHP_LootSubsystem::ProcessPendingConversions()
{
	// Copie déplacée : convertir spawne des acteurs, et le hook pourrait ré-remplir la file
	// pendant qu'on la parcourt — on travaille sur le lot figé, la file repart vide.
	TArray<TWeakObjectPtr<AFGItemPickup>> Batch = MoveTemp(PendingConversions);
	PendingConversions.Reset();

	int32 Converted = 0;
	for (const TWeakObjectPtr<AFGItemPickup>& Weak : Batch)
	{
		AFGItemPickup* Pickup = Weak.Get();
		if (!Pickup)
		{
			continue;
		}

		if (ConvertPickup(Pickup, /*bFromSpawnHook=*/true))
		{
			++Converted;
			continue;
		}

		// Pas convertible (attaché à un cadavre, stack vide, échec de spawn…) : c'est NOUS qui
		// l'avons caché au hook, on le ré-affiche — le vanilla reprend ses droits, rien n'est perdu.
		Pickup->SetActorHiddenInGame(false);
	}

	if (Converted > 0)
	{
		UE_LOG(LogHPLoot, Log, TEXT("[HP] Loot : %d drop(s) vanilla converti(s) en HP_LootPickup (hook)."), Converted);
	}
}

bool AHP_LootSubsystem::ConvertPickup(AFGItemPickup* Pickup, bool bFromSpawnHook)
{
	UWorld* World = GetWorld();
	if (!World || !IsValid(Pickup) ||
		Pickup->IsA<AHP_LootPickup>() ||   // déjà à nous
		Pickup->IsPickedUp() ||             // vidé, en cours de ramassage
		Pickup->GetAttachParentActor())     // viande ATTACHÉE à un cadavre : on ne l'arrache pas
	{
		return false;
	}

	// « Caché » a deux sens : par NOUS au hook de spawn (convertible), ou par le vacuum pendant
	// une aspiration (intouchable). Seul le chemin du hook a le droit d'ignorer ce drapeau.
	if (!bFromSpawnHook && Pickup->IsHidden())
	{
		return false;
	}

	const FInventoryStack Stack = Pickup->GetPickupItems();
	if (!Stack.HasItems())
	{
		return false;
	}

	// Le helper vanilla avec NOTRE classe : il fait l'inventaire, le mesh et la sauvegarde.
	// Même stack, même endroit — puis l'ÉJECTION EN FONTAINE : le drop gicle du corps.
	AFGItemPickup_Spawnable* Spawned = AFGItemPickup_Spawnable::CreateItemDrop(
		World, Stack, Pickup->GetActorLocation() + FVector(0.f, 0.f, 30.f),
		FRotator(0.f, FMath::FRand() * 360.f, 0.f), AHP_LootPickup::StaticClass());
	if (!Spawned)
	{
		return false; // l'original n'est PAS détruit : le loot vanilla reste, rien n'est perdu
	}

	if (AHP_LootPickup* LootPickup = Cast<AHP_LootPickup>(Spawned))
	{
		const float Angle = FMath::FRand() * 2.f * PI;
		const float Side = FountainSideSpeed * (0.5f + FMath::FRand() * 0.5f);
		LootPickup->Launch(FVector(
			FMath::Cos(Angle) * Side,
			FMath::Sin(Angle) * Side,
			FountainUpSpeed * (0.85f + FMath::FRand() * 0.3f)));
	}

	Pickup->Destroy();
	return true;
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

		// Hitbox fantômes, pour TOUT loot runtime (les nôtres compris).
		if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Pickup->GetRootComponent()))
		{
			Root->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		}

		ToConvert.Add(Pickup);
	}

	int32 Converted = 0;
	for (AFGItemPickup* Pickup : ToConvert)
	{
		if (ConvertPickup(Pickup, /*bFromSpawnHook=*/false))
		{
			++Converted;
		}
	}

	if (Converted > 0)
	{
		UE_LOG(LogHPLoot, Log, TEXT("[HP] Loot : %d drop(s) vanilla converti(s) en HP_LootPickup (filet)."), Converted);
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
