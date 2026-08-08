#include "Integrity/HP_RepairTool.h"

#include "Integrity/HP_MaintenanceKitDescriptor.h"
#include "Siege/HP_BuildingHealthComponent.h"

#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "Buildables/FGBuildable.h"

#include "Components/StaticMeshComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPRepairTool, Log, All);

AHP_RepairTool::AHP_RepairTool()
{
	// ES_ARMS est le slot « tenu en main » du jeu — il n'existe pas de ES_HANDS ; c'est celui de la
	// tronçonneuse, du fusil et du scanner. Il n'écoute que le clic gauche : viser et réparer,
	// aucun mode secondaire. Sans `mDefaultEquipmentActions`,
	// `HandleDefaultEquipmentActionEvent` ne serait JAMAIS appelé — l'action doit être déclarée
	// pour que le jeu la relaie.
	mEquipmentSlot = EEquipmentSlot::ES_ARMS;
	mDefaultEquipmentActions = static_cast<uint8>(EDefaultEquipmentAction::PrimaryFire);

	ToolMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ToolMesh"));
	RootComponent = ToolMesh;

	// La clé à molette des babioles du jeu : c'est le seul mesh de vraie clé du contenu vanilla, et
	// il dit ce que l'outil fait sans une ligne d'explication. Elle est faite pour pendre à une
	// ceinture, donc à cette échelle-là elle est minuscule — d'où le facteur.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> WrenchMesh(
		TEXT("/Game/FactoryGame/Equipment/Trinkets/Trinkets/SM_Trinket_Wrench_01.SM_Trinket_Wrench_01"));
	if (WrenchMesh.Succeeded())
	{
		ToolMesh->SetStaticMesh(WrenchMesh.Object);
		ToolMesh->SetRelativeScale3D(FVector(4.f));
	}

	ToolMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AHP_RepairTool::HandleDefaultEquipmentActionEvent(EDefaultEquipmentAction Action, EDefaultEquipmentActionEvent ActionEvent)
{
	Super::HandleDefaultEquipmentActionEvent(Action, ActionEvent);

	// Au relâchement on ne fait rien : une réparation est un geste ponctuel, pas un maintien.
	if (Action == EDefaultEquipmentAction::PrimaryFire && ActionEvent == EDefaultEquipmentActionEvent::Pressed)
	{
		Server_Repair();
	}
}

void AHP_RepairTool::Server_Repair_Implementation()
{
	AFGCharacterPlayer* Player = GetInstigatorCharacter();
	UWorld* World = GetWorld();
	if (!Player || !World)
	{
		return;
	}

	// Même visée que `/repair` : depuis la caméra, pas depuis l'outil. C'est ce que le joueur croit
	// viser, et un mesh tenu en main pointe rarement là où on regarde.
	const FVector Start = Player->GetCameraComponentWorldLocation();
	const FVector End = Start + Player->GetCameraComponentForwardVector() * Reach;

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(Player);
	QueryParams.AddIgnoredActor(this);

	FHitResult Hit;
	World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, QueryParams);

	AFGBuildable* Buildable = Cast<AFGBuildable>(Hit.GetActor());
	if (!Buildable)
	{
		return;
	}

	// On LIT sans créer : viser une machine intacte ne doit pas lui attacher un composant. À
	// l'échelle d'une base de 5 000 pièces, balayer les murs du regard suffirait sinon à peupler la
	// mémoire des abîmés de bâtiments qui vont parfaitement bien.
	UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::Find(Buildable);
	if (!Health || Health->GetIntegrity() >= 1.f)
	{
		return;
	}

	UFGInventoryComponent* Inventory = Player->GetInventory();
	if (!Inventory)
	{
		return;
	}

	const int32 Cost = FMath::Max(1, Health->GetRepairCostInKits());
	const int32 Owned = Inventory->GetNumItems(UHP_MaintenanceKitDescriptor::StaticClass());

	if (Owned < Cost)
	{
		UE_LOG(LogHPRepairTool, Log,
			TEXT("[HP] Outil de reparation : %d kit(s) requis pour %s, %d en poche."),
			Cost, *Buildable->GetName(), Owned);
		return;
	}

	Inventory->Remove(UHP_MaintenanceKitDescriptor::StaticClass(), Cost);
	Health->SetIntegrity(1.f);

	UE_LOG(LogHPRepairTool, Log,
		TEXT("[HP] Outil de reparation : %s remis a neuf pour %d kit(s), reste %d."),
		*Buildable->GetName(), Cost, Owned - Cost);
}
