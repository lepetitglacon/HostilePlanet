#include "Katana/HP_SlashWave.h"

#include "DamageTypes/FGPointDamageType.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"

DEFINE_LOG_CATEGORY(LogHPKatana);

AHP_SlashWave::AHP_SlashWave()
{
	PrimaryActorTick.bCanEverTick = true;

	// Pas de composant de collision : l'onde détecte par sweep dans Tick, elle n'a
	// besoin que d'un transform pour voyager.
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));
	RootComponent->SetMobility(EComponentMobility::Movable);
}

void AHP_SlashWave::Init(AController* InInstigatorController, float InRange, float InSpeed, float InDamage, float InHalfWidth)
{
	InstigatorController = InInstigatorController;
	Range = InRange;
	Speed = InSpeed;
	Damage = InDamage;
	HalfWidth = InHalfWidth;

	// NewObject et pas ConstructorHelpers : on est hors constructeur, et le montant
	// de dégâts est passé à ProcessDamage -> pas besoin d'un asset configuré.
	DamageType = NewObject<UFGPointDamageType>(this);
}

void AHP_SlashWave::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UWorld* World = GetWorld();
	if (!World || !DamageType)
	{
		Destroy();
		return;
	}

	// Avance de la frame, bornée à la portée restante.
	const float Step = FMath::Min(Speed * DeltaSeconds, Range - Traveled);
	const FVector Start = GetActorLocation();
	const FVector End = Start + GetActorForwardVector() * Step;

	// Seuls les pawns sont testés : l'onde traverse les murs par design.
	FCollisionObjectQueryParams ObjectParams;
	ObjectParams.AddObjectTypesToQuery(ECC_Pawn);

	FCollisionQueryParams QueryParams(FName(TEXT("HPSlashWave")), /*bTraceComplex*/ false, this);
	if (InstigatorController.IsValid())
	{
		QueryParams.AddIgnoredActor(InstigatorController->GetPawn());
	}

	TArray<FHitResult> Hits;
	World->SweepMultiByObjectType(Hits, Start, End, GetActorQuat(), ObjectParams,
		FCollisionShape::MakeBox(FVector(10.f, HalfWidth, HalfHeight)), QueryParams);

	for (const FHitResult& Hit : Hits)
	{
		AActor* HitActor = Hit.GetActor();
		if (!HitActor || AlreadyHit.Contains(HitActor))
		{
			continue;
		}
		AlreadyHit.Add(HitActor);
		++HitCount;
		DamageType->ProcessDamage(Hit, InstigatorController.Get(), this, Damage, TArray<AActor*>());
	}

	SetActorLocation(End);
	Traveled += Step;
	if (Traveled >= Range - UE_KINDA_SMALL_NUMBER)
	{
		Destroy();
	}
}

void AHP_SlashWave::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UE_LOG(LogHPKatana, Log, TEXT("[HP] Onde de coupe dissipee : %d touche(s) sur %.0f cm."), HitCount, Traveled);
	Super::EndPlay(EndPlayReason);
}
