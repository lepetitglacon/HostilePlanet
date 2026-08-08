#include "Integrity/HP_RepairTool.h"

#include "Integrity/HP_MaintenanceKitDescriptor.h"
#include "Siege/HP_BuildingHealthComponent.h"

#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "Buildables/FGBuildable.h"

#include "CharacterAnimationTypes.h"

#include "Components/SceneComponent.h"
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

	// 4. Sans le contexte d'entrée par défaut, l'action PrimaryFire n'est jamais routée jusqu'à
	//    l'équipement : le clic ne fait rien. Coché sur la tronçonneuse, oublié ici au premier jet —
	//    c'est ce qui empêchait aussi l'outil de réagir.
	mNeedsDefaultEquipmentMappingContext = true;

	// UN ROOT EXPLICITE, et pas par principe : la coquille BP montrait un `DefaultSceneRoot`, que
	// l'éditeur fabrique justement quand la classe n'en fournit AUCUN — alors que `Equip_Chainsaw`
	// affiche un `Root Component` venu du C++. Or c'est le root qui s'accroche à `hand_lSocket` :
	// un root improvisé par l'éditeur n'est pas celui que la classe de base manipule.
	ToolRoot = CreateDefaultSubobject<USceneComponent>(TEXT("ToolRoot"));
	RootComponent = ToolRoot;

	// PAS DE MESH ICI — et c'est délibéré, après deux échecs.
	//
	// Un UStaticMeshComponent créé dans ce constructeur ne s'affiche NI en première NI en troisième
	// personne, sans le moindre message. C'est le même mur que la tourelle : la structure visuelle
	// d'un équipement se monte dans une coquille Blueprint, comme le fait CHAQUE équipement du jeu
	// (`Equip_Chainsaw` = root C++ + `Chainsaw_skl` ajouté dans le BP).
	//
	// Le BP apporte donc le mesh ET son entrée dans `mComponentNameToFirstPersonMaterials` (la
	// table est indexée par nom de composant : elle doit désigner le composant du BP, qu'on ne
	// connaît pas d'ici). Tout le reste — slot, socket, animation, entrée, visée, coût, réparation —
	// reste dans cette classe et se change par un simple Ship.
	//
	// Recette : docs/recette_BP_outil_reparation.md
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
	const USceneComponent* Root = GetRootComponent();
	const USceneComponent* AttachParent = Root ? Root->GetAttachParent() : nullptr;

	// LA CLASSE RÉELLE D'ABORD. « Zéro composant visuel » a deux causes opposées — la coquille BP
	// n'est pas utilisée (on tourne sur la classe C++ nue), ou elle l'est mais son mesh a disparu —
	// et sans ce nom on ne peut pas les distinguer. Une coquille donne « Equip_HP_RepairTool_C ».
	UE_LOG(LogHPRepairTool, Warning, TEXT("[HP][diag] (%s) CLASSE = %s"), When, *GetClass()->GetName());

	// Puis TOUS les composants, pas seulement les visuels : si le mesh du BP existe mais n'est pas
	// reconnu comme primitive, il apparaîtra quand même ici, avec sa vraie classe.
	TArray<UActorComponent*> AllComponents;
	const_cast<AHP_RepairTool*>(this)->GetComponents(AllComponents);
	for (const UActorComponent* Component : AllComponents)
	{
		UE_LOG(LogHPRepairTool, Warning, TEXT("[HP][diag]   composant : %s (%s)"),
			*Component->GetName(), *Component->GetClass()->GetName());
	}

	UE_LOG(LogHPRepairTool, Warning,
		TEXT("[HP][diag] (%s) root=%s | parent d'attache=%s | socket=%s | pos=%s | composants visuels=%d"),
		When,
		Root ? *Root->GetName() : TEXT("AUCUN"),
		AttachParent ? *AttachParent->GetName() : TEXT("AUCUN — l'acteur n'est accroche a rien"),
		Root ? *Root->GetAttachSocketName().ToString() : TEXT("-"),
		Root ? *Root->GetComponentLocation().ToCompactString() : TEXT("-"),
		[this]()
		{
			TArray<UPrimitiveComponent*> Primitives;
			const_cast<AHP_RepairTool*>(this)->GetComponents<UPrimitiveComponent>(Primitives);
			return Primitives.Num();
		}());

	// Détail par composant visuel. L'attache et le chemin du BP sont prouvés ; ce qui reste à
	// départager, c'est « le mesh est trop petit pour se voir » contre « le jeu le cache ». Les deux
	// se lisent ici : le RAYON englobant en cm donne la taille réelle à l'écran, et les drapeaux de
	// visibilité disent si quelqu'un l'a masqué.
	TArray<UPrimitiveComponent*> Primitives;
	const_cast<AHP_RepairTool*>(this)->GetComponents<UPrimitiveComponent>(Primitives);

	for (const UPrimitiveComponent* Primitive : Primitives)
	{
		const UStaticMeshComponent* AsStatic = Cast<UStaticMeshComponent>(Primitive);

		UE_LOG(LogHPRepairTool, Warning,
			TEXT("[HP][diag]   -> %s (%s) | mesh=%s | visible=%d cachejeu=%d rendu=%d | ownerNoSee=%d onlyOwnerSee=%d | echelle=%s | rayon=%.1f cm | materiaux=%d"),
			*Primitive->GetName(),
			*Primitive->GetClass()->GetName(),
			AsStatic ? (AsStatic->GetStaticMesh() ? *AsStatic->GetStaticMesh()->GetName() : TEXT("AUCUN")) : TEXT("(pas un static mesh)"),
			Primitive->IsVisible() ? 1 : 0,
			Primitive->bHiddenInGame ? 1 : 0,
			Primitive->IsRenderStateCreated() ? 1 : 0,
			Primitive->bOwnerNoSee ? 1 : 0,
			Primitive->bOnlyOwnerSee ? 1 : 0,
			*Primitive->GetComponentScale().ToCompactString(),
			Primitive->Bounds.SphereRadius,
			Primitive->GetNumMaterials());
	}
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
