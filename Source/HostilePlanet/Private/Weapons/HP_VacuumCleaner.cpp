#include "Weapons/HP_VacuumCleaner.h"

#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGItemPickup.h"
#include "Resources/FGItemDescriptor.h"

#include "CharacterAnimationTypes.h"

#include "Animation/AimOffsetBlendSpace.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPVacuum, Log, All);

AHP_VacuumCleaner::AHP_VacuumCleaner()
{
	// Les sept réglages obligatoires d'un équipement visible — copiés de AHP_RepairTool, qui les
	// tient lui-même de BulkUpgrade. Voir docs/recettes/equipement-tenu-en-main.md : un seul absent et
	// l'outil s'équipe, réagit au clic, mais reste INVISIBLE sans un mot dans les logs.
	mEquipmentSlot = EEquipmentSlot::ES_ARMS;
	mArmAnimation = EArmEquipment::AE_Generic1Hand; // gabarit générique à une main, comme l'outil de réparation
	mAttachSocket = TEXT("hand_rSocket");
	mNeedsDefaultEquipmentMappingContext = true; // sans ça, le clic n'arrive jamais
	mDefaultEquipmentActions = static_cast<uint8>(EDefaultEquipmentAction::PrimaryFire);

	// Tick actif : il déplace les loots en vol. Garde-fou dans Tick() — il ne travaille que sur le
	// serveur et seulement s'il y a quelque chose en vol.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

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

	// LE CÔNE DE VENT : accroché au COMPOSANT du mesh, pas à l'os — le repère d'un os importé de
	// Blender n'est pas prévisible (l'attache à NozzleSocket plaçait le cône loin devant la buse).
	// L'espace du composant, lui, est celui du modèle : origine à la poignée, bouche de la cloche
	// à x = 68, z = 10 cm. Le cône moteur (100 cm, pivot au CENTRE) pointe +Z : pitch -90
	// l'allonge vers +X ; centré à x = 110, il colle à la bouche (couvre ~60 → ~160 cm).
	// Verre vanilla en attendant un vrai matériau à panneur — asset éditeur, recette à part.
	WindConeComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WindCone"));
	WindConeComponent->SetMobility(EComponentMobility::Movable);
	WindConeComponent->SetupAttachment(VacuumMeshComponent);
	WindConeComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WindConeComponent->SetGenerateOverlapEvents(false);
	WindConeComponent->SetVisibility(false);
	WindConeComponent->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
	WindConeComponent->SetRelativeLocation(FVector(110.f, 0.f, 10.f));
	WindConeComponent->SetRelativeScale3D(FVector(0.4f, 0.4f, 1.f));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> ConeMaterial(
		TEXT("/Game/FactoryGame/Equipment/ObjectScanner/Material/MI_GlassBuilding_Inst.MI_GlassBuilding_Inst"));
	if (ConeMesh.Succeeded())     { WindConeComponent->SetStaticMesh(ConeMesh.Object); }
	if (ConeMaterial.Succeeded()) { WindConeComponent->SetMaterial(0, ConeMaterial.Object); }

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

void AHP_VacuumCleaner::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AHP_VacuumCleaner, bSuctionFx);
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

void AHP_VacuumCleaner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(SuctionTimerHandle);

	// Ne jamais laisser un loot en vol sans pilote : ce qui volait est ré-affiché sur place,
	// collision rendue, mesh de vol retiré.
	for (AFGItemPickup* Pickup : AttractedPickups)
	{
		if (IsValid(Pickup))
		{
			RemoveFlightVisual(Pickup);
			Pickup->SetActorHiddenInGame(false);
			Pickup->SetActorEnableCollision(true);
		}
	}
	AttractedPickups.Empty();
	FlightVisuals.Empty();

	Super::EndPlay(EndPlayReason);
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
	if (HasAuthority())
	{
		Server_SetSuction_Implementation(false);
	}
	else if (IsLocalInstigator())
	{
		Server_SetSuction(false);
	}
	Super::UnEquip();
}

void AHP_VacuumCleaner::Server_SetSuction_Implementation(bool bActive)
{
	bSuctionHeld = bActive;
	bSuctionFx = bActive;
	OnRep_SuctionFx(); // en écoute locale/solo, pas de rappel réseau : on applique nous-mêmes

	FTimerManager& TimerManager = GetWorldTimerManager();
	if (bActive)
	{
		bLoggedFullThisHold = false;
		// Premier balayage immédiat : le joueur clique, quelque chose se passe TOUT DE SUITE.
		CollectPulse();
		TimerManager.SetTimer(SuctionTimerHandle, this, &AHP_VacuumCleaner::CollectPulse, CollectPeriod, /*bLoop=*/true);
	}
	else
	{
		// On arrête de RECRUTER ; les loots déjà en vol finissent leur course dans Tick().
		TimerManager.ClearTimer(SuctionTimerHandle);
	}
}

void AHP_VacuumCleaner::OnRep_SuctionFx()
{
	if (WindConeComponent)
	{
		WindConeComponent->SetVisibility(bSuctionFx);
	}
}

void AHP_VacuumCleaner::CollectPulse()
{
	AFGCharacterPlayer* Player = GetInstigatorCharacter();
	UWorld* World = GetWorld();
	if (!Player || !World || !bSuctionHeld)
	{
		return;
	}

	const FVector Center = Player->GetActorLocation();
	const float RadiusSq = SuctionRadius * SuctionRadius;

	// Itération directe sur les pickups : leur nombre est petit (des drops), le balayage tourne à
	// 4 Hz seulement pendant le maintien — pas besoin d'index. Cible : les loots nés EN COURS DE
	// JEU. `RF_WasLoaded` — le discriminant éprouvé par /fauna loot clean — épargne les baies,
	// limaces et minerais placés dans la carte.
	for (TActorIterator<AFGItemPickup> It(World); It && AttractedPickups.Num() < MaxAttracted; ++It)
	{
		AFGItemPickup* Pickup = *It;
		if (!IsValid(Pickup) || Pickup->HasAnyFlags(RF_WasLoaded) || Pickup->IsPickedUp())
		{
			continue;
		}
		if (AttractedPickups.Contains(Pickup))
		{
			continue;
		}
		if (FVector::DistSquared(Center, Pickup->GetActorLocation()) > RadiusSq)
		{
			continue;
		}

		StartAttracting(Pickup);
	}
}

void AHP_VacuumCleaner::StartAttracting(AFGItemPickup* Pickup)
{
	// LE PICKUP NE BOUGE PAS — leçon du premier essai : déplacer l'acteur du jeu ne marche pas
	// (racine en mobilité Static, attaches variables selon la créature) et le mesh visible restait
	// planté au sol. On inverse : le pickup est CACHÉ sur place, et c'est un mesh À NOUS, porté
	// par l'outil en coordonnées monde, qui fait le vol. L'encaissement réel attend l'arrivée du
	// visuel — si l'inventaire est plein à ce moment-là, le pickup est simplement ré-affiché.
	Pickup->SetActorHiddenInGame(true);
	Pickup->SetActorEnableCollision(false);

	UStaticMesh* ItemMesh = UFGItemDescriptor::GetItemMesh(Pickup->GetPickupItemClass());
	UStaticMeshComponent* Visual = NewObject<UStaticMeshComponent>(this);
	if (ItemMesh)
	{
		Visual->SetStaticMesh(ItemMesh);
	}
	Visual->SetMobility(EComponentMobility::Movable);
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visual->SetGenerateOverlapEvents(false);
	Visual->SetUsingAbsoluteLocation(true);
	Visual->SetUsingAbsoluteRotation(true);
	Visual->SetUsingAbsoluteScale(true);
	Visual->SetupAttachment(GetRootComponent());
	Visual->RegisterComponent();
	Visual->SetWorldLocation(Pickup->GetActorLocation() + FVector(0.f, 0.f, 25.f));
	FlightVisuals.Add(Pickup, Visual);

	AttractedPickups.Add(Pickup);
}

void AHP_VacuumCleaner::RemoveFlightVisual(AFGItemPickup* Pickup)
{
	if (TObjectPtr<UStaticMeshComponent>* Visual = FlightVisuals.Find(Pickup))
	{
		if (IsValid(*Visual))
		{
			(*Visual)->DestroyComponent();
		}
		FlightVisuals.Remove(Pickup);
	}
}

void AHP_VacuumCleaner::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Le vol des loots est une affaire de serveur, et seulement s'il y a quelque chose en vol.
	if (!HasAuthority() || AttractedPickups.Num() == 0)
	{
		return;
	}

	AFGCharacterPlayer* Player = GetInstigatorCharacter();
	if (!Player)
	{
		return;
	}

	// Vers la poitrine plutôt que les pieds : la trajectoire se lit mieux et finit dans l'outil.
	const FVector Target = Player->GetActorLocation() + FVector(0.f, 0.f, 30.f);

	for (int32 Index = AttractedPickups.Num() - 1; Index >= 0; --Index)
	{
		AFGItemPickup* Pickup = AttractedPickups[Index];
		if (!IsValid(Pickup) || Pickup->IsPickedUp())
		{
			if (Pickup)
			{
				RemoveFlightVisual(Pickup);
			}
			AttractedPickups.RemoveAtSwap(Index);
			continue;
		}

		// C'est le VISUEL qui vole — le pickup, lui, reste caché sur place jusqu'au verdict.
		TObjectPtr<UStaticMeshComponent>* VisualPtr = FlightVisuals.Find(Pickup);
		UStaticMeshComponent* Visual = VisualPtr ? VisualPtr->Get() : nullptr;
		if (!IsValid(Visual))
		{
			AttractedPickups.RemoveAtSwap(Index);
			FinishAttracting(Pickup); // pas de visuel = encaissement immédiat, on ne bloque pas le loot
			continue;
		}

		const FVector Location = Visual->GetComponentLocation();
		const float Distance = FVector::Dist(Location, Target);

		if (Distance <= CollectDistance)
		{
			AttractedPickups.RemoveAtSwap(Index);
			FinishAttracting(Pickup);
			continue;
		}

		// Accélère en approchant (jusqu'à ×3 au contact) : l'aspiration « avale », elle ne
		// traîne pas le loot à vitesse constante. La rotation différencie « aspiré » de « traîné ».
		const float Closeness = 1.f - FMath::Clamp(Distance / FMath::Max(SuctionRadius, 1.f), 0.f, 1.f);
		const float Speed = AttractSpeed * (1.f + 2.f * Closeness);
		const float Step = FMath::Min(Speed * DeltaSeconds, Distance);
		Visual->SetWorldLocation(Location + (Target - Location).GetSafeNormal() * Step);
		Visual->AddWorldRotation(FRotator(0.f, 360.f * DeltaSeconds, 0.f));
	}
}

void AHP_VacuumCleaner::FinishAttracting(AFGItemPickup* Pickup)
{
	AFGCharacterPlayer* Player = GetInstigatorCharacter();
	UFGInventoryComponent* Inventory = Player ? Player->GetInventory() : nullptr;
	if (!Inventory)
	{
		Pickup->SetActorEnableCollision(true);
		return;
	}

	const FInventoryStack Stack = Pickup->GetPickupItems();
	const int32 Added = Inventory->AddStack(Stack, /*allowPartialAdd=*/true);

	if (Added <= 0)
	{
		// INVENTAIRE PLEIN : le pickup n'a jamais bougé — on le RÉ-AFFICHE là où il était,
		// collision rendue. Rien n'est détruit en silence.
		RemoveFlightVisual(Pickup);
		Pickup->SetActorHiddenInGame(false);
		Pickup->SetActorEnableCollision(true);
		if (!bLoggedFullThisHold)
		{
			UE_LOG(LogHPVacuum, Log, TEXT("[HP] Vacuum : inventaire plein, le loot reste au sol."));
			bLoggedFullThisHold = true;
		}
		return;
	}

	Pickup->Multicast_PlayPickupEffect(); // le retour visuel du ramassage vanilla

	RemoveFlightVisual(Pickup);

	if (Added >= Stack.NumItems)
	{
		Pickup->Destroy();
	}
	else
	{
		// Partiellement encaissé : le reste demeure dans le pickup, ré-affiché là où il était.
		FInventoryStack Remaining = Stack;
		Remaining.NumItems -= Added;
		Pickup->SetPickupItems_Direct(Remaining);
		Pickup->SetActorHiddenInGame(false);
		Pickup->SetActorEnableCollision(true);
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
