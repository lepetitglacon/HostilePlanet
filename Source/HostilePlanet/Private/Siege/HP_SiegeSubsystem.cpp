#include "Siege/HP_SiegeSubsystem.h"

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
	}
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
	UWorld* World = GetWorld();
	if (!World || !CreatureClass)
	{
		return;
	}

	// Purge les créatures mortes, puis applique le garde-fou anti-surpopulation.
	Spawned.RemoveAll([](const TWeakObjectPtr<AFGCreature>& C) { return !C.IsValid(); });
	const int32 Budget = MaxAlive - Spawned.Num();
	if (Budget <= 0)
	{
		return;
	}
	const int32 ToSpawn = FMath::Min(CountPerWave, Budget);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	for (int32 i = 0; i < ToSpawn; ++i)
	{
		const float Angle = (2.f * PI * i) / FMath::Max(1, ToSpawn);
		const FVector Offset(FMath::Cos(Angle) * SpawnRadius, FMath::Sin(Angle) * SpawnRadius, 200.f);

		AFGCreature* Creature = World->SpawnActor<AFGCreature>(CreatureClass, SiegeOrigin + Offset, FRotator::ZeroRotator, SpawnParams);
		if (!Creature)
		{
			continue;
		}

		// Focus : la créature marche vers le bâtiment le plus proche et défonce ce qu'elle croise.
		AActor* Building = FindNearestBuilding(Creature->GetActorLocation());
		UHP_SiegeComponent* Siege = NewObject<UHP_SiegeComponent>(Creature);
		Siege->SetMarchTarget(Building ? Building->GetActorLocation() : SiegeOrigin);
		Siege->bUseCirclingBehavior = bCirclingEnabled;
		Siege->RegisterComponent();

		Spawned.Add(Creature);
	}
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
