#include "Fauna/HP_LootSubsystem.h"

#include "Fauna/HP_LootPickup.h"

#include "FGHealthComponent.h"
#include "FGItemPickup.h"
#include "Creature/FGCreature.h"
#include "Creature/Enemy/FGEnemy.h"
#include "Resources/FGItemDescriptor.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPLoot, Log, All);

namespace
{
	/**
	 * Tables capturées par espèce — STATIQUE DE PROCESSUS, pas membre du subsystem : couper le
	 * drop vanilla modifie le CDO, qui reste vidé jusqu'à la fermeture du jeu. Après un
	 * save/load, un subsystem neuf relirait des CDO déjà vides ; cette map, elle, survit.
	 */
	static TMap<FName, FHP_LootTable> GCapturedTables;

	/** Même règle d'hostilité que /fauna kill et loot clean : le drapeau du jeu fait autorité. */
	bool IsHostile(const AFGCreature* Creature)
	{
		return !Creature->IsPassiveCreature() || Creature->IsA<AFGEnemy>();
	}

	/** Remonte la hiérarchie de classes jusqu'à une table capturée (les BP dérivent en cascade). */
	const FHP_LootTable* FindTableForClass(const UClass* Class)
	{
		for (const UClass* It = Class; It && It != AFGCreature::StaticClass(); It = It->GetSuperClass())
		{
			if (const FHP_LootTable* Table = GCapturedTables.Find(It->GetFName()))
			{
				return Table;
			}
		}
		return nullptr;
	}
}

void AHP_LootSubsystem::BeginPlay()
{
	Super::BeginPlay();

	// Serveur uniquement : collision, inventaires et morts font autorité là-bas.
	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(SweepTimerHandle, this, &AHP_LootSubsystem::Sweep, SweepPeriod, /*bLoop=*/true);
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

	// --- 1. Hitbox fantômes : tout loot runtime devient transparent aux Pawns. Re-traiter un
	// pickup déjà vu est inoffensif (idempotent) : pas de registre, donc pas de registre qui ment.
	for (TActorIterator<AFGItemPickup> It(World); It; ++It)
	{
		AFGItemPickup* Pickup = *It;
		if (!IsValid(Pickup) || Pickup->HasAnyFlags(RF_WasLoaded))
		{
			continue;
		}
		if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Pickup->GetRootComponent()))
		{
			Root->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		}
	}

	// --- 2. Branchement des créatures hostiles pas encore vues.
	for (TActorIterator<AFGCreature> It(World); It; ++It)
	{
		AFGCreature* Creature = *It;
		if (!IsValid(Creature) || !IsHostile(Creature) || HookedCreatures.Contains(Creature))
		{
			continue;
		}
		HookCreature(Creature);
	}

	// Nettoyage paresseux : les morts et les despawns sortent du registre ici, pas à l'événement.
	for (auto SetIt = HookedCreatures.CreateIterator(); SetIt; ++SetIt)
	{
		if (!SetIt->IsValid())
		{
			SetIt.RemoveCurrent();
		}
	}
}

void AHP_LootSubsystem::HookCreature(AFGCreature* Creature)
{
	// mItemToDrop est protected sur des Blueprints du jeu : même mur, même réflexion que
	// /fauna loot clean (HP_FaunaDirector::CleanCreatureLoot).
	FObjectPropertyBase* ItemToDropProperty = FindFProperty<FObjectPropertyBase>(
		AFGCreature::StaticClass(), TEXT("mItemToDrop"));
	if (!ItemToDropProperty)
	{
		return; // le jeu a renommé la propriété : on ne branche pas, le vanilla continue de droper
	}

	UClass* Class = Creature->GetClass();

	// CAPTURE de la table d'espèce, une fois par classe et par PROCESSUS : le drop vanilla de
	// l'espèce devient la table par défaut — parité automatique — puis le CDO est coupé pour que
	// SpawnDeathItem ne double pas notre fontaine.
	if (!GCapturedTables.Contains(Class->GetFName()))
	{
		FHP_LootTable Table;
		if (AFGCreature* DefaultCreature = Class->GetDefaultObject<AFGCreature>())
		{
			if (UObject* VanillaDrop = ItemToDropProperty->GetObjectPropertyValue_InContainer(DefaultCreature))
			{
				FHP_LootDrop Drop;
				Drop.ItemClass = Cast<UClass>(VanillaDrop);
				if (Drop.ItemClass)
				{
					Table.Drops.Add(Drop);
				}
			}
			ItemToDropProperty->SetObjectPropertyValue_InContainer(DefaultCreature, nullptr);
		}
		GCapturedTables.Add(Class->GetFName(), Table);
		if (!Table.IsEmpty())
		{
			UE_LOG(LogHPLoot, Log, TEXT("[HP] Loot : table capturee pour %s (%d ligne(s)), drop vanilla coupe."),
				*Class->GetName(), Table.Drops.Num());
		}
	}

	// L'instance a copié le CDO à sa naissance : son mItemToDrop à elle est déjà rempli.
	ItemToDropProperty->SetObjectPropertyValue_InContainer(Creature, nullptr);

	if (UFGHealthComponent* Health = Creature->GetHealthComponent())
	{
		Health->DeathDelegate.AddDynamic(this, &AHP_LootSubsystem::OnCreatureDied);
		HookedCreatures.Add(Creature);
	}
}

void AHP_LootSubsystem::OnCreatureDied(AActor* DeadActor)
{
	const AFGCreature* Creature = Cast<AFGCreature>(DeadActor);
	if (!Creature)
	{
		return;
	}

	const FHP_LootTable* Table = FindTableForClass(Creature->GetClass());
	if (!Table || Table->IsEmpty())
	{
		return; // espèce sans drop : c'était déjà le cas en vanilla
	}

	SpawnLootFountain(Creature->GetActorLocation() + FVector(0.f, 0.f, 40.f), *Table);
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

		// Le helper vanilla avec NOTRE classe : il fait l'inventaire, le mesh et la sauvegarde ;
		// nous, l'éjection — chaque pickup part dans sa propre direction, la mort « crache ».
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
