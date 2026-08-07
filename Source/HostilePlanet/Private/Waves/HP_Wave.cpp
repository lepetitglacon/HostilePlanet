#include "Waves/HP_Wave.h"

#include "Creature/FGCreature.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"

AHP_Wave::AHP_Wave()
{
	// ⚠️ SANS COMPOSANT RACINE, UN ACTEUR N'A PAS DE POSITION — et rien ne le signale.
	//
	// `AActor::SetActorLocation()` délègue au RootComponent : sans lui elle ne fait RIEN et renvoie
	// false (qu'on ne lit pas). Pire, `GetActorLocation()` renvoie alors `FVector::ZeroVector`. Une
	// vague sans racine reste donc éternellement à l'origine du monde : elle n'avance jamais, sa
	// distance restante est sa distance à (0,0,0), et elle se matérialise là-bas — des créatures
	// qui apparaissent à l'autre bout de la carte, sans le moindre message d'erreur.
	//
	// Le piège est d'autant plus discret que la vague n'a AUCUN besoin visuel : on croit qu'un
	// acteur nu suffit puisqu'on ne veut ni mesh, ni collision. Mais la position elle-même est
	// portée par un composant, pas par l'acteur.
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("WaveRoot"));

	// Pas de tick : le subsystem passe sur toutes les vagues à 1 Hz (voir AHP_WaveSubsystem). Un
	// tick par vague ferait travailler le moteur soixante fois par seconde pour avancer un point
	// de 300 cm/s — la même erreur que les timers par nid corrigés en #34.
	PrimaryActorTick.bCanEverTick = false;

	// Aucune présence physique : une vague n'est ni visible, ni touchable, ni un obstacle. Elle
	// n'existe que comme position sur la carte.
	SetActorEnableCollision(false);
	SetHidden(true);

	// ⚠️ Rien ici ne concerne le world partition, et c'est VOULU (voir l'en-tête). `bIsSpatiallyLoaded`
	// n'existe pas en Shipping ; c'est l'absence d'`Owner` au spawn qui fait vivre la vague.
}

float AHP_Wave::GetRemainingDistance() const
{
	return FVector::Dist2D(GetActorLocation(), TargetLocation);
}

bool AHP_Wave::AdvanceBy(float Distance)
{
	const FVector Current = GetActorLocation();
	const FVector ToTarget = TargetLocation - Current;

	// Distance 2D : la vague vole en ligne droite au-dessus du relief, sans jamais suivre le
	// terrain. Compter le Z ferait « rallonger » un trajet qui traverse une montagne, pour un
	// voyage qui n'est de toute façon pas physique.
	const float Remaining = ToTarget.Size2D();
	if (Remaining <= Distance || Remaining <= KINDA_SMALL_NUMBER)
	{
		SetActorLocation(TargetLocation);
		return true;
	}

	const FVector Step = FVector(ToTarget.X, ToTarget.Y, 0.f).GetSafeNormal() * Distance;
	SetActorLocation(Current + Step);
	return false;
}

void AHP_Wave::RegisterCreature(AFGCreature* Creature)
{
	if (!IsValid(Creature))
	{
		return;
	}

	Creatures.Add(Creature);
	bHasSpawned = true;
}

int32 AHP_Wave::CountAliveCreatures()
{
	Creatures.RemoveAll([](const TWeakObjectPtr<AFGCreature>& C) { return !C.IsValid(); });
	return Creatures.Num();
}

void AHP_Wave::Finish(EHP_WaveOutcome InOutcome)
{
	State = EHP_WaveState::Finished;
	Outcome = InOutcome;
}

FString AHP_Wave::GetStateLabel() const
{
	switch (State)
	{
	case EHP_WaveState::Traveling:    return TEXT("en route");
	case EHP_WaveState::Resolving:    return TEXT("assaut a distance");
	case EHP_WaveState::Materialized: return TEXT("sur place");
	case EHP_WaveState::Finished:     return TEXT("terminee");
	default:                          return TEXT("?");
	}
}

FString AHP_Wave::GetOutcomeLabel() const
{
	switch (Outcome)
	{
	case EHP_WaveOutcome::Repelled:    return TEXT("repoussee");
	case EHP_WaveOutcome::Killed:      return TEXT("aneantie");
	case EHP_WaveOutcome::NothingLeft: return TEXT("plus rien a casser");
	case EHP_WaveOutcome::Cancelled:   return TEXT("annulee");
	default:                           return TEXT("en cours");
	}
}
