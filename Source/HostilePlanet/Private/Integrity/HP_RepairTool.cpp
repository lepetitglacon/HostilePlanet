#include "Integrity/HP_RepairTool.h"

#include "Integrity/HP_MaintenanceKitDescriptor.h"
#include "Siege/HP_BuildingHealthComponent.h"

#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "Buildables/FGBuildable.h"

#include "CharacterAnimationTypes.h"

#include "Components/StaticMeshComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPRepairTool, Log, All);

AHP_RepairTool::AHP_RepairTool()
{
	// TOUS CES RÉGLAGES SONT RELEVÉS SUR `Equip_Chainsaw`, PAS DEVINÉS. Un AFGEquipment ne montre
	// rien tant que quatre choses ne sont pas en place, et il n'en signale aucune : l'équipement
	// s'équipe, fonctionne, et les mains restent vides. Voir docs/reference_equipement_en_main.md
	// pour les valeurs relevées et la façon de les relire.

	// 1. ES_ARMS est le slot « tenu en main » — il n'existe pas de ES_HANDS.
	mEquipmentSlot = EEquipmentSlot::ES_ARMS;

	// 2. Sans cette déclaration, `HandleDefaultEquipmentActionEvent` n'est JAMAIS appelé : le clic
	//    n'arrive pas jusqu'à nous.
	mDefaultEquipmentActions = static_cast<uint8>(EDefaultEquipmentAction::PrimaryFire);

	// 3. Le socket de la main sur le squelette du joueur. Ce nom ne figure dans aucun header — il
	//    vit dans l'asset de squelette, et se relit sur n'importe quel équipement du jeu.
	mAttachSocket = TEXT("hand_lSocket");

	// L'animation de bras du pic à roche : un outil métallique à une main, exactement notre cas.
	mArmAnimation = EArmEquipment::AE_ResourceCollector;

	// ⚠️ ENFANT du root hérité, PAS le root. La classe de base crée son propre RootComponent et
	// c'est LUI qui est accroché au socket ; le remplacer casse la chaîne d'attache — c'était la
	// première cause de l'outil invisible. Le mesh de la tronçonneuse est lui aussi un enfant.
	ToolMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ToolMesh"));
	if (RootComponent)
	{
		ToolMesh->SetupAttachment(RootComponent);
	}
	else
	{
		RootComponent = ToolMesh;
	}

	// La clé à molette des babioles du jeu : le seul mesh de vraie clé du contenu vanilla, et il dit
	// ce que l'outil fait sans une ligne d'explication. Elle est faite pour pendre à une ceinture,
	// donc à cette échelle-là elle est minuscule — d'où le facteur.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> WrenchMesh(
		TEXT("/Game/FactoryGame/Equipment/Trinkets/Trinkets/SM_Trinket_Wrench_01.SM_Trinket_Wrench_01"));
	if (WrenchMesh.Succeeded())
	{
		ToolMesh->SetStaticMesh(WrenchMesh.Object);
		ToolMesh->SetRelativeScale3D(FVector(4.f));
	}

	ToolMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// 5. Sans le contexte d'entrée par defaut, l'action PrimaryFire n'est jamais routee jusqu'a
	//    l'equipement : le clic ne fait rien. Coche sur la tronconneuse, et oublie ici au premier
	//    jet — d'ou un outil qui ne reagissait pas non plus.
	mNeedsDefaultEquipmentMappingContext = true;

	// 4. Le rendu PREMIÈRE PERSONNE passe par une table nom-de-composant -> matériaux « 1p »
	//    (projection Panini). Sans entrée pour notre composant, le mesh peut ne pas apparaître en
	//    vue subjective, ou se décaler quand le joueur change son FOV.
	//    D'où l'importance du nom « ToolMesh » : c'est la CLÉ de cette table.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FirstPersonMaterial(
		TEXT("/Game/FactoryGame/Equipment/ResourceCollector/Material/MI_Rockpick_01_1p.MI_Rockpick_01_1p"));
	if (FirstPersonMaterial.Succeeded())
	{
		FFirstPersonMaterialArray Materials;
		Materials.FirstPersonMaterials.Add(FirstPersonMaterial.Object);
		mComponentNameToFirstPersonMaterials.Add(TEXT("ToolMesh"), Materials);
	}
}

void AHP_RepairTool::Equip(AFGCharacterPlayer* Character)
{
	Super::Equip(Character);

	// Deux relevés : juste après l'équipement, puis une demi-seconde plus tard — l'attache et les
	// changements de visibilité peuvent arriver après le retour de Equip().
	LogAttachDiagnostic(TEXT("juste apres Equip"));

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(DiagnosticTimerHandle,
			FTimerDelegate::CreateWeakLambda(this, [this]()
			{
				LogAttachDiagnostic(TEXT("+0.5 s"));
			}),
			0.5f, /*bLoop=*/false);
	}
}

void AHP_RepairTool::LogAttachDiagnostic(const TCHAR* When) const
{
	if (!ToolMesh)
	{
		UE_LOG(LogHPRepairTool, Warning, TEXT("[HP][diag] (%s) ToolMesh est NUL."), When);
		return;
	}

	const USceneComponent* AttachParent = GetRootComponent() ? GetRootComponent()->GetAttachParent() : nullptr;

	UE_LOG(LogHPRepairTool, Warning,
		TEXT("[HP][diag] (%s) mesh=%s | root=%s | parent d'attache=%s | socket=%s | visible=%d cachejeu=%d | pos=%s | echelle=%s | materiaux=%d"),
		When,
		ToolMesh->GetStaticMesh() ? *ToolMesh->GetStaticMesh()->GetName() : TEXT("AUCUN"),
		GetRootComponent() ? *GetRootComponent()->GetName() : TEXT("AUCUN"),
		AttachParent ? *AttachParent->GetName() : TEXT("AUCUN — l'acteur n'est accroche a rien"),
		GetRootComponent() ? *GetRootComponent()->GetAttachSocketName().ToString() : TEXT("-"),
		ToolMesh->IsVisible() ? 1 : 0,
		ToolMesh->bHiddenInGame ? 1 : 0,
		*ToolMesh->GetComponentLocation().ToCompactString(),
		*ToolMesh->GetComponentScale().ToCompactString(),
		ToolMesh->GetNumMaterials());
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
