#include "Siege/HP_SiegeSubsystem.h"

#include "Creatures/HP_Creature.h"

#include "Siege/HP_SiegeComponent.h"

#include "Creature/FGCreature.h"
#include "FGBuildableSubsystem.h"
#include "Buildables/FGBuildable.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Subsystem/SubsystemActorManager.h"
#include "UObject/ConstructorHelpers.h"

AHP_SiegeSubsystem::AHP_SiegeSubsystem()
{
	// Résolution de la classe hog EN CODE (même approche que les commandes).
	static ConstructorHelpers::FClassFinder<AFGCreature> HogClass(
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/Hog/Char_Hog.Char_Hog_C"));
	if (HogClass.Succeeded())
	{
		CreatureClass = HogClass.Class;
	}
}

AHP_SiegeSubsystem* AHP_SiegeSubsystem::Get(const UObject* WorldContext)
{
	if (!GEngine || !WorldContext)
	{
		return nullptr;
	}

	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull))
	{
		if (USubsystemActorManager* Manager = World->GetSubsystem<USubsystemActorManager>())
		{
			return Manager->GetSubsystemActor<AHP_SiegeSubsystem>();
		}
	}
	return nullptr;
}

void AHP_SiegeSubsystem::BeginPlay()
{
	Super::BeginPlay();
	// Rien au démarrage : le siège ne tourne que sur ordre explicite (/siege).
}

void AHP_SiegeSubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WaveTimerHandle);
		World->GetTimerManager().ClearTimer(PendingSpawnTimerHandle);
	}
	PendingSpawns.Reset();
	Super::EndPlay(EndPlayReason);
}

void AHP_SiegeSubsystem::StartSiege(const FVector& Origin, int32 InCountPerWave)
{
	// Le spawn et l'IA ne doivent tourner que côté autorité (serveur / solo).
	if (!HasAuthority())
	{
		return;
	}

	SiegeOrigin = Origin;
	CountPerWave = FMath::Max(1, InCountPerWave);
	bSieging = true;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WaveTimerHandle);
		// Première vague tout de suite, puis une toutes les SpawnInterval secondes.
		SpawnWave();
		World->GetTimerManager().SetTimer(
			WaveTimerHandle, this, &AHP_SiegeSubsystem::SpawnWave,
			SpawnInterval, /*bLoop=*/true);
	}
}

void AHP_SiegeSubsystem::StopSiege()
{
	bSieging = false;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(WaveTimerHandle);
	}
}

void AHP_SiegeSubsystem::SetCirclingEnabled(bool bEnabled)
{
	bCirclingEnabled = bEnabled;

	// Applique aussi aux créatures déjà sur le terrain : on veut voir la différence tout de suite.
	for (const TWeakObjectPtr<AFGCreature>& Weak : Spawned)
	{
		if (AFGCreature* Creature = Weak.Get())
		{
			if (UHP_SiegeComponent* Siege = Creature->FindComponentByClass<UHP_SiegeComponent>())
			{
				Siege->bUseCirclingBehavior = bEnabled;
			}
		}
	}
}

TArray<FString> AHP_SiegeSubsystem::GetDebugReport(int32 MaxLines)
{
	TArray<FString> Lines;

	for (const TWeakObjectPtr<AFGCreature>& Weak : Spawned)
	{
		if (Lines.Num() >= MaxLines)
		{
			break;
		}
		if (AFGCreature* Creature = Weak.Get())
		{
			if (UHP_SiegeComponent* Siege = Creature->FindComponentByClass<UHP_SiegeComponent>())
			{
				Lines.Add(Siege->GetDebugStatus());
			}
		}
	}

	if (Lines.Num() == 0)
	{
		Lines.Add(TEXT("Aucune creature de siege vivante."));
	}
	return Lines;
}

void AHP_SiegeSubsystem::PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	// Photo des créatures de siège vivantes : le composant (créé au runtime) n'est pas
	// sérialisé par le jeu, on sauvegarde donc de quoi le recréer au chargement.
	SavedCreatures.Reset();

	for (const TWeakObjectPtr<AFGCreature>& Weak : Spawned)
	{
		AFGCreature* Creature = Weak.Get();
		if (!Creature)
		{
			continue;
		}
		UHP_SiegeComponent* Siege = Creature->FindComponentByClass<UHP_SiegeComponent>();
		if (!Siege)
		{
			continue;
		}

		FHPSiegeCreatureSaveData& Data = SavedCreatures.AddDefaulted_GetRef();
		Data.Creature = Creature;
		Data.MarchTarget = Siege->GetMarchTarget();
		Data.bUseCirclingBehavior = Siege->bUseCirclingBehavior;
	}
}

void AHP_SiegeSubsystem::PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	// ⚠️ RESTAURATION ÉTEINTE PAR DÉFAUT (2026-08-07) — voir `bRestoreCreaturesOnLoad`.
	//
	// Ré-attacher le composant fait repartir `UpdateSiege()` sur des créatures sorties de la
	// sauvegarde, et c'est dans cette boucle que le jeu plante une seconde après le début de partie.
	// Tant que la cause exacte n'est pas établie, une partie rechargée doit d'abord se CHARGER.
	if (!bRestoreCreaturesOnLoad)
	{
		UE_LOG(LogTemp, Log,
			TEXT("[HP] Siege: restauration des creatures IGNOREE (%d en tampon) — bRestoreCreaturesOnLoad=false."),
			SavedCreatures.Num());
		SavedCreatures.Reset(); // le tampon se consomme quand même : sinon il grossit à chaque save
		return;
	}

	// Reload : les hogs sont restaurés par le jeu, mais nus (ni composant de siège, ni
	// controller). On leur re-attache leur cerveau ; EnsureController() refera le reste
	// dès la première boucle de décision.
	for (const FHPSiegeCreatureSaveData& Data : SavedCreatures)
	{
		AFGCreature* Creature = Data.Creature;
		if (!IsValid(Creature))
		{
			continue;
		}
		if (Creature->FindComponentByClass<UHP_SiegeComponent>())
		{
			continue; // déjà équipée (prudence : double PostLoadGame improbable mais gratuit)
		}

		// ⚠️ NE PAS appeler `AHP_Creature::EnsurePersistent()` ICI. On est dans `PostLoadGame`, donc
		// dans `AFGGameMode::InitGameState()` : le monde n'est pas initialisé, les acteurs n'ont pas
		// commencé à jouer, et `AFGCreatureSubsystem` n'est pas prêt à recevoir la notification que
		// `SetIsPersistent()` diffuse (`mOnCreaturePersistenceChanged`). L'appel faisait planter le
		// chargement de toute sauvegarde contenant des créatures de siège.
		//
		// La persistance est de toute façon ré-assertée à chaque tour de `UHP_SiegeComponent::UpdateSiege`,
		// une fois le monde vivant — c'est précisément à ça que sert cette ré-assertion.

		UHP_SiegeComponent* Siege = NewObject<UHP_SiegeComponent>(Creature);
		Siege->SetMarchTarget(Data.MarchTarget);
		Siege->bUseCirclingBehavior = Data.bUseCirclingBehavior;
		Siege->RegisterComponent();

		Spawned.Add(Creature);
	}

	SavedCreatures.Reset(); // tampon consommé ; il sera refait au prochain PreSaveGame
}

void AHP_SiegeSubsystem::SpawnWave()
{
	// Le cheat /siege : origine ET cible au même endroit (le joueur). Le garde-fou MaxAlive, la
	// purge des créatures mortes et la chorégraphie vivent maintenant dans LaunchAssault — une
	// seule implémentation pour le cheat et pour les attaques de nids, donc pas de dérive entre
	// « ce que fait /siege » et « ce que fait une vraie attaque ».
	LaunchAssault(SiegeOrigin, SiegeOrigin, CountPerWave);
}

int32 AHP_SiegeSubsystem::LaunchAssault(const FVector& Origin, const FVector& TargetLocation, int32 Count,
	TFunction<void(AFGCreature*)> OnSpawned)
{
	UWorld* World = GetWorld();
	if (!World || !CreatureClass || !HasAuthority())
	{
		return 0;
	}

	Spawned.RemoveAll([](const TWeakObjectPtr<AFGCreature>& C) { return !C.IsValid(); });

	// Les apparitions EN ATTENTE comptent dans le plafond : sans ça, deux assauts lancés coup sur
	// coup verraient chacun le monde « vide » et on dépasserait MaxAlive d'un facteur deux.
	const int32 Budget = MaxAlive - Spawned.Num() - PendingSpawns.Num();
	if (Budget <= 0)
	{
		return 0;
	}
	const int32 ToSpawn = FMath::Min(FMath::Max(1, Count), Budget);

	// Bâtiment visé calculé UNE fois, autour de la CIBLE et non autour de chaque créature : tout
	// le groupe doit converger au même endroit. Le calculer par créature (ce que faisait l'ancien
	// SpawnWave) les éparpillait sur des cibles différentes dès que le groupe était large — une
	// nuée, pas un assaut. Sans conséquence tant que le siège partait du joueur et visait autour
	// de lui ; visible dès qu'origine et cible sont distantes.
	AActor* Building = FindNearestBuilding(TargetLocation);
	const FVector MarchTarget = Building ? Building->GetActorLocation() : TargetLocation;

	// On ne spawne PAS ici : on met en file, et une créature apparaît toutes les SpawnStagger
	// secondes (#36). Six acteurs + six controllers + six requêtes de navigation dans le même
	// tick se voient au profileur ; étalés sur quelques frames, non.
	for (int32 i = 0; i < ToSpawn; ++i)
	{
		const float Angle = (2.f * PI * i) / FMath::Max(1, ToSpawn);
		const FVector Offset(FMath::Cos(Angle) * SpawnRadius, FMath::Sin(Angle) * SpawnRadius, 200.f);

		FHP_PendingSpawn Pending;
		Pending.Location = Origin + Offset;
		Pending.MarchTarget = MarchTarget;
		Pending.bCircling = bCirclingEnabled;
		Pending.OnSpawned = OnSpawned;
		PendingSpawns.Add(Pending);
	}

	// Première créature tout de suite : un assaut doit se voir partir, pas s'allumer une frame
	// plus tard.
	ProcessPendingSpawn();

	if (PendingSpawns.Num() > 0 && !World->GetTimerManager().IsTimerActive(PendingSpawnTimerHandle))
	{
		World->GetTimerManager().SetTimer(
			PendingSpawnTimerHandle, this, &AHP_SiegeSubsystem::ProcessPendingSpawn,
			FMath::Max(SpawnStagger, 0.01f), /*bLoop=*/true);
	}

	// On renvoie l'effectif ENGAGÉ (spawné + en file). L'appelant — un nid — paie pour l'assaut
	// qu'il a décidé, pas pour l'état d'avancement d'une file d'attente.
	return ToSpawn;
}

void AHP_SiegeSubsystem::ProcessPendingSpawn()
{
	if (PendingSpawns.Num() == 0)
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(PendingSpawnTimerHandle);
		}
		return;
	}

	const FHP_PendingSpawn Pending = PendingSpawns[0];
	PendingSpawns.RemoveAt(0, 1, EAllowShrinking::No);

	if (AFGCreature* Creature = SpawnAssaultCreature(Pending))
	{
		Spawned.Add(Creature);

		// Après l'ajout à `Spawned` : le rappel peut vouloir interroger le subsystem, il doit voir
		// un état cohérent.
		if (Pending.OnSpawned)
		{
			Pending.OnSpawned(Creature);
		}
	}
}

AFGCreature* AHP_SiegeSubsystem::SpawnAssaultCreature(const FHP_PendingSpawn& Pending)
{
	UWorld* World = GetWorld();
	if (!World || !CreatureClass)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	AFGCreature* Creature = World->SpawnActor<AFGCreature>(
		CreatureClass, Pending.Location, FRotator::ZeroRotator, SpawnParams);
	if (!Creature)
	{
		return nullptr;
	}

	// SANS CECI, LE JEU LES EFFACE. Une créature spawnée sans `AFGCreatureSpawner` est un ORPHELIN au
	// sens de `AFGCreature` (`mKillOrphanHandle`), donc une condamnée. Voir `AHP_Creature` pour le
	// détail des deux leviers et de ce qui reste non prouvé.
	AHP_Creature::EnsurePersistent(Creature);

	UHP_SiegeComponent* Siege = NewObject<UHP_SiegeComponent>(Creature);
	Siege->SetMarchTarget(Pending.MarchTarget);
	Siege->bUseCirclingBehavior = Pending.bCircling;
	Siege->RegisterComponent();

	return Creature;
}

AActor* AHP_SiegeSubsystem::FindNearestBuilding(const FVector& Origin) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	AFGBuildableSubsystem* BuildableSub = AFGBuildableSubsystem::Get(World);
	if (!BuildableSub)
	{
		return nullptr;
	}

	AActor* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();

	for (AFGBuildable* Buildable : BuildableSub->GetAllBuildablesRef())
	{
		if (!Buildable)
		{
			continue;
		}
		const float DistSq = FVector::DistSquared(Origin, Buildable->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Buildable;
		}
	}

	return Best;
}
