#include "Turrets/HP_BuildableAmmoSource.h"

#include "FGInventoryComponent.h"
#include "FGFactoryConnectionComponent.h"
#include "Hologram/FGBuildableHologram.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Resources/FGItemDescriptor.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace HP_AmmoSourceConnectors
{
	/** Place un connecteur au centre d'une face du mesh (SideSign +1 = face +X). Cf. HP_BuildableTurret. */
	void PositionConnectorAtBounds(UStaticMeshComponent* Mesh, UFGFactoryConnectionComponent* Connector, float SideSign)
	{
		if (!Mesh || !Connector)
		{
			return;
		}
		const UStaticMesh* SM = Mesh->GetStaticMesh();
		if (!SM)
		{
			return;
		}
		const FBox Box = SM->GetBoundingBox();
		const FVector Center = Box.GetCenter();
		const FVector Extent = Box.GetExtent();
		Connector->SetRelativeLocation(FVector(Center.X + SideSign * Extent.X, Center.Y, Center.Z));
	}
}

AHP_BuildableAmmoSource::AHP_BuildableAmmoSource()
{
	// Conteneur de stockage Mk2 : mesh COMPLET en un bloc (avec matériaux). Le Mk2 (≠ Mk1 de la
	// tourelle) permet de distinguer les deux bâtiments d'un coup d'œil.
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SourceMesh"));
	RootComponent = Mesh;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SourceMesh(
		TEXT("/Game/FactoryGame/Buildable/Factory/StorageContainerMk2/Mesh/StorageContainerMk2_static.StorageContainerMk2_static"));
	if (SourceMesh.Succeeded())
	{
		Mesh->SetStaticMesh(SourceMesh.Object);
	}

	mHologramClass = AFGBuildableHologram::StaticClass();

	mDisplayName = FText::FromString(TEXT("Source de munitions (test)"));
	mDescription = FText::FromString(
		TEXT("Bâtiment de test : produit des munitions a l'infini (~100/min) sur sa sortie tapis."));

	// Munition produite : cartouche standard. Résolue ICI (ConstructorHelpers interdit ailleurs = crash).
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> Cartridge(
		TEXT("/Game/FactoryGame/Resource/Parts/CartridgeStandard/Desc_CartridgeStandard.Desc_CartridgeStandard_C"));
	if (Cartridge.Succeeded())
	{
		AmmoItemClass = Cartridge.Class;
	}

	OutputInventory = CreateDefaultSubobject<UFGInventoryComponent>(TEXT("OutputInventory"));

	// Connecteur de sortie. Position calculée au BeginPlay d'après les dimensions du mesh.
	Output0 = CreateDefaultSubobject<UFGFactoryConnectionComponent>(TEXT("Output0"));
	Output0->SetupAttachment(Mesh);
	Output0->SetDirection(EFactoryConnectionDirection::FCD_OUTPUT);
	Output0->SetConnectorClearance(100.f);
}

void AHP_BuildableAmmoSource::BeginPlay()
{
	Super::BeginPlay();

	if (OutputInventory)
	{
		OutputInventory->Resize(1);
		OutputInventory->SetAllowedItemOnIndex(0, AmmoItemClass);
	}

	// Sortie placée sur la face +X réelle du mesh, puis liée à l'inventaire (le tapis y puise seul).
	HP_AmmoSourceConnectors::PositionConnectorAtBounds(Mesh, Output0, +1.f);
	if (Output0 && OutputInventory)
	{
		Output0->SetInventory(OutputInventory);
		Output0->SetInventoryAccessIndex(0);
	}

	// Production côté serveur uniquement. 0,6 s entre deux ajouts = 100/min.
	if (HasAuthority())
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				FillTimerHandle, this, &AHP_BuildableAmmoSource::FillTick, 0.6f, true);
		}
	}
}

void AHP_BuildableAmmoSource::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FillTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void AHP_BuildableAmmoSource::FillTick()
{
	if (!OutputInventory || !AmmoItemClass)
	{
		return;
	}

	// On ne remplit que sous le plafond : au-delà, le tampon est plein et le tapis n'a qu'à puiser.
	if (OutputInventory->GetNumItems(AmmoItemClass) < StockCap)
	{
		OutputInventory->AddStack(FInventoryStack(1, AmmoItemClass), /*allowPartialAdd=*/true);
	}
}
