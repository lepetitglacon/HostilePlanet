#include "Siege/HP_BuildingHealthComponent.h"

#include "Integrity/HP_MaintenanceKitDescriptor.h"
#include "Integrity/HP_IntegritySubsystem.h"
#include "Buildables/FGBuildable.h"
#include "FGRecipe.h"
#include "FGResourceSinkSubsystem.h"
#include "Resources/FGItemDescriptor.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"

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

int32 UHP_BuildingHealthComponent::GetFullRepairCostInKits(const AActor* Building)
{
	if (!IsValid(Building))
	{
		return 1;
	}

	const AFGBuildable* Buildable = Cast<AFGBuildable>(Building);
	const UWorld* World = Building->GetWorld();
	if (!Buildable || !World)
	{
		return 1;
	}

	TSubclassOf<UFGRecipe> Recipe = Buildable->GetBuiltWithRecipe();
	AFGResourceSinkSubsystem* Sink = AFGResourceSinkSubsystem::Get(Building->GetWorld());
	if (!Recipe || !Sink)
	{
		// Batiment sans recette connue (pose par un mod, un cheat, une ancienne sauvegarde) : on
		// facture le minimum plutot que de refuser la reparation. Un batiment irreparable serait
		// pire que gratuit.
		return 1;
	}

	// La VALEUR du batiment, en points du collecteur AWESOME. C'est la seule metrique que le jeu
	// applique deja a tous les items, y compris ceux qu'il ajoutera demain — ecrire notre propre
	// table de prix voudrait dire la maintenir a chaque mise a jour.
	int32 TotalPoints = 0;
	for (const FItemAmount& Ingredient : UFGRecipe::GetIngredients(Building, Recipe))
	{
		if (Ingredient.ItemClass)
		{
			TotalPoints += Sink->GetResourceSinkPointsForItem(Ingredient.ItemClass) * Ingredient.Amount;
		}
	}

	const int32 KitPoints = FMath::Max(1, Sink->GetResourceSinkPointsForItem(
		UHP_MaintenanceKitDescriptor::StaticClass()));

	const int32 Kits = FMath::CeilToInt((TotalPoints * RepairCostFraction) / KitPoints);

	// MINIMUM 1, toujours. Sinon 10 % d'une fondation arrondit a zero et toute la premiere moitie
	// de la partie se repare gratuitement — c'est-a-dire au moment ou le cout doit justement
	// pousser vers les defenses.
	return FMath::Max(1, Kits);
}

int32 UHP_BuildingHealthComponent::GetRepairCostInKits() const
{
	const int32 Full = GetFullRepairCostInKits(GetOwner());

	// Proportionnel a ce qui MANQUE : rafistoler une machine a peine ebrechee ne doit pas couter le
	// prix d'une remise a neuf, sinon le joueur laisse pourrir ses batiments jusqu'a 0 % pour
	// rentabiliser ses kits — exactement le comportement inverse de celui qu'on veut encourager.
	const float Missing = 1.f - GetIntegrity();
	return FMath::Max(1, FMath::CeilToInt(Full * Missing));
}

void UHP_BuildingHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	EnsureInitialized();

	// Le batiment reprend l'etat que le subsystem a garde pour LE LIEU (#43). Ce composant est
	// peut-etre le dixieme a occuper cet endroit depuis le debut de la partie : le world partition
	// l'a cree et detruit a chaque aller-retour du joueur.
	if (AHP_IntegritySubsystem* Registry = AHP_IntegritySubsystem::Get(this))
	{
		Registry->RestoreInto(this);
	}
}

void UHP_BuildingHealthComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// On rend l'etat AVANT de disparaitre. Sans ca, un mineur abime redeviendrait neuf des que le
	// joueur s'en eloigne assez pour decharger sa cellule — ce qui viderait de son sens tout le
	// harcelement hors champ.
	if (AHP_IntegritySubsystem* Registry = AHP_IntegritySubsystem::Get(this))
	{
		Registry->Remember(this);
	}

	Super::EndPlay(EndPlayReason);
}

void UHP_BuildingHealthComponent::NotifyRegistry()
{
	// Un seul point d'entree pour les trois chemins (degats, reparation, cheat) : le registre doit
	// etre a jour a l'instant meme, pas au prochain dechargement — le poste de maintenance (#60)
	// lira cette table pendant que le joueur regarde son ecran.
	if (AHP_IntegritySubsystem* Registry = AHP_IntegritySubsystem::Get(this))
	{
		Registry->Remember(this);
	}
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

	NotifyRegistry();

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

	NotifyRegistry();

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
	NotifyRegistry();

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
