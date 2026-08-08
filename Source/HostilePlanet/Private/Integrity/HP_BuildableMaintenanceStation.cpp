#include "Integrity/HP_BuildableMaintenanceStation.h"

#include "Integrity/HP_IntegritySubsystem.h"
#include "Integrity/HP_MaintenanceKitDescriptor.h"
#include "Siege/HP_BuildingHealthComponent.h"

#include "FGInventoryComponent.h"
#include "FGFactoryConnectionComponent.h"
#include "Resources/FGItemDescriptor.h"
#include "Hologram/FGFactoryHologram.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPMaintenance, Log, All);

AHP_BuildableMaintenanceStation::AHP_BuildableMaintenanceStation()
{
	// L'ATELIER D'ÉQUIPEMENT : c'est là que le joueur fabrique son outil de réparation à main, donc
	// l'établi dit ce que le bâtiment est. Mesh complet en un bloc, VISIBLE sans coquille BP (même
	// choix que la source de munitions). On prend `SM_WorkShop` nu : le `Build_Workshop` vanilla y
	// ajoute une déco d'établi et un verre qui appartiennent au craft à la manivelle, pas à nous.
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StationMesh"));
	RootComponent = Mesh;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> StationMesh(
		TEXT("/Game/FactoryGame/Buildable/Factory/Workshop/Mesh/SM_WorkShop.SM_WorkShop"));

	// Empreinte du mesh, mesurée et non devinée. Sert à la clearance ET au placement des tapis :
	// deux valeurs qui doivent suivre le mesh si un jour il change. Repli sur l'ancienne empreinte
	// codée en dur si l'asset manque (starter project sans le contenu du jeu).
	FBox MeshBox(FVector(-270.f, -270.f, 0.f), FVector(270.f, 270.f, 400.f));
	if (StationMesh.Succeeded())
	{
		Mesh->SetStaticMesh(StationMesh.Object);
		MeshBox = StationMesh.Object->GetBoundingBox();
	}

	// Hologramme d'usine : pose à plat, orientation de machine (piège n°3 du skill buildable).
	mHologramClass = AFGFactoryHologram::StaticClass();

	{
		FFGClearanceData Clearance;
		Clearance.Type = EClearanceType::CT_Default;
		Clearance.ClearanceBox = MeshBox;
		mClearanceData.Add(Clearance);
	}

	mDisplayName = FText::FromString(TEXT("Poste de maintenance"));
	mDescription = FText::FromString(
		TEXT("Centre d'entretien de la base : stocke les kits de maintenance et les batteries qui font tourner les agents de reparation."));

	KitInventory = CreateDefaultSubobject<UFGInventoryComponent>(TEXT("KitInventory"));
	BatteryInventory = CreateDefaultSubobject<UFGInventoryComponent>(TEXT("BatteryInventory"));

	// La batterie du jeu, pas un item à nous : les drones vanilla marchent déjà comme ça, donc zéro
	// descripteur, zéro icône, zéro mesh de convoyeur à produire.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> BatteryDesc(
		TEXT("/Game/FactoryGame/Resource/Parts/Battery/Desc_Battery.Desc_Battery_C"));
	if (BatteryDesc.Succeeded())
	{
		BatteryItemClass = BatteryDesc.Class;
	}

	// Une entrée par stock, sur deux faces opposées. Un UFGFactoryConnectionComponent ne pousse que
	// dans UN inventaire : un connecteur unique qui trierait kits et batteries serait invisible pour
	// le joueur, deux prises se lisent.
	const float FrontX = MeshBox.Min.X - 10.f;
	const float BackX = MeshBox.Max.X + 10.f;
	const float BeltZ = FMath::Max(MeshBox.Max.Z * 0.5f, 50.f);

	Input0 = CreateDefaultSubobject<UFGFactoryConnectionComponent>(TEXT("Input0"));
	Input0->SetupAttachment(Mesh);
	Input0->SetRelativeLocation(FVector(FrontX, 0.f, BeltZ));
	Input0->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	Input0->SetDirection(EFactoryConnectionDirection::FCD_INPUT);
	Input0->SetConnectorClearance(100.f);

	Input1 = CreateDefaultSubobject<UFGFactoryConnectionComponent>(TEXT("Input1"));
	Input1->SetupAttachment(Mesh);
	Input1->SetRelativeLocation(FVector(BackX, 0.f, BeltZ));
	Input1->SetRelativeRotation(FRotator(0.f, 0.f, 0.f));
	Input1->SetDirection(EFactoryConnectionDirection::FCD_INPUT);
	Input1->SetConnectorClearance(100.f);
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

	if (BatteryInventory)
	{
		// Même dimension que les kits. La restriction n'est posée que si la batterie a été trouvée :
		// un slot sans restriction accepte tout, ce qui vaut mieux qu'un slot qui n'accepte rien.
		BatteryInventory->Resize(2);
		if (BatteryItemClass)
		{
			BatteryInventory->SetAllowedItemOnIndex(0, BatteryItemClass);
			BatteryInventory->SetAllowedItemOnIndex(1, BatteryItemClass);
		}
		else
		{
			UE_LOG(LogHPMaintenance, Warning,
				TEXT("[HP] Poste de maintenance : Desc_Battery introuvable — le stock d'energie accepte n'importe quoi."));
		}
	}

	// Chaque tapis pousse dans SON stock.
	if (Input0 && KitInventory)
	{
		Input0->SetInventory(KitInventory);
	}
	if (Input1 && BatteryInventory)
	{
		Input1->SetInventory(BatteryInventory);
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

int32 AHP_BuildableMaintenanceStation::GetBatteryCount() const
{
	return (BatteryInventory && BatteryItemClass) ? BatteryInventory->GetNumItems(BatteryItemClass) : 0;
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
