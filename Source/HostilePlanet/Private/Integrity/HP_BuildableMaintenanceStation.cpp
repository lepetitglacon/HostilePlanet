#include "Integrity/HP_BuildableMaintenanceStation.h"

#include "Integrity/HP_IntegritySubsystem.h"
#include "Integrity/HP_MaintenanceKitDescriptor.h"
#include "Siege/HP_BuildingHealthComponent.h"

#include "FGInventoryComponent.h"
#include "FGFactoryConnectionComponent.h"
#include "Hologram/FGFactoryHologram.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPMaintenance, Log, All);

AHP_BuildableMaintenanceStation::AHP_BuildableMaintenanceStation()
{
	// Conteneur Mk1 : mesh complet en un bloc, VISIBLE sans coquille BP (même choix que la source
	// de munitions, qui utilise le Mk2 — un coup d'œil suffit à les distinguer).
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StationMesh"));
	RootComponent = Mesh;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> StationMesh(
		TEXT("/Game/FactoryGame/Buildable/Factory/StorageContainerMk1/Mesh/StorageContainerMk1_static.StorageContainerMk1_static"));
	if (StationMesh.Succeeded())
	{
		Mesh->SetStaticMesh(StationMesh.Object);
	}

	// Hologramme d'usine : pose à plat, orientation de machine (piège n°3 du skill buildable).
	mHologramClass = AFGFactoryHologram::StaticClass();

	{
		FFGClearanceData Clearance;
		Clearance.Type = EClearanceType::CT_Default;
		// Empreinte du conteneur Mk1 (~5,4 x 5,4 m au sol, 4 m de haut).
		Clearance.ClearanceBox = FBox(FVector(-270.f, -270.f, 0.f), FVector(270.f, 270.f, 400.f));
		mClearanceData.Add(Clearance);
	}

	mDisplayName = FText::FromString(TEXT("Poste de maintenance"));
	mDescription = FText::FromString(
		TEXT("Repare automatiquement les batiments abimes a portee, tant qu'il est alimente en kits de maintenance."));

	KitInventory = CreateDefaultSubobject<UFGInventoryComponent>(TEXT("KitInventory"));

	Input0 = CreateDefaultSubobject<UFGFactoryConnectionComponent>(TEXT("Input0"));
	Input0->SetupAttachment(Mesh);
	Input0->SetRelativeLocation(FVector(-280.f, 0.f, 100.f));
	Input0->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	Input0->SetDirection(EFactoryConnectionDirection::FCD_INPUT);
	Input0->SetConnectorClearance(100.f);
}

void AHP_BuildableMaintenanceStation::BeginPlay()
{
	Super::BeginPlay();

	if (KitInventory)
	{
		// Deux emplacements, kits uniquement : le poste est un consommateur, pas un coffre.
		KitInventory->Resize(2);
		KitInventory->SetAllowedItemOnIndex(0, UHP_MaintenanceKitDescriptor::StaticClass());
		KitInventory->SetAllowedItemOnIndex(1, UHP_MaintenanceKitDescriptor::StaticClass());
	}

	// Le tapis pousse directement dans l'inventaire de kits.
	if (Input0 && KitInventory)
	{
		Input0->SetInventory(KitInventory);
	}

	if (HasAuthority())
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				RepairTimerHandle, this, &AHP_BuildableMaintenanceStation::RepairTick,
				FMath::Max(RepairInterval, 1.f), /*bLoop=*/true);
		}
	}
}

void AHP_BuildableMaintenanceStation::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RepairTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

int32 AHP_BuildableMaintenanceStation::GetKitCount() const
{
	return KitInventory ? KitInventory->GetNumItems(UHP_MaintenanceKitDescriptor::StaticClass()) : 0;
}

void AHP_BuildableMaintenanceStation::RepairTick()
{
	AHP_IntegritySubsystem* Integrity = AHP_IntegritySubsystem::Get(this);
	if (!Integrity || Integrity->GetDamagedCount() == 0)
	{
		return;
	}

	const FVector Here = GetActorLocation();
	const float RadiusSq = RepairRadius * RepairRadius;

	// LE PLUS ABÎMÉ D'ABORD, pas le plus proche : c'est le tri qui rend le plus de production.
	AActor* Best = nullptr;
	UHP_BuildingHealthComponent* BestHealth = nullptr;
	float BestIntegrity = 1.f;

	for (const TPair<FName, FHP_IntegritySaveData>& Pair : Integrity->GetDamaged())
	{
		AActor* Building = Pair.Value.Building;
		if (!IsValid(Building) || Building == this)
		{
			continue; // acteur non chargé : hors de portée du poste, par définition
		}
		if (FVector::DistSquared(Here, Building->GetActorLocation()) > RadiusSq)
		{
			continue;
		}

		// La vérité vivante d'abord (composant), la mémoire ensuite : un bâtiment chargé peut
		// avoir bougé depuis le dernier Remember.
		UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::Find(Building);
		const float BuildingIntegrity = Health ? Health->GetIntegrity()
			: (Pair.Value.MaxHealth > 0.f ? Pair.Value.Health / Pair.Value.MaxHealth : 1.f);

		if (BuildingIntegrity < BestIntegrity)
		{
			BestIntegrity = BuildingIntegrity;
			Best = Building;
			BestHealth = Health;
		}
	}

	if (!Best || BestIntegrity >= 1.f)
	{
		return;
	}

	// Le composant peut ne pas exister si seul le registre se souvient : FindOrAdd le recrée, et
	// RestoreInto (déclenché à sa création) lui rend l'état mémorisé avant qu'on lise le prix.
	if (!BestHealth)
	{
		BestHealth = UHP_BuildingHealthComponent::FindOrAdd(Best);
		if (!BestHealth)
		{
			return;
		}
	}

	// LE MÊME PRIX QUE /repair (proportionnel au manque, barème par phase) : deux chemins de
	// réparation, une seule économie.
	const int32 Cost = FMath::Max(1, BestHealth->GetRepairCostInKits());
	const int32 Kits = GetKitCount();

	if (Kits < Cost)
	{
		// La pénurie se dit UNE fois par cible, pas toutes les 5 secondes.
		if (LastShortageTarget != Best)
		{
			LastShortageTarget = Best;
			UE_LOG(LogHPMaintenance, Log,
				TEXT("[HP] Poste de maintenance : %d kit(s) en stock, %d requis pour %s — en attente de livraison."),
				Kits, Cost, *Best->GetName());
		}
		return;
	}

	KitInventory->Remove(UHP_MaintenanceKitDescriptor::StaticClass(), Cost);
	BestHealth->SetIntegrity(1.f);
	LastShortageTarget = nullptr;

	++RepairedTotal;
	KitsSpentTotal += Cost;

	UE_LOG(LogHPMaintenance, Log, TEXT("[HP] Poste de maintenance : %s remis a neuf (%d kit(s), %d repare(s) au total)."),
		*Best->GetName(), Cost, RepairedTotal);
}
