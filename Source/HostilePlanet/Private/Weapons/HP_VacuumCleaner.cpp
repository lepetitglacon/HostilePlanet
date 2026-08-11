#include "Weapons/HP_VacuumCleaner.h"

#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGItemPickup_Spawnable.h"

#include "CharacterAnimationTypes.h"

#include "Animation/AimOffsetBlendSpace.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPVacuum, Log, All);

AHP_VacuumCleaner::AHP_VacuumCleaner()
{
	// Les sept réglages obligatoires d'un équipement visible — copiés de AHP_RepairTool, qui les
	// tient lui-même de BulkUpgrade. Voir docs/reference_equipement_en_main.md : un seul absent et
	// l'outil s'équipe, réagit au clic, mais reste INVISIBLE sans un mot dans les logs.
	mEquipmentSlot = EEquipmentSlot::ES_ARMS;
	mArmAnimation = EArmEquipment::AE_Generic1Hand; // gabarit générique à une main, comme l'outil de réparation
	mAttachSocket = TEXT("hand_rSocket");
	mNeedsDefaultEquipmentMappingContext = true; // sans ça, le clic n'arrive jamais
	mDefaultEquipmentActions = static_cast<uint8>(EDefaultEquipmentAction::PrimaryFire);

	USceneComponent* SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("RootComponent"));
	SceneRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(SceneRoot);
	ToolRoot = SceneRoot;

	VacuumMeshComponent = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Vacuum_skl"));
	VacuumMeshComponent->SetMobility(EComponentMobility::Movable);
	VacuumMeshComponent->SetupAttachment(SceneRoot);
	VacuumMeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	VacuumMeshComponent->SetGenerateOverlapEvents(false);
	VacuumMeshComponent->SetAnimationMode(EAnimationMode::AnimationSingleNode);

	// Le mesh Blender (buse vers +X, origine à la poignée), chargé au BeginPlay par soft path.
	VacuumMeshAsset = TSoftObjectPtr<USkeletalMesh>(
		FSoftObjectPath(TEXT("/HostilePlanet/Weapons/Vacuum/SK_HP_VacuumCleaner.SK_HP_VacuumCleaner")));

	// --- Matériaux : 2 slots (0 = corps, 1 = anneau + voyant émissifs), AUCUN ne doit rester vide ---
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BodyMaterial(
		TEXT("/Game/FactoryGame/Equipment/Chainsaw/Material/MI_Chainsaw.MI_Chainsaw"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GlowMaterial(
		TEXT("/Game/FactoryGame/Buildable/Factory/CeilingLight/Material/MI_CeilingLight_01.MI_CeilingLight_01"));
	if (BodyMaterial.Succeeded()) { VacuumMeshComponent->SetMaterial(0, BodyMaterial.Object); }
	if (GlowMaterial.Succeeded()) { VacuumMeshComponent->SetMaterial(1, GlowMaterial.Object); }

	// Table 1P : AUTANT d'entrées que de slots, sinon le remap ne s'applique pas du tout. Seul le
	// matériau de la tronçonneuse a une variante 1P ; l'émissif se réutilise tel quel (même
	// compromis que le fusil et le katana).
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BodyMaterial1P(
		TEXT("/Game/FactoryGame/Equipment/Chainsaw/Material/MI_Chainsaw_1p.MI_Chainsaw_1p"));
	FFirstPersonMaterialArray FirstPersonMaterials;
	if (BodyMaterial1P.Succeeded()) { FirstPersonMaterials.FirstPersonMaterials.Add(BodyMaterial1P.Object); }
	if (GlowMaterial.Succeeded())   { FirstPersonMaterials.FirstPersonMaterials.Add(GlowMaterial.Object); }
	if (FirstPersonMaterials.FirstPersonMaterials.Num() == 2)
	{
		mComponentNameToFirstPersonMaterials.Add(VacuumMeshComponent->GetFName(), FirstPersonMaterials);
	}

	// --- Montage d'équipement + poses de repos : l'ensemble COHÉRENT du scanner d'objets, le même
	// que l'outil de réparation (un boîtier tenu à une main). Sans eux, les bras restent en pose
	// par défaut — l'outil est tenu par personne.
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
	if (IdlePose1P.Succeeded())       { mIdlePoseAnimation = IdlePose1P.Object; }
	if (IdlePose3P.Succeeded())       { mIdlePoseAnimation3p = IdlePose3P.Object; }
	if (CrouchPose3P.Succeeded())     { mCrouchPoseAnimation3p = CrouchPose3P.Object; }
	if (SlidePose3P.Succeeded())      { mSlidePoseAnimation3p = SlidePose3P.Object; }
	if (AttachmentIdleAO.Succeeded()) { mAttachmentIdleAO = AttachmentIdleAO.Object; }
}

void AHP_VacuumCleaner::BeginPlay()
{
	Super::BeginPlay();

	if (VacuumMeshComponent && !VacuumMeshComponent->GetSkeletalMeshAsset())
	{
		if (USkeletalMesh* Mesh = VacuumMeshAsset.LoadSynchronous())
		{
			VacuumMeshComponent->SetSkeletalMeshAsset(Mesh);
		}
	}
	if (VacuumMeshComponent)
	{
		VacuumMeshComponent->SetRelativeLocation(GripOffset);
		VacuumMeshComponent->SetRelativeRotation(GripRotation);
	}
}

void AHP_VacuumCleaner::HandleDefaultEquipmentActionEvent(EDefaultEquipmentAction Action, EDefaultEquipmentActionEvent ActionEvent)
{
	Super::HandleDefaultEquipmentActionEvent(Action, ActionEvent);

	// MAINTENIR aspire, relâcher arrête : c'est un souffle, pas un geste ponctuel.
	if (Action == EDefaultEquipmentAction::PrimaryFire)
	{
		if (ActionEvent == EDefaultEquipmentActionEvent::Pressed)
		{
			Server_SetSuction(true);
		}
		else if (ActionEvent == EDefaultEquipmentActionEvent::Released)
		{
			Server_SetSuction(false);
		}
	}
}

void AHP_VacuumCleaner::UnEquip()
{
	// Ranger l'outil coupe l'aspiration — côté serveur directement si on y est, sinon par RPC.
	if (HasAuthority())
	{
		GetWorldTimerManager().ClearTimer(SuctionTimerHandle);
	}
	else if (IsLocalInstigator())
	{
		Server_SetSuction(false);
	}
	Super::UnEquip();
}

void AHP_VacuumCleaner::Server_SetSuction_Implementation(bool bActive)
{
	FTimerManager& TimerManager = GetWorldTimerManager();
	if (bActive)
	{
		bLoggedFullThisHold = false;
		// Première impulsion immédiate : le joueur clique, quelque chose se passe TOUT DE SUITE.
		CollectPulse();
		TimerManager.SetTimer(SuctionTimerHandle, this, &AHP_VacuumCleaner::CollectPulse, CollectPeriod, /*bLoop=*/true);
	}
	else
	{
		TimerManager.ClearTimer(SuctionTimerHandle);
	}
}

void AHP_VacuumCleaner::CollectPulse()
{
	AFGCharacterPlayer* Player = GetInstigatorCharacter();
	UWorld* World = GetWorld();
	UFGInventoryComponent* Inventory = Player ? Player->GetInventory() : nullptr;
	if (!Player || !World || !Inventory)
	{
		return;
	}

	const FVector Center = Player->GetActorLocation();
	const float RadiusSq = SuctionRadius * SuctionRadius;
	int32 Handled = 0;

	// Itération directe sur les pickups TOMBÉS au sol (loot de cadavres, drops) : leur nombre est
	// petit et l'impulsion tourne à 4 Hz seulement pendant le maintien — pas besoin d'index.
	for (TActorIterator<AFGItemPickup_Spawnable> It(World); It && Handled < MaxPickupsPerPulse; ++It)
	{
		AFGItemPickup_Spawnable* Pickup = *It;
		if (!IsValid(Pickup) || Pickup->IsPickedUp())
		{
			continue;
		}
		if (FVector::DistSquared(Center, Pickup->GetActorLocation()) > RadiusSq)
		{
			continue;
		}

		const FInventoryStack Stack = Pickup->GetPickupItems();
		const int32 Added = Inventory->AddStack(Stack, /*allowPartialAdd=*/true);

		if (Added <= 0)
		{
			// INVENTAIRE PLEIN : le pickup reste au sol, intact. Rien n'est détruit en silence.
			if (!bLoggedFullThisHold)
			{
				UE_LOG(LogHPVacuum, Log, TEXT("[HP] Vacuum : inventaire plein, le loot reste au sol."));
				bLoggedFullThisHold = true;
			}
			continue;
		}

		++Handled;
		Pickup->Multicast_PlayPickupEffect(); // le retour visuel du ramassage vanilla

		if (Added >= Stack.NumItems)
		{
			Pickup->Destroy();
		}
		else
		{
			// Partiellement aspiré : le reste demeure dans le pickup, au sol.
			FInventoryStack Remaining = Stack;
			Remaining.NumItems -= Added;
			Pickup->SetPickupItems_Direct(Remaining);
		}
	}
}

void AHP_VacuumCleaner::SetGripOffset(const FVector& NewOffset)
{
	GripOffset = NewOffset;
	if (VacuumMeshComponent)
	{
		VacuumMeshComponent->SetRelativeLocation(GripOffset);
	}
}

void AHP_VacuumCleaner::SetGripRotation(const FRotator& NewRotation)
{
	GripRotation = NewRotation;
	if (VacuumMeshComponent)
	{
		VacuumMeshComponent->SetRelativeRotation(GripRotation);
	}
}
