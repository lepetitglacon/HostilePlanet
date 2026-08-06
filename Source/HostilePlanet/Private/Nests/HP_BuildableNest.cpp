#include "Nests/HP_BuildableNest.h"

#include "Nests/HP_CreatureSpawner.h"
#include "Debug/HP_DebugHud.h"
#include "Threat/HP_ThreatSubsystem.h"
#include "Siege/HP_SiegeSubsystem.h"
#include "Creature/FGCreature.h"
#include "Hologram/FGFactoryHologram.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

TArray<TWeakObjectPtr<AHP_BuildableNest>> AHP_BuildableNest::ActiveNests;
bool AHP_BuildableNest::bAccumulationEnabled = true;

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
		TEXT("/Game/FactoryGame/Buildable/Factory/StorageContainerMk1/Mesh/StorageContainer_Mk1_static.StorageContainer_Mk1_static"));
	if (NestMesh.Succeeded())
	{
		Mesh->SetStaticMesh(NestMesh.Object);
	}

	// Défaut : le hog. FSoftObjectPath ne CHARGE pas l'asset (safe hors chargement), il pose juste
	// le pointeur ; le chargement réel se fait au BeginPlay via LoadSynchronous.
	CreatureClass = TSoftClassPtr<AFGCreature>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Character/Creature/Enemy/Hog/Char_Hog.Char_Hog_C")));
}

void AHP_BuildableNest::AccumulateStrength()
{
	if (!HasAuthority())
	{
		return;
	}

	// La menace RESSENTIE au nid : socle global + pression locale lissée (#19). C'est cette
	// méthode-là qu'il faut appeler, et pas GetThreat() — sinon tous les nids de la carte se
	// chargeraient à la même vitesse et la géographie ne voudrait plus rien dire.
	LastThreatSample = 0.f;
	if (const AHP_ThreatSubsystem* Threat = AHP_ThreatSubsystem::Get(this))
	{
		LastThreatSample = Threat->GetThreatAtLocation(GetActorLocation());
	}

	LastGainPerSecond = StrengthPerSecond + StrengthPerThreatPerSecond * LastThreatSample;

	// Le gain est calculé même quand l'accumulation est coupée : le HUD continue d'afficher ce
	// que le nid GAGNERAIT, ce qui permet de régler les coefficients jauge figée.
	if (!bAccumulationEnabled)
	{
		return;
	}

	AddStrength(LastGainPerSecond * FMath::Max(AccumulateInterval, 0.05f));

	// La decision se prend ici, au meme rythme que l'accumulation : c'est le seul moment ou la
	// force a pu changer, donc le seul ou le seuil a pu etre franchi. Un timer separe ne ferait
	// que verifier plus souvent une condition qui n'a pas bouge.
	TryLaunchAssault(/*bForce=*/false);
}

bool AHP_BuildableNest::ChooseTargetCell(FIntPoint& OutCell, FVector& OutLocation) const
{
	const AHP_ThreatSubsystem* Threat = AHP_ThreatSubsystem::Get(this);
	if (!Threat)
	{
		return false;
	}

	const FVector NestLocation = GetActorLocation();
	const float RangeSq = FMath::Square(FMath::Max(AttackRange, 1.f));

	const FHP_ThreatCell* BestCell = nullptr;
	FIntPoint BestKey = FIntPoint::ZeroValue;
	float BestScore = 0.f;

	for (const TPair<FIntPoint, FHP_ThreatCell>& Pair : Threat->GetGrid().GetCells())
	{
		if (Pair.Value.IsEmpty() || Pair.Value.Footprint <= 0.f)
		{
			continue;
		}

		const FVector CellCenter = FHP_ThreatGrid::CellCenter(Pair.Key);
		const float DistSq = FVector::DistSquared2D(CellCenter, NestLocation);
		if (DistSq > RangeSq)
		{
			continue;
		}

		// Empreinte divisée par la distance (en cellules, +1 pour ne pas exploser à distance
		// nulle). La décroissance est douce : à empreinte égale, deux fois plus loin = deux fois
		// moins attirant, ce qui laisse une grosse usine lointaine l'emporter sur un hangar
		// voisin — mais pas sur toute la carte.
		const float DistanceInCells = FMath::Sqrt(DistSq) / FHP_ThreatGrid::CellSizeCm;
		const float Score = Pair.Value.Footprint / (1.f + DistanceInCells);

		if (Score > BestScore)
		{
			BestScore = Score;
			BestCell = &Pair.Value;
			BestKey = Pair.Key;
		}
	}

	if (!BestCell)
	{
		return false;
	}

	OutCell = BestKey;

	// Z de la cible : celui du nid. La grille est une grille XY — elle ne sait pas à quelle
	// altitude se trouve l'usine, et de toute façon les créatures marchent au sol. Le vrai
	// bâtiment visé sera choisi par le siège autour de ce point.
	OutLocation = FHP_ThreatGrid::CellCenter(BestKey);
	OutLocation.Z = GetActorLocation().Z;
	return true;
}

int32 AHP_BuildableNest::TryLaunchAssault(bool bForce)
{
	if (!HasAuthority())
	{
		return 0;
	}

	if (!bForce && Strength < AttackThreshold)
	{
		return 0;
	}

	FIntPoint TargetCell;
	FVector TargetLocation;
	if (!ChooseTargetCell(TargetCell, TargetLocation))
	{
		// Rien à attaquer à portée : le nid GARDE sa force. Elle ne se perd pas, elle attend que
		// le joueur s'installe dans le coin — c'est ce qui fait qu'une usine posée près d'un vieux
		// nid déjà chargé se prend une attaque presque tout de suite.
		return 0;
	}

	AHP_SiegeSubsystem* Siege = AHP_SiegeSubsystem::Get(this);
	if (!Siege)
	{
		return 0;
	}

	// L'effectif découle de la force disponible : c'est ce qui fait qu'un gros nid frappe fort.
	const int32 Wanted = FMath::Clamp(
		FMath::FloorToInt(Strength / FMath::Max(StrengthPerCreature, 0.01f)),
		1, FMath::Max(1, MaxCreaturesPerAssault));

	const int32 Sent = Siege->LaunchAssault(GetActorLocation(), TargetLocation, Wanted);
	if (Sent <= 0)
	{
		// Plafond MaxAlive atteint : on ne dépense RIEN. Sans ça, un nid se viderait à répétition
		// en n'envoyant personne, et la carte se retrouverait avec des nids à zéro et aucune
		// créature — un système qui a l'air cassé alors qu'il se protège.
		return 0;
	}

	// On ne dépense que pour ce qui est réellement parti.
	AddStrength(-Sent * StrengthPerCreature);
	LastTargetCell = TargetCell;
	++AssaultCount;

	return Sent;
}

float AHP_BuildableNest::SetStrength(float NewStrength)
{
	Strength = FMath::Clamp(NewStrength, 0.f, MaxStrength);
	return Strength;
}

float AHP_BuildableNest::AddStrength(float Delta)
{
	return SetStrength(Strength + Delta);
}

bool AHP_BuildableNest::IsInTerritory(const FVector& Location) const
{
	// Distance 2D : le territoire est une zone de la CARTE, pas une sphère. Un joueur 200 m plus
	// haut sur une plateforme est toujours chez le nid — c'est la même logique que les colonnes
	// XY de la grille de menace.
	return FVector::DistSquared2D(Location, GetActorLocation()) <= FMath::Square(TerritoryRadius);
}

FString AHP_BuildableNest::FactionToString(EHP_NestFaction InFaction)
{
	switch (InFaction)
	{
	case EHP_NestFaction::Forest: return TEXT("foret");
	case EHP_NestFaction::Desert: return TEXT("desert");
	case EHP_NestFaction::Cave:   return TEXT("grottes");
	case EHP_NestFaction::Swamp:  return TEXT("marais");
	default:                      return TEXT("neutre");
	}
}

int32 AHP_BuildableNest::GetAliveCreatureCount() const
{
	// On demande au spawner vanilla plutot que de tenir notre propre compte : c'est lui qui gere
	// deja spawn, despawn par distance et respawn. Deux comptages finiraient par diverger.
	if (!mSpawner)
	{
		return 0;
	}

	int32 Alive = 0;
	for (const AFGCreature* Creature : mSpawner->GetCreatures())
	{
		if (IsValid(Creature))
		{
			++Alive;
		}
	}
	return Alive;
}

const TArray<TWeakObjectPtr<AHP_BuildableNest>>& AHP_BuildableNest::GetAllNests()
{
	return ActiveNests;
}

AHP_BuildableNest* AHP_BuildableNest::FindNearest(const FVector& Location)
{
	AHP_BuildableNest* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();

	for (const TWeakObjectPtr<AHP_BuildableNest>& Weak : ActiveNests)
	{
		AHP_BuildableNest* Nest = Weak.Get();
		if (!IsValid(Nest))
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(Location, Nest->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Nest;
		}
	}

	return Best;
}

void AHP_BuildableNest::EnsureDebugHudSection()
{
	// Fournisseur STATIQUE, sans capture : il lit le registre. Un délégué capturant un nid
	// deviendrait pendant dès que ce nid-là serait démantelé, alors que la section, elle, doit
	// survivre à tous les nids.
	FHP_DebugHud::RegisterSection(TEXT("nests"), FHP_DebugSectionDelegate::CreateStatic(
		[](TArray<FString>& Out)
		{
			const TArray<TWeakObjectPtr<AHP_BuildableNest>>& Nests = GetAllNests();

			int32 Alive = 0;
			for (const TWeakObjectPtr<AHP_BuildableNest>& Weak : Nests)
			{
				if (Weak.IsValid())
				{
					++Alive;
				}
			}

			if (Alive == 0)
			{
				Out.Add(TEXT("aucun nid"));
				return;
			}

			if (!bAccumulationEnabled)
			{
				// Écrit en toutes lettres : une jauge figée sans explication passe pour un bug.
				Out.Add(TEXT("accumulation FIGEE (/nest auto on)"));
			}

			// Position du joueur pour les distances : prise sur le monde du premier nid valide,
			// le fournisseur n'ayant pas de contexte propre.
			FVector PlayerLocation = FVector::ZeroVector;
			bool bHasPlayer = false;
			for (const TWeakObjectPtr<AHP_BuildableNest>& Weak : Nests)
			{
				if (const AHP_BuildableNest* Nest = Weak.Get())
				{
					if (const UWorld* World = Nest->GetWorld())
					{
						if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
						{
							PlayerLocation = Pawn->GetActorLocation();
							bHasPlayer = true;
						}
					}
					break;
				}
			}

			Out.Add(FString::Printf(TEXT("%d nid(s)"), Alive));

			// Les plus proches d'abord : c'est celui sur lequel on est en train de tester.
			TArray<AHP_BuildableNest*> Sorted;
			Sorted.Reserve(Alive);
			for (const TWeakObjectPtr<AHP_BuildableNest>& Weak : Nests)
			{
				if (AHP_BuildableNest* Nest = Weak.Get())
				{
					Sorted.Add(Nest);
				}
			}
			Sorted.Sort([&PlayerLocation](const AHP_BuildableNest& A, const AHP_BuildableNest& B)
			{
				return FVector::DistSquared(PlayerLocation, A.GetActorLocation())
					 < FVector::DistSquared(PlayerLocation, B.GetActorLocation());
			});

			const int32 MaxLines = FMath::Min(4, Sorted.Num());
			for (int32 Index = 0; Index < MaxLines; ++Index)
			{
				const AHP_BuildableNest* Nest = Sorted[Index];
				const float Distance = bHasPlayer
					? FVector::Dist(PlayerLocation, Nest->GetActorLocation()) / 100.f
					: 0.f;

				// Petite jauge en texte : lire « ####------ » d'un coup d'œil est plus rapide
				// qu'interpréter « 41.7 » à chaque frame.
				const int32 Filled = FMath::RoundToInt(Nest->GetStrengthFraction() * 10.f);
				const FString Bar = FString::ChrN(Filled, TEXT('#')) + FString::ChrN(10 - Filled, TEXT('-'));

				// Le gain ET la menace qui le produit : sans les deux, on voit la jauge monter
				// sans savoir si c'est le socle de temps ou la pression du joueur qui l'alimente,
				// donc sans savoir quel coefficient toucher.
				Out.Add(FString::Printf(TEXT("  %s %5.1f/%.0f  %+.3f/s (menace %.1f)  %dmob  %-7s  %5.0fm%s"),
					*Bar, Nest->Strength, Nest->MaxStrength,
					Nest->LastGainPerSecond, Nest->LastThreatSample,
					Nest->GetAliveCreatureCount(),
					*FactionToString(Nest->Faction), Distance,
					(bHasPlayer && Nest->IsInTerritory(PlayerLocation)) ? TEXT("  <- chez lui") : TEXT("")));

				if (Nest->AssaultCount > 0)
				{
					Out.Add(FString::Printf(TEXT("      %d assaut(s), dernier vers (%d,%d)"),
						Nest->AssaultCount, Nest->LastTargetCell.X, Nest->LastTargetCell.Y));
				}
			}

			if (Sorted.Num() > MaxLines)
			{
				Out.Add(FString::Printf(TEXT("  ... %d de plus"), Sorted.Num() - MaxLines));
			}
		}));
}

void AHP_BuildableNest::BeginPlay()
{
	Super::BeginPlay();

	ActiveNests.Add(this);
	ActiveNests.RemoveAll([](const TWeakObjectPtr<AHP_BuildableNest>& Weak) { return !Weak.IsValid(); });

	if (!HasAuthority())
	{
		return;
	}

	// Accumulation de la jauge (#32). Timer et pas Tick : une jauge n'a pas besoin de 60 Hz, et
	// l'acteur n'a aucune autre raison de ticker.
	{
		const float Interval = FMath::Max(AccumulateInterval, 0.05f);
		GetWorld()->GetTimerManager().SetTimer(
			AccumulateTimerHandle, this, &AHP_BuildableNest::AccumulateStrength,
			Interval, /*bLoop=*/true, /*FirstDelay=*/Interval);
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
	ActiveNests.RemoveAll([this](const TWeakObjectPtr<AHP_BuildableNest>& Weak)
	{
		return !Weak.IsValid() || Weak.Get() == this;
	});

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(AccumulateTimerHandle);
	}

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
