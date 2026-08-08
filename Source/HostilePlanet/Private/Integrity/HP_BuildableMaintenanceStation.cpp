#include "Integrity/HP_BuildableMaintenanceStation.h"

#include "Integrity/HP_MaintenanceKitDescriptor.h"
#include "Integrity/HP_RepairAgentComponent.h"

#include "FGInventoryComponent.h"
#include "FGFactoryConnectionComponent.h"
#include "Resources/FGItemDescriptor.h"
#include "Hologram/FGFactoryHologram.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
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

	// L'agent de transition (`/repair auto`), éteint tant qu'on ne l'allume pas : un composant sans
	// ronde active ne pose aucun timer et ne coûte rien.
	StationAgent = CreateDefaultSubobject<UHP_RepairAgentComponent>(TEXT("StationAgent"));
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

	// L'agent de transition puise dans CE poste. Il reste éteint : `/repair auto` l'allume. Un poste
	// posé ne répare donc rien tant qu'aucun agent ne travaille pour lui — c'est la décision, pas un
	// oubli.
	if (StationAgent)
	{
		StationAgent->SetHomeStation(this);
	}
}

int32 AHP_BuildableMaintenanceStation::GetKitCount() const
{
	return KitInventory ? KitInventory->GetNumItems(UHP_MaintenanceKitDescriptor::StaticClass()) : 0;
}

int32 AHP_BuildableMaintenanceStation::GetBatteryCount() const
{
	return (BatteryInventory && BatteryItemClass) ? BatteryInventory->GetNumItems(BatteryItemClass) : 0;
}

bool AHP_BuildableMaintenanceStation::ConsumeKits(int32 Count)
{
	// Tout ou rien : une réparation à moitié payée laisserait un bâtiment à 40 % et des kits en
	// moins, c'est-à-dire le pire des deux mondes.
	if (Count <= 0 || !KitInventory || GetKitCount() < Count)
	{
		return false;
	}

	KitInventory->Remove(UHP_MaintenanceKitDescriptor::StaticClass(), Count);
	return true;
}

void AHP_BuildableMaintenanceStation::NotifyRepairDone(int32 KitsSpent)
{
	++RepairedTotal;
	KitsSpentTotal += KitsSpent;
}

AHP_BuildableMaintenanceStation* AHP_BuildableMaintenanceStation::FindNearest(
	const UObject* WorldContext, const FVector& Origin)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World)
	{
		return nullptr;
	}

	// Un poste par base, quelques-uns par partie : un TActorIterator suffit, et il n'est appelé que
	// depuis un cheat — jamais dans une boucle de jeu.
	AHP_BuildableMaintenanceStation* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();

	for (TActorIterator<AHP_BuildableMaintenanceStation> It(World); It; ++It)
	{
		const float DistSq = FVector::DistSquared(Origin, It->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = *It;
		}
	}

	return Best;
}
