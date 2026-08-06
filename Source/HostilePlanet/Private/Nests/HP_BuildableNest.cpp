#include "Nests/HP_BuildableNest.h"

#include "Nests/HP_CreatureSpawner.h"
#include "Debug/HP_DebugHud.h"
#include "Creature/FGCreature.h"
#include "Hologram/FGFactoryHologram.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

TArray<TWeakObjectPtr<AHP_BuildableNest>> AHP_BuildableNest::ActiveNests;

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

				Out.Add(FString::Printf(TEXT("  %s %5.1f/%.0f  %-7s  %5.0fm%s"),
					*Bar, Nest->Strength, Nest->MaxStrength,
					*FactionToString(Nest->Faction), Distance,
					(bHasPlayer && Nest->IsInTerritory(PlayerLocation)) ? TEXT("  <- chez lui") : TEXT("")));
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
	EnsureDebugHudSection();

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
	ActiveNests.RemoveAll([this](const TWeakObjectPtr<AHP_BuildableNest>& Weak)
	{
		return !Weak.IsValid() || Weak.Get() == this;
	});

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
