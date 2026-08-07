#include "Siege/HP_SiegeSubsystem.h"

#include "Siege/HP_SiegeComponent.h"

#include "Creature/FGCreature.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Subsystem/SubsystemActorManager.h"

AHP_SiegeSubsystem* AHP_SiegeSubsystem::Get(const UObject* WorldContext)
{
	if (!GEngine || !WorldContext)
	{
		return nullptr;
	}

	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull))
	{
		if (USubsystemActorManager* Manager = World->GetSubsystem<USubsystemActorManager>())
		{
			return Manager->GetSubsystemActor<AHP_SiegeSubsystem>();
		}
	}
	return nullptr;
}

void AHP_SiegeSubsystem::SetCirclingEnabled(bool bEnabled)
{
	bCirclingEnabled = bEnabled;

	// Applique aussi aux créatures déjà sur le terrain : on veut voir la différence tout de suite.
	for (const TWeakObjectPtr<AFGCreature>& Weak : Spawned)
	{
		if (AFGCreature* Creature = Weak.Get())
		{
			if (UHP_SiegeComponent* Siege = Creature->FindComponentByClass<UHP_SiegeComponent>())
			{
				Siege->bUseCirclingBehavior = bEnabled;
			}
		}
	}
}

TArray<FString> AHP_SiegeSubsystem::GetDebugReport(int32 MaxLines)
{
	TArray<FString> Lines;

	for (const TWeakObjectPtr<AFGCreature>& Weak : Spawned)
	{
		if (Lines.Num() >= MaxLines)
		{
			break;
		}
		if (AFGCreature* Creature = Weak.Get())
		{
			if (UHP_SiegeComponent* Siege = Creature->FindComponentByClass<UHP_SiegeComponent>())
			{
				Lines.Add(Siege->GetDebugStatus());
			}
		}
	}

	if (Lines.Num() == 0)
	{
		Lines.Add(TEXT("Aucune creature de siege vivante."));
	}
	return Lines;
}
