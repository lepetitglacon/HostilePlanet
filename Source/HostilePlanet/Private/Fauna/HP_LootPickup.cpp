#include "Fauna/HP_LootPickup.h"

#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPLootPickup, Log, All);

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
	// LA PHYSIQUE D'ABORD : le mesh d'un drop vanilla SIMULE (c'est ainsi qu'il culbute au sol).
	// Un mesh simulé ignore les déplacements de la racine — c'est pour ça que la première
	// fontaine était invisible : la racine volait, le visuel restait par terre. On coupe toute
	// simulation AVANT le vol ; appelé dans la frame du spawn, rien n'a encore dérivé.
	TInlineComponentArray<UPrimitiveComponent*> Primitives(this);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		Primitive->SetSimulatePhysics(false);
	}

	FlightVelocity = InVelocity;
	FlightSecondsLeft = 5.f;
	bInFlight = true;
	SetActorTickEnabled(true);

	UE_LOG(LogHPLootPickup, Log, TEXT("[HP] Loot : decollage de %s a %s (v=%.0f/%.0f/%.0f, %d primitive(s) figee(s))."),
		*GetName(), *GetActorLocation().ToCompactString(), InVelocity.X, InVelocity.Y, InVelocity.Z, Primitives.Num());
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
		UE_LOG(LogHPLootPickup, Log, TEXT("[HP] Loot : %s pose a %s (%s)."),
			*GetName(), *GetActorLocation().ToCompactString(), bHit ? TEXT("contact") : TEXT("temps ecoule"));
		return;
	}

	SetActorLocation(End);
}
