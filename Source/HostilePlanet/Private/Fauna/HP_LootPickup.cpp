#include "Fauna/HP_LootPickup.h"

#include "Components/SceneComponent.h"
#include "Engine/World.h"

AHP_LootPickup::AHP_LootPickup()
{
	// Le tick ne sert qu'au vol : éteint au repos, allumé par Launch(), éteint à l'atterrissage.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void AHP_LootPickup::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// LA CORRECTION QUI JUSTIFIE LA CLASSE : le pickup vanilla est Static, donc indéplaçable.
	// Tous les composants passent Movable — le vol de la fontaine et l'aspiration du vacuum
	// deviennent de simples SetActorLocation.
	TInlineComponentArray<USceneComponent*> SceneComponents(this);
	for (USceneComponent* Component : SceneComponents)
	{
		Component->SetMobility(EComponentMobility::Movable);
	}
}

void AHP_LootPickup::Launch(const FVector& InVelocity)
{
	FlightVelocity = InVelocity;
	FlightSecondsLeft = 5.f;
	bInFlight = true;
	SetActorTickEnabled(true);
}

void AHP_LootPickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bInFlight)
	{
		SetActorTickEnabled(false);
		return;
	}

	UWorld* World = GetWorld();
	FlightSecondsLeft -= DeltaSeconds;
	FlightVelocity.Z -= 980.f * DeltaSeconds; // la gravité du jeu, intégrée à la main

	const FVector Start = GetActorLocation();
	const FVector End = Start + FlightVelocity * DeltaSeconds;

	// Trace sur le trajet du pas : le butin se POSE sur ce qu'il rencontre — sol, fondation,
	// toit de machine — au lieu de le traverser ou d'y rebondir sans fin.
	FHitResult Hit;
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(this);
	const bool bHit = World && World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, QueryParams);

	if (bHit || FlightSecondsLeft <= 0.f)
	{
		SetActorLocation(bHit ? Hit.Location + FVector(0.f, 0.f, 8.f) : End);
		bInFlight = false;
		SetActorTickEnabled(false);
		return;
	}

	SetActorLocation(End);
}
