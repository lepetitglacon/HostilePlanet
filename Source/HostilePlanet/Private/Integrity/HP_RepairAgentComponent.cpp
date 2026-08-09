#include "Integrity/HP_RepairAgentComponent.h"

#include "Core/HP_ModConfiguration.h"

#include "Integrity/HP_BuildableMaintenanceStation.h"
#include "Integrity/HP_IntegritySubsystem.h"
#include "Siege/HP_BuildingHealthComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPRepairAgent, Log, All);

UHP_RepairAgentComponent::UHP_RepairAgentComponent()
{
	// Aucun tick : la ronde est un timer, et un timer ne tourne que quand elle est allumée.
	PrimaryComponentTick.bCanEverTick = false;
}

void UHP_RepairAgentComponent::ApplyConfig()
{
	FHP_Config Config;
	if (!UHP_ModConfiguration::Read(this, Config))
	{
		// Read() a deja logue la raison. On garde les valeurs par defaut du C++.
		return;
	}

	RepairRadius = Config.Maintenance.RepairRadius;
	RepairInterval = Config.Maintenance.RepairInterval;
}

void UHP_RepairAgentComponent::BeginPlay()
{
	Super::BeginPlay();

	// AVANT toute ronde : RepairInterval sert de période au timer, il doit être bon dès le départ.
	ApplyConfig();
}

void UHP_RepairAgentComponent::SetHomeStation(AHP_BuildableMaintenanceStation* Station)
{
	HomeStation = Station;
}

void UHP_RepairAgentComponent::SetRoundActive(bool bActive)
{
	if (bRoundActive == bActive)
	{
		return;
	}

	bRoundActive = bActive;

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (bRoundActive)
	{
		World->GetTimerManager().SetTimer(
			RepairTimerHandle, this, &UHP_RepairAgentComponent::RepairTick,
			FMath::Max(RepairInterval, 1.f), /*bLoop=*/true);
	}
	else
	{
		World->GetTimerManager().ClearTimer(RepairTimerHandle);
		LastShortageTarget = nullptr;
	}
}

void UHP_RepairAgentComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RepairTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void UHP_RepairAgentComponent::RepairTick()
{
	TryRepairOne();
}

bool UHP_RepairAgentComponent::TryRepairOne()
{
	AActor* Agent = GetOwner();
	AHP_BuildableMaintenanceStation* Station = HomeStation.Get();
	if (!Agent || !Station)
	{
		return false;
	}

	AHP_IntegritySubsystem* Integrity = AHP_IntegritySubsystem::Get(this);
	if (!Integrity || Integrity->GetDamagedCount() == 0)
	{
		return false;
	}

	// Le rayon part de l'AGENT : c'est ce qui fera la différence entre un poste posé une fois et un
	// rumba qui emmène sa portée sous les machines.
	UHP_BuildingHealthComponent* Health = nullptr;
	AActor* Target = Integrity->FindMostDamagedNear(
		Agent->GetActorLocation(), RepairRadius, Health, /*Ignore=*/Station);

	if (!Target)
	{
		return false;
	}

	// Le composant peut manquer si seul le registre se souvient du bâtiment : FindOrAdd le recrée,
	// et RestoreInto (déclenché à sa création) lui rend l'état mémorisé AVANT qu'on lise le prix.
	if (!Health)
	{
		Health = UHP_BuildingHealthComponent::FindOrAdd(Target);
		if (!Health)
		{
			return false;
		}
	}

	// LE MÊME PRIX QUE /repair (proportionnel au manque, barème par phase) : plusieurs chemins de
	// réparation, une seule économie.
	const int32 Cost = FMath::Max(1, Health->GetRepairCostInKits());

	if (!Station->ConsumeKits(Cost))
	{
		// La pénurie se dit UNE fois par cible, pas toutes les 5 secondes.
		if (LastShortageTarget != Target)
		{
			LastShortageTarget = Target;
			UE_LOG(LogHPRepairAgent, Log,
				TEXT("[HP] Agent d'entretien : %d kit(s) en stock, %d requis pour %s — en attente de livraison."),
				Station->GetKitCount(), Cost, *Target->GetName());
		}
		return false;
	}

	Health->SetIntegrity(1.f);
	LastShortageTarget = nullptr;

	++RepairedTotal;
	KitsSpentTotal += Cost;
	Station->NotifyRepairDone(Cost);

	UE_LOG(LogHPRepairAgent, Log,
		TEXT("[HP] Agent d'entretien : %s remis a neuf (%d kit(s), %d repare(s) par cet agent)."),
		*Target->GetName(), Cost, RepairedTotal);

	return true;
}
