#include "Siege/HP_BuildingHealthComponent.h"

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

UHP_BuildingHealthComponent* UHP_BuildingHealthComponent::Find(const AActor* Building)
{
	// Const_cast assume : FindComponentByClass n'a pas de variante const, et lire l'integrite d'un
	// batiment ne doit PAS lui en attacher un. Sans cette fonction, afficher l'etat de 5 000
	// batiments intacts leur collerait 5 000 composants — l'inverse de « on stocke l'exception ».
	return Building ? const_cast<AActor*>(Building)->FindComponentByClass<UHP_BuildingHealthComponent>() : nullptr;
}

float UHP_BuildingHealthComponent::GetIntegrityOf(const AActor* Building)
{
	const UHP_BuildingHealthComponent* Health = Find(Building);
	return Health ? Health->GetIntegrity() : 1.f; // jamais touche = intact
}

float UHP_BuildingHealthComponent::GetProductionScaleOf(const AActor* Building)
{
	const UHP_BuildingHealthComponent* Health = Find(Building);
	return Health ? Health->GetProductionScale() : 1.f;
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

	const bool bWasBroken = IsBroken();

	CurrentHealth = FMath::Clamp(CurrentHealth - Amount, 0.f, MaxHealth);

	if (!IsBroken() || bWasBroken)
	{
		return false; // encore debout, ou deja hors service : pas de bascule
	}

	// LE BATIMENT N'EST PAS DETRUIT. C'est tout le sujet de la v0.3 : il reste la, en panne, avec
	// ses connexions, son contenu et sa place dans l'usine. Le joueur revient d'expedition et
	// trouve un probleme a regler, pas un trou. La reparation (#45) le remet en service.
	if (AActor* Owner = GetOwner())
	{
		OnBuildingBroken.Broadcast(Owner);
	}

	return true;
}

bool UHP_BuildingHealthComponent::Repair(float Amount)
{
	EnsureInitialized();

	const bool bWasBroken = IsBroken();

	CurrentHealth = FMath::Clamp(CurrentHealth + Amount, 0.f, MaxHealth);

	if (!bWasBroken || IsBroken())
	{
		return false;
	}

	if (AActor* Owner = GetOwner())
	{
		OnBuildingRepaired.Broadcast(Owner);
	}

	return true;
}

void UHP_BuildingHealthComponent::SetIntegrity(float NewIntegrity)
{
	EnsureInitialized();

	const bool bWasBroken = IsBroken();

	CurrentHealth = FMath::Clamp(NewIntegrity, 0.f, 1.f) * MaxHealth;

	// Les deux delegues passent par ici aussi : un cheat qui casse ou repare doit produire
	// exactement les memes effets qu'un coup de hog ou un coup de cle, sinon on teste autre chose
	// que ce qui arrivera en jeu.
	AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}

	if (!bWasBroken && IsBroken())
	{
		OnBuildingBroken.Broadcast(Owner);
	}
	else if (bWasBroken && !IsBroken())
	{
		OnBuildingRepaired.Broadcast(Owner);
	}
}
