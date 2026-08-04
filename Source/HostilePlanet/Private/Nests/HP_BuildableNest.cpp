#include "Nests/HP_BuildableNest.h"

#include "Nests/HP_CreatureSpawner.h"
#include "Creature/FGCreature.h"
#include "Hologram/FGFactoryHologram.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

AHP_BuildableNest::AHP_BuildableNest()
{
	PrimaryActorTick.bCanEverTick = false;

	// Sans hologramme -> crash à la build gun. Hologramme d'usine = posé à plat sol/fondations.
	mHologramClass = AFGFactoryHologram::StaticClass();

	// Clearance placeholder ~4x4x3 m (cm). À recaler sur l'empreinte du mesh quand il existera.
	{
		FFGClearanceData Clearance;
		Clearance.Type = EClearanceType::CT_Default;
		Clearance.ClearanceBox = FBox(FVector(-200.f, -200.f, 0.f), FVector(200.f, 200.f, 300.f));
		mClearanceData.Add(Clearance);
	}

	mDisplayName = FText::FromString(TEXT("Nid alien"));

	// Défaut : le hog. FSoftObjectPath ne CHARGE pas l'asset (safe hors chargement), il pose juste
	// le pointeur ; le chargement réel se fait au BeginPlay via LoadSynchronous.
	CreatureClass = TSoftClassPtr<AFGCreature>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Character/Creature/Enemy/Hog/Char_Hog.Char_Hog_C")));
}

void AHP_BuildableNest::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority())
	{
		return;
	}
	// Déjà présent après un rechargement de save : on ne double pas le spawner.
	if (mSpawner)
	{
		return;
	}
	SpawnNestSpawner();
}

void AHP_BuildableNest::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Démantèlement (acteur détruit) -> pas de créatures orphelines. Sur un simple quit/level teardown
	// le moteur nettoie tout seul, inutile de toucher au spawner.
	if (HasAuthority() && EndPlayReason == EEndPlayReason::Destroyed && mSpawner)
	{
		mSpawner->DestroyCreatures();
		mSpawner->Destroy();
		mSpawner = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void AHP_BuildableNest::SpawnNestSpawner()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	TSubclassOf<AFGCreature> ResolvedClass = CreatureClass.LoadSynchronous();
	if (!ResolvedClass)
	{
		return;
	}

	// Spawn différé : ConfigureNest DOIT passer avant BeginPlay du spawner (il y peuple ses données).
	const FTransform SpawnTransform(FRotator::ZeroRotator, GetActorLocation());
	AHP_CreatureSpawner* Spawner = World->SpawnActorDeferred<AHP_CreatureSpawner>(
		AHP_CreatureSpawner::StaticClass(), SpawnTransform, this, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Spawner)
	{
		return;
	}
	Spawner->ConfigureNest(ResolvedClass, MinCreatures, MaxCreatures, SpawnRadius);
	UGameplayStatics::FinishSpawningActor(Spawner, SpawnTransform);

	// Navmesh autour du nid, sinon les créatures n'ont nulle part où apparaître.
	Spawner->RegisterAsNavigationInvoker(true);

	mSpawner = Spawner;
}
