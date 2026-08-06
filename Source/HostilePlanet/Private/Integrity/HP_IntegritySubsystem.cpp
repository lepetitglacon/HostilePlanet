#include "Integrity/HP_IntegritySubsystem.h"

#include "Siege/HP_BuildingHealthComponent.h"
#include "Debug/HP_DebugHud.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Subsystem/SubsystemActorManager.h"

AHP_IntegritySubsystem* AHP_IntegritySubsystem::Get(const UObject* WorldContext)
{
	if (!GEngine || !WorldContext)
	{
		return nullptr;
	}

	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull))
	{
		if (USubsystemActorManager* Manager = World->GetSubsystem<USubsystemActorManager>())
		{
			return Manager->GetSubsystemActor<AHP_IntegritySubsystem>();
		}
	}
	return nullptr;
}

FName AHP_IntegritySubsystem::MakeBuildingKey(const AActor* Building)
{
	return IsValid(Building) ? FName(*Building->GetPathName()) : NAME_None;
}

void AHP_IntegritySubsystem::BeginPlay()
{
	Super::BeginPlay();

	// Une seule ligne, mais c'est elle qui rend le systeme observable : « 3 batiments abimes »
	// distingue « rien n'est casse » de « la memoire ne retient rien », deux situations qui se
	// ressemblent beaucoup quand on cherche un bug de persistance.
	FHP_DebugHud::RegisterSection(TEXT("integrity"), FHP_DebugSectionDelegate::CreateWeakLambda(
		this, [this](TArray<FString>& Out)
		{
			Out.Add(FString::Printf(TEXT("batiments abimes %d"), GetDamagedCount()));
		}));
}

void AHP_IntegritySubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FHP_DebugHud::UnregisterSection(TEXT("integrity"));
	Super::EndPlay(EndPlayReason);
}

void AHP_IntegritySubsystem::RestoreInto(UHP_BuildingHealthComponent* Health)
{
	if (!IsValid(Health))
	{
		return;
	}

	const FName Key = MakeBuildingKey(Health->GetOwner());
	if (const FHP_IntegritySaveData* State = Damaged.Find(Key))
	{
		Health->MaxHealth = State->MaxHealth;
		Health->SetIntegrity((State->MaxHealth > 0.f) ? (State->Health / State->MaxHealth) : 0.f);
	}
}

void AHP_IntegritySubsystem::Remember(const UHP_BuildingHealthComponent* Health)
{
	if (!IsValid(Health))
	{
		return;
	}

	AActor* Building = Health->GetOwner();
	const FName Key = MakeBuildingKey(Building);
	if (Key.IsNone())
	{
		return;
	}

	// Intact : il n'a rien a faire dans une table des abimes. C'est la regle qui garde le cout du
	// systeme proportionnel aux DEGATS et non a la taille de l'usine.
	if (Health->GetIntegrity() >= 1.f)
	{
		Damaged.Remove(Key);
		return;
	}

	FHP_IntegritySaveData& State = Damaged.FindOrAdd(Key);
	State.BuildingKey = Key;
	State.Building = Building;
	State.Health = Health->GetHealth();
	State.MaxHealth = Health->GetMaxHealth();
}

void AHP_IntegritySubsystem::Forget(const AActor* Building)
{
	Damaged.Remove(MakeBuildingKey(Building));
}

void AHP_IntegritySubsystem::PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	SavedDamaged.Reset(Damaged.Num());
	for (const TPair<FName, FHP_IntegritySaveData>& Pair : Damaged)
	{
		SavedDamaged.Add(Pair.Value);
	}
}

void AHP_IntegritySubsystem::PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	Damaged.Reset();

	for (const FHP_IntegritySaveData& Data : SavedDamaged)
	{
		// LA REFERENCE D'ABORD, LA CLE ENSUITE. Le jeu vient de restaurer les batiments et de
		// rebrancher les pointeurs serialises : `Building` est donc l'information sure, la ou le
		// chemin d'objet repose sur l'hypothese que l'acteur a retrouve le meme nom. Quand la
		// reference est la, on RECALCULE la cle a partir d'elle — ce qui rattrape au passage un
		// eventuel changement de nom.
		FHP_IntegritySaveData Restored = Data;

		if (AActor* Building = Data.Building.Get())
		{
			Restored.BuildingKey = MakeBuildingKey(Building);

			// Le composant est recree ICI et pas au premier coup suivant : un batiment charge et
			// abime doit produire au ralenti des la premiere seconde de la partie, sans attendre
			// qu'une creature vienne le retoucher.
			if (UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::FindOrAdd(Building))
			{
				Health->MaxHealth = Restored.MaxHealth;
				Health->SetIntegrity((Restored.MaxHealth > 0.f) ? (Restored.Health / Restored.MaxHealth) : 0.f);
			}
		}

		if (!Restored.BuildingKey.IsNone())
		{
			Damaged.Add(Restored.BuildingKey, Restored);
		}
		// Sans reference NI cle, l'entree est perdue : le batiment a ete demonte entre-temps, ou la
		// sauvegarde vient d'une version anterieure. On laisse tomber cette entree plutot que de
		// refuser de charger — un batiment qui redevient neuf est un moindre mal.
	}

	SavedDamaged.Reset();
}
