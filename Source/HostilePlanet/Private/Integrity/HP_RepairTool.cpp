#include "Integrity/HP_RepairTool.h"

#include "Integrity/HP_MaintenanceKitDescriptor.h"
#include "Siege/HP_BuildingHealthComponent.h"

#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "Buildables/FGBuildable.h"
#include "FGOutlineComponent.h"
#include "FGBlueprintFunctionLibrary.h"

#include "CharacterAnimationTypes.h"

#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AimOffsetBlendSpace.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "CollisionQueryParams.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "Engine/World.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPRepairTool, Log, All);

AHP_RepairTool::AHP_RepairTool()
{
	// TOUT CE CONSTRUCTEUR EST CALQUE SUR `ABulkUpgradeEquipment` (mod BulkUpgrade), le seul
	// equipement moddé tenu en main, VISIBLE, et dont le code est public. Voir
	// docs/reference_equipement_en_main.md pour le detail de ce qui a echoue avant, et pourquoi.
	//
	// Le point a retenir : un AFGEquipment ne montre rien tant que SIX choses ne sont pas en place,
	// et il n'en signale AUCUNE. On copie donc un exemple qui marche, ligne par ligne.

	// Tick actif : la surbrillance suit la visée, qui change à chaque mouvement de souris. Le
	// garde-fou est dans Tick(), pas ici.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	mEquipmentSlot = EEquipmentSlot::ES_ARMS;
	mArmAnimation = EArmEquipment::AE_Generic1Hand; // gabarit generique a une main
	mAttachSocket = TEXT("hand_rSocket");           // main DROITE, comme les outils a une main
	mNeedsDefaultEquipmentMappingContext = true;    // sans ca, le clic n'arrive jamais
	mDefaultEquipmentActions = static_cast<uint8>(EDefaultEquipmentAction::PrimaryFire);

	// ⚠️ MOBILITE MOVABLE, sur le root ET sur le mesh. Un composant reste `Static` par defaut ;
	// accroche a la main d'un personnage qui bouge, il ne suit pas. C'est la difference la plus
	// discrete entre notre version invisible et un equipement qui s'affiche.
	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));
	SceneRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(SceneRoot);
	ToolRoot = SceneRoot;

	// ⚠️ SKELETAL et non STATIC : tous les equipements tenus en main du jeu, et le seul exemple
	// moddé qui marche, utilisent un USkeletalMeshComponent.
	ToolMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("RepairTool_skl"));
	ToolMesh->SetMobility(EComponentMobility::Movable);
	ToolMesh->SetupAttachment(SceneRoot);
	ToolMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ToolMesh->SetGenerateOverlapEvents(false);
	ToolMesh->SetRelativeLocation(FVector::ZeroVector);
	ToolMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	ToolMesh->SetRelativeScale3D(FVector(1.f));
	ToolMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);

	// Le scanner d'objets : un boitier tenu a une main. On emprunte sa carcasse entiere — mesh,
	// materiaux, montages, poses — parce que c'est un ensemble COHERENT et deja eprouve. La clé a
	// molette viendra quand on aura un vrai mesh a nous (les assets du starter project sont des
	// placeholders vides, ils ne peuvent pas servir de reference visuelle).
	static ConstructorHelpers::FObjectFinder<USkeletalMesh> ToolSkeletalMesh(
		TEXT("/Game/FactoryGame/Equipment/ObjectScanner/Mesh/SK_ObjectScanner_01.SK_ObjectScanner_01"));
	if (ToolSkeletalMesh.Succeeded())
	{
		ToolMesh->SetSkeletalMesh(ToolSkeletalMesh.Object);
	}

	// MATERIAUX TROISIEME PERSONNE, poses explicitement — un slot laisse vide rend le mesh
	// invisible ou magenta.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BodyMaterial(
		TEXT("/Game/FactoryGame/Equipment/ObjectScanner/Material/MI_ObjectScanner_01.MI_ObjectScanner_01"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ScreenMaterial(
		TEXT("/Game/FactoryGame/Interface/UI/Material/Material_UI_ObjectScanner.Material_UI_ObjectScanner"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GlassMaterial(
		TEXT("/Game/FactoryGame/Equipment/ObjectScanner/Material/MI_GlassBuilding_Inst.MI_GlassBuilding_Inst"));
	if (BodyMaterial.Succeeded())   { ToolMesh->SetMaterial(0, BodyMaterial.Object); }
	if (ScreenMaterial.Succeeded()) { ToolMesh->SetMaterial(1, ScreenMaterial.Object); }
	if (GlassMaterial.Succeeded())  { ToolMesh->SetMaterial(2, GlassMaterial.Object); }

	// MATERIAUX PREMIERE PERSONNE : la table est indexee par nom de composant, et doit contenir
	// AUTANT d'entrees que le mesh a de slots — sinon le remap est incomplet.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BodyMaterial1P(
		TEXT("/Game/FactoryGame/Equipment/ObjectScanner/Material/MI_ObjectScanner_01_1p.MI_ObjectScanner_01_1p"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ScreenMaterial1P(
		TEXT("/Game/FactoryGame/Interface/UI/Material/Material_UI_ObjectScanner_Inst_1p.Material_UI_ObjectScanner_Inst_1p"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GlassMaterial1P(
		TEXT("/Game/FactoryGame/Equipment/ObjectScanner/Material/MI_GlassBuilding_Inst_1p.MI_GlassBuilding_Inst_1p"));

	FFirstPersonMaterialArray FirstPersonMaterials;
	if (BodyMaterial1P.Succeeded())   { FirstPersonMaterials.FirstPersonMaterials.Add(BodyMaterial1P.Object); }
	if (ScreenMaterial1P.Succeeded()) { FirstPersonMaterials.FirstPersonMaterials.Add(ScreenMaterial1P.Object); }
	if (GlassMaterial1P.Succeeded())  { FirstPersonMaterials.FirstPersonMaterials.Add(GlassMaterial1P.Object); }
	if (FirstPersonMaterials.FirstPersonMaterials.Num() == 3)
	{
		mComponentNameToFirstPersonMaterials.Add(ToolMesh->GetFName(), FirstPersonMaterials);
	}

	// MONTAGE D'EQUIPEMENT : c'est LUI qui met les bras en position de « tenir quelque chose ».
	// Sans montage, les bras restent dans leur pose par defaut — le symptome qu'Esteban a repere
	// en sautant, et qui a mis sur la piste.
	static ConstructorHelpers::FObjectFinder<UAnimMontage> EquipMontage1P(
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/ObjectScannerEquip_01_Montage.ObjectScannerEquip_01_Montage"));
	static ConstructorHelpers::FObjectFinder<UAnimMontage> EquipMontage3P(
		TEXT("/Game/FactoryGame/Character/Player/Animation/ThirdPerson/ObjectScannerEquip_01_Montage.ObjectScannerEquip_01_Montage"));
	FFGWeightedEquipmentMontage EquipMontage;
	EquipMontage.Weight = 1.f;
	if (EquipMontage1P.Succeeded()) { EquipMontage.Montage_1P = EquipMontage1P.Object; }
	if (EquipMontage3P.Succeeded()) { EquipMontage.Montage_3P = EquipMontage3P.Object; }
	if (EquipMontage.Montage_1P || EquipMontage.Montage_3P)
	{
		mEquipMontage.Montages.Add(EquipMontage);
	}

	// POSES DE REPOS : ce qui maintient les bras en place une fois le montage joue.
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdlePose1P(
		TEXT("/Game/FactoryGame/Character/Player/Animation/FirstPerson/ObjectScannerIdle_01.ObjectScannerIdle_01"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> IdlePose3P(
		TEXT("/Game/FactoryGame/Character/Player/Animation/ThirdPerson/ObjectScannerIdle_01.ObjectScannerIdle_01"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> CrouchPose3P(
		TEXT("/Game/FactoryGame/Character/Player/Animation/ThirdPerson/CrouchMedkitPose_01.CrouchMedkitPose_01"));
	static ConstructorHelpers::FObjectFinder<UAnimSequence> SlidePose3P(
		TEXT("/Game/FactoryGame/Character/Player/Animation/ThirdPerson/SlideMedkitPose_01.SlideMedkitPose_01"));
	static ConstructorHelpers::FObjectFinder<UAimOffsetBlendSpace> AttachmentIdleAO(
		TEXT("/Game/FactoryGame/Character/Player/Animation/ThirdPerson/Idle_AO.Idle_AO"));
	if (IdlePose1P.Succeeded())      { mIdlePoseAnimation = IdlePose1P.Object; }
	if (IdlePose3P.Succeeded())      { mIdlePoseAnimation3p = IdlePose3P.Object; }
	if (CrouchPose3P.Succeeded())    { mCrouchPoseAnimation3p = CrouchPose3P.Object; }
	if (SlidePose3P.Succeeded())     { mSlidePoseAnimation3p = SlidePose3P.Object; }
	if (AttachmentIdleAO.Succeeded()){ mAttachmentIdleAO = AttachmentIdleAO.Object; }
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

void AHP_RepairTool::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// On ne calcule QUE chez le joueur qui tient l'outil : rien sur le serveur, rien chez les autres
	// joueurs. Sans ce garde-fou, un tick de visée tournerait pour tout le monde en permanence.
	if (!IsEquipped() || !IsLocalInstigator())
	{
		return;
	}

	UpdateOutline();
}

void AHP_RepairTool::UnEquip()
{
	bHasPromptTarget = false;
	ClearOutline();
	Super::UnEquip();
}

AFGBuildable* AHP_RepairTool::TraceForBuildable(AFGCharacterPlayer* Player) const
{
	UWorld* World = GetWorld();
	if (!Player || !World)
	{
		return nullptr;
	}

	// Depuis la caméra, pas depuis l'outil : c'est ce que le joueur croit viser.
	//
	// LA PORTÉE EST CELLE DU JEU, pas une valeur à nous. `GetUseDistance()` est la distance à
	// laquelle le jeu propose « appuyez sur F » — et comme notre invite est injectée DANS ce
	// widget, elle n'apparaît pas avant. Avec une portée plus longue, le halo s'allumait seul,
	// plusieurs mètres avant le texte : deux signaux du même système qui se contredisent.
	// La règle devient lisible : ce que tu peux ouvrir, tu peux le réparer.
	const float UseDistance = Player->GetUseDistance();
	const FVector Start = Player->GetCameraComponentWorldLocation();
	const FVector End = Start + Player->GetCameraComponentForwardVector() * (UseDistance > 0.f ? UseDistance : Reach);

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(Player);
	QueryParams.AddIgnoredActor(const_cast<AHP_RepairTool*>(this));

	FHitResult Hit;
	World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, QueryParams);

	return Cast<AFGBuildable>(Hit.GetActor());
}

void AHP_RepairTool::UpdateOutline()
{
	AFGCharacterPlayer* Player = GetInstigatorCharacter();
	AFGBuildable* Buildable = TraceForBuildable(Player);

	// On LIT sans créer : balayer sa base du regard ne doit attacher aucun composant aux milliers
	// de bâtiments intacts.
	UHP_BuildingHealthComponent* Health = Buildable ? UHP_BuildingHealthComponent::Find(Buildable) : nullptr;
	const bool bRepairable = Health && Health->GetIntegrity() < 1.f;

	if (!bRepairable)
	{
		bHasPromptTarget = false;
		ClearOutline();
		return;
	}

	// Les chiffres de l'invite se rafraîchissent à CHAQUE passage, même si la cible n'a pas changé :
	// l'intégrité descend pendant un assaut, et le stock de kits bouge quand on répare.
	const int32 Cost = FMath::Max(1, Health->GetRepairCostInKits());
	const UFGInventoryComponent* Inventory = Player ? Player->GetInventory() : nullptr;
	const int32 Owned = Inventory ? Inventory->GetNumItems(UHP_MaintenanceKitDescriptor::StaticClass()) : 0;

	PromptInfo.Integrity = Health->GetIntegrity();
	PromptInfo.Cost = Cost;
	PromptInfo.Owned = Owned;
	bHasPromptTarget = true;

	if (OutlinedActor == Buildable)
	{
		return; // déjà surligné : on ne refait pas le travail de Slate à chaque frame
	}

	ClearOutline();

	UFGOutlineComponent* Outline = Player ? Player->GetOutline() : nullptr;
	if (!Outline)
	{
		return;
	}

	// LA COULEUR PORTE L'INFORMATION, en plus du texte : vert « utilisable » si les kits suffisent,
	// rouge sinon. Deux signaux qui disent la même chose valent mieux qu'un seul qu'on peut rater.
	Outline->ShowOutline(Buildable, Owned >= Cost ? EOutlineColor::OC_USABLE : EOutlineColor::OC_RED);
	OutlinedActor = Buildable;
}

bool AHP_RepairTool::GetPromptInfo(FHP_RepairPromptInfo& OutInfo) const
{
	if (!bHasPromptTarget)
	{
		return false;
	}
	OutInfo = PromptInfo;
	return true;
}

void AHP_RepairTool::ClearOutline()
{
	if (!OutlinedActor)
	{
		return;
	}

	if (AFGCharacterPlayer* Player = GetInstigatorCharacter())
	{
		if (UFGOutlineComponent* Outline = Player->GetOutline())
		{
			Outline->HideOutline(OutlinedActor);
		}
	}
	OutlinedActor = nullptr;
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
