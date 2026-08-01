#include "Siege/HP_BuildingHealthComponent.h"

#include "FGDismantleInterface.h"
#include "GameFramework/Actor.h"

UHP_BuildingHealthComponent::UHP_BuildingHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UHP_BuildingHealthComponent* UHP_BuildingHealthComponent::FindOrAdd(AActor* Building)
{
	if (!Building)
	{
		return nullptr;
	}

	if (UHP_BuildingHealthComponent* Existing = Building->FindComponentByClass<UHP_BuildingHealthComponent>())
	{
		return Existing;
	}

	UHP_BuildingHealthComponent* Comp = NewObject<UHP_BuildingHealthComponent>(Building);
	Comp->RegisterComponent();
	Comp->EnsureInitialized();
	return Comp;
}

void UHP_BuildingHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureInitialized();
}

void UHP_BuildingHealthComponent::EnsureInitialized()
{
	if (!bInitialized)
	{
		CurrentHealth = MaxHealth;
		bInitialized = true;
	}
}

bool UHP_BuildingHealthComponent::ApplyDamage(float Amount)
{
	EnsureInitialized();

	CurrentHealth -= Amount;
	if (CurrentHealth > 0.f)
	{
		return false;
	}

	CurrentHealth = 0.f;

	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return true;
	}

	OnBuildingDestroyed.Broadcast(Owner);

	// Destruction propre : nettoie connexions/circuits/effets. Fallback Destroy() si pas d'interface.
	if (Owner->GetClass()->ImplementsInterface(UFGDismantleInterface::StaticClass()))
	{
		IFGDismantleInterface::Execute_Dismantle(Owner);
	}
	else
	{
		Owner->Destroy();
	}

	return true;
}
