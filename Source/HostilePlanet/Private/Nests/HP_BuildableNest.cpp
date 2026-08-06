#include "Nests/HP_BuildableNest.h"

#include "Nests/HP_CreatureSpawner.h"
#include "Creature/FGCreature.h"
#include "Hologram/FGFactoryHologram.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/Pawn.h"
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

	// Silhouette provisoire : un rocher du jeu. Le nid etait invisible une fois pose, donc
	// introuvable sur le terrain. On emprunte un mesh existant plutot que d'attendre Blender —
	// la regle du projet est que le chantier mesh ne bloque jamais le gameplay.
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("NestMesh"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> NestMesh(
		TEXT("/Game/FactoryGame/Buildable/Factory/StorageContainerMk1/Mesh/StorageContainerMk1_static.StorageContainerMk1_static"));
	if (NestMesh.Succeeded())
	{
		Mesh->SetStaticMesh(NestMesh.Object);
	}
	// ⚠️ Un chemin d'asset faux ici ne casse RIEN au build : le nid sort simplement invisible, et
	// l'erreur ne se voit que dans le log du cook (« CDO Constructor ... Failed to find »). C'est
	// arrive une fois. Toute modification de ce chemin se relit dans ce log, pas dans le jeu.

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
	if (!mSpawner)
	{
		SpawnNestSpawner();
	}

	// La logique de nid est un composant, attaché ici comme elle l'est aux spawners de la carte.
	// Le buildable ne fait que le porter et lui désigner son spawner.
	Nest = UHP_NestComponent::FindOrAdd(this);
	if (Nest)
	{
		Nest->SetLinkedSpawner(mSpawner);
	}
}

void AHP_BuildableNest::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Démantèlement -> pas de créatures orphelines. Sur un simple quit/teardown le moteur nettoie
	// tout seul, inutile de toucher au spawner.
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
