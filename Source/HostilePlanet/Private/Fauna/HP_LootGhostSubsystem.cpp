#include "Fauna/HP_LootGhostSubsystem.h"

#include "FGItemPickup.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"

void AHP_LootGhostSubsystem::BeginPlay()
{
	Super::BeginPlay();

	// Serveur uniquement : la collision fait autorité là-bas, les clients la répliquent.
	if (HasAuthority())
	{
		GetWorldTimerManager().SetTimer(SweepTimerHandle, this, &AHP_LootGhostSubsystem::GhostSweep, SweepPeriod, /*bLoop=*/true);
	}
}

void AHP_LootGhostSubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SweepTimerHandle);
	Super::EndPlay(EndPlayReason);
}

void AHP_LootGhostSubsystem::GhostSweep()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Re-balayer un pickup déjà traité est inoffensif (l'appel est idempotent) : pas de registre
	// à tenir, donc pas de registre qui ment.
	for (TActorIterator<AFGItemPickup> It(World); It; ++It)
	{
		AFGItemPickup* Pickup = *It;
		if (!IsValid(Pickup) || Pickup->HasAnyFlags(RF_WasLoaded))
		{
			continue;
		}
		if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Pickup->GetRootComponent()))
		{
			Root->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		}
	}
}
