#include "Weapons/HP_PrecisionRifle.h"
#include "Weapons/HP_PrecisionRifleAmmo.h"
#include "Weapons/HP_PrecisionRifleDescriptor.h"

#include "FGCharacterPlayer.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "FGInventoryComponent.h"
#include "FGInventoryComponentEquipment.h"
#include "Resources/FGItemDescriptor.h"
#include "GameFramework/PlayerController.h"

AHP_PrecisionRifle::AHP_PrecisionRifle()
{
	// --- Meshes ---------------------------------------------------------
	// Obligatoire : AFGWeapon::mWeaponMesh est documenté « Set it in construction
	// script of BP », le jeu ne le crée jamais côté C++. Sans Blueprint il restait
	// nul et AFGWeapon::Equip crashait dessus (EXCEPTION_ACCESS_VIOLATION 0x170).
	RifleMeshComponent = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("RifleMesh"));
	if (!RootComponent)
	{
		RootComponent = RifleMeshComponent;
	}
	else
	{
		RifleMeshComponent->SetupAttachment(RootComponent);
	}
	mWeaponMesh = RifleMeshComponent;

	// Même problème pour le mesh du chargeur, utilisé au rechargement
	// (garanti sur une arme à 1 balle).
	MagazineMeshComponent = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("RifleMagazineMesh"));
	MagazineMeshComponent->SetupAttachment(RifleMeshComponent);
	mCurrentMagazineMesh = MagazineMeshComponent;

	// On emprunte les meshes du Rifle vanilla en attendant un modèle dédié.
	WeaponMeshAsset = TSoftObjectPtr<USkeletalMesh>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Equipment/Rifle/Mesh/SK_Rifle_01.SK_Rifle_01")));
	MagazineMeshAsset = TSoftObjectPtr<USkeletalMesh>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Equipment/Rifle/Mesh/SK_RifleMag.SK_RifleMag")));

	// Sockets, repris du Rifle vanilla (Equip_Rifle) :
	//   - hand_rSocket : main droite du squelette 1P du joueur (1PCharacter_Skeleton)
	//   - MuzzleSocket : bouche du canon sur le squelette de SK_Rifle_01
	// Sans eux l'arme s'attache au pivot du mesh (donc aux pieds) et les tirs
	// partent du centre de l'arme au lieu du canon.
	mAttachSocket = TEXT("hand_rSocket");
	mMuzzleSocketName = TEXT("MuzzleSocket");

	// Arme de bras (slot ARMS), comme le Rifle/Rebar Gun vanilla.
	mEquipmentSlot = EEquipmentSlot::ES_ARMS;

	// Le tir secondaire (clic droit) sert de viseur, donc on l'active.
	mDefaultEquipmentActions = static_cast<uint8>(EDefaultEquipmentAction::PrimaryFire)
	                         | static_cast<uint8>(EDefaultEquipmentAction::SecondaryFire);

	// Bolt-action : pas de rechargement automatique.
	mAutomaticallyReload = false;

	// Rechargement manuel relativement long (bolt-action).
	mReloadTime = 2.5f;

	// Multiplicateur de dégâts de l'arme.
	mWeaponDamageMultiplier = 2.5f;

	// Munitions autorisées : uniquement nos munitions de précision.
	mAllowedAmmoClasses.Add(UHP_PrecisionRifleAmmo::StaticClass());

	// Classe de munitions par défaut (évite d'être null au spawn).
	mDesiredAmmoClass = UHP_PrecisionRifleAmmo::StaticClass();
	mCurrentAmmunitionClass = UHP_PrecisionRifleAmmo::StaticClass();
}

void AHP_PrecisionRifle::BeginPlay()
{
	Super::BeginPlay();

	// Charge les meshes. Le composant existe déjà (créé dans le constructeur, c'est
	// lui qui évite le crash) ; ici on ne fait que lui donner son asset. Si le
	// chargement échoue, l'arme est invisible mais le jeu ne plante pas.
	if (RifleMeshComponent && !RifleMeshComponent->GetSkeletalMeshAsset())
	{
		if (USkeletalMesh* Mesh = WeaponMeshAsset.LoadSynchronous())
		{
			RifleMeshComponent->SetSkeletalMeshAsset(Mesh);
		}
	}

	if (MagazineMeshComponent && !MagazineMeshComponent->GetSkeletalMeshAsset())
	{
		if (USkeletalMesh* Mesh = MagazineMeshAsset.LoadSynchronous())
		{
			MagazineMeshComponent->SetSkeletalMeshAsset(Mesh);
		}
	}

	// Initialise le magazine. Normalement fait par le Blueprint lors de l'equip,
	// mais comme notre arme est spawnée directement en C++ il faut le faire ici.
	if (!mCurrentMagazineObject && mCurrentAmmunitionClass)
	{
		InitializeMagazineObject();
	}
}

bool AHP_PrecisionRifle::GiveTo(AFGCharacterPlayer* Player, FString& OutMessage)
{
	if (!Player)
	{
		OutMessage = TEXT("aucun joueur.");
		return false;
	}

	UFGInventoryComponent* Inventory = Player->GetInventory();
	if (!Inventory)
	{
		OutMessage = TEXT("inventaire du joueur introuvable.");
		return false;
	}

	// On donne l'ITEM, pas l'acteur. C'est le jeu qui spawnera et équipera
	// AHP_PrecisionRifle quand le joueur glissera l'item dans un slot de main
	// (voir UHP_PrecisionRifleDescriptor). Spawner l'acteur nous-mêmes sautait
	// tout ce pipeline : d'où l'arme aux pieds et le tir mort.
	// Sans ça, GetStackSize() renvoie INDEX_NONE pour nos items (leur cache de
	// taille de pile n'est jamais rempli, faute d'asset) et le jeu considère
	// qu'ils ne rentrent dans aucun slot : AddStack n'ajoute rien, en silence.
	UHP_PrecisionRifleDescriptor::EnsureStackSizeCached();
	UHP_PrecisionRifleAmmo::EnsureStackSizeCached();

	const TSubclassOf<UFGItemDescriptor> RifleClass = UHP_PrecisionRifleDescriptor::StaticClass();
	const FInventoryStack RifleStack(1, RifleClass);

	// On tente TOUJOURS l'ajout : c'est AddStack qui fait autorité, lui seul sait
	// vraiment si ça rentre. Les vérifications ci-dessous ne servent qu'au message
	// d'erreur — les utiliser comme garde-fou produisait des faux négatifs
	// (HasEnoughSpaceForItem repond non sur un inventaire a moitie vide).
	int32 AddedRifles = Inventory->AddStack(RifleStack, /* allowPartialAdd */ true);
	FString Destination = TEXT("dans l'inventaire");

	// Chemin rapide alternatif : AddItem fait moins de comptabilité qu'AddStack.
	// S'il passe là où AddStack échoue, le problème est dans le calcul de pile.
	if (AddedRifles <= 0 && Inventory->AddItem(FInventoryItem(RifleClass)))
	{
		AddedRifles = 1;
		Destination = TEXT("dans l'inventaire (via AddItem)");
	}

	// Repli : le slot de main. Y déposer l'item équipe l'arme immédiatement,
	// toujours via le pipeline du jeu.
	if (AddedRifles <= 0)
	{
		if (UFGInventoryComponentEquipment* ArmSlot = Player->GetEquipmentSlot(EEquipmentSlot::ES_ARMS))
		{
			AddedRifles = ArmSlot->AddStack(RifleStack, /* allowPartialAdd */ true);
			Destination = TEXT("directement dans un slot de main");
		}
	}

	if (AddedRifles <= 0)
	{
		// `pile` est la valeur clé : c'est la taille de pile que le jeu résout pour
		// notre descriptor. Si elle vaut 0, aucun slot ne peut accueillir l'item,
		// ce qui explique à la fois place=0 et AddStack qui n'ajoute rien.
		OutMessage = FString::Printf(
			TEXT("echec : autorise=%d place=%d autorite=%d slots=%d pile=%d pileMunition=%d"),
			Inventory->IsItemAllowed(RifleClass) ? 1 : 0,
			Inventory->HasEnoughSpaceForItem(FInventoryItem(RifleClass)) ? 1 : 0,
			Inventory->HasAuthority() ? 1 : 0,
			Inventory->GetSizeLinear(),
			UFGItemDescriptor::GetStackSize(RifleClass),
			UFGItemDescriptor::GetStackSize(UHP_PrecisionRifleAmmo::StaticClass()));
		return false;
	}

	// Les munitions, elles, sont un item comme un autre : Reload() les pioche
	// directement dans l'inventaire du joueur.
	static constexpr int32 StartingSpareAmmo = 30;
	const int32 AddedAmmo = Inventory->AddStack(
		FInventoryStack(StartingSpareAmmo, UHP_PrecisionRifleAmmo::StaticClass()),
		/* allowPartialAdd */ true);

	OutMessage = FString::Printf(
		TEXT("Fusil de precision ajoute %s, avec %d munitions."),
		*Destination,
		AddedAmmo);

	return true;
}

void AHP_PrecisionRifle::Equip(AFGCharacterPlayer* character)
{
	Super::Equip(character);

	if (!character)
	{
		return;
	}

	// Filet de sécurité : si l'arme a été spawnée hors du pipeline d'équipement
	// (personne ne l'a attachée, elle resterait posée par terre), on l'attache
	// nous-mêmes à la main droite du mesh première personne. Quand elle vient
	// d'un slot d'inventaire, le jeu s'en est déjà chargé et on ne touche à rien.
	if (RootComponent && !RootComponent->GetAttachParent())
	{
		if (USkeletalMeshComponent* Mesh1P = character->GetMesh1P())
		{
			AttachToComponent(Mesh1P, FAttachmentTransformRules::SnapToTargetIncludingScale, mAttachSocket);
		}
	}

	// Sauvegarde le FOV par défaut du joueur.
	if (APlayerController* PC = Cast<APlayerController>(character->GetController()))
	{
		if (APlayerCameraManager* CamManager = PC->PlayerCameraManager)
		{
			mDefaultFOV = CamManager->GetFOVAngle();
		}
	}
}

void AHP_PrecisionRifle::UnEquip()
{
	// Sort du mode visée si on y est encore.
	if (mIsScoped)
	{
		ExitScope();
	}

	Super::UnEquip();
}

void AHP_PrecisionRifle::HandleDefaultEquipmentActionEvent(
	EDefaultEquipmentAction action,
	EDefaultEquipmentActionEvent actionEvent)
{
	// Le clic droit (SecondaryFire) contrôle le viseur.
	if (action == EDefaultEquipmentAction::SecondaryFire)
	{
		if (actionEvent == EDefaultEquipmentActionEvent::Pressed)
		{
			EnterScope();
		}
		else if (actionEvent == EDefaultEquipmentActionEvent::Released)
		{
			ExitScope();
		}
		return; // On intercepte, pas de propagation au parent.
	}

	// Pour le tir principal et le reste, comportement normal d'AFGWeapon.
	Super::HandleDefaultEquipmentActionEvent(action, actionEvent);
}

void AHP_PrecisionRifle::EnterScope()
{
	if (mIsScoped)
	{
		return;
	}

	mIsScoped = true;

	// Réduit le FOV pour l'effet de zoom.
	if (AFGCharacterPlayer* Character = GetInstigatorCharacter())
	{
		if (APlayerController* PC = Cast<APlayerController>(Character->GetController()))
		{
			if (APlayerCameraManager* CamManager = PC->PlayerCameraManager)
			{
				CamManager->SetFOV(ScopeFOV);
			}
		}
	}
}

void AHP_PrecisionRifle::ExitScope()
{
	if (!mIsScoped)
	{
		return;
	}

	mIsScoped = false;

	// Restaure le FOV par défaut.
	if (AFGCharacterPlayer* Character = GetInstigatorCharacter())
	{
		if (APlayerController* PC = Cast<APlayerController>(Character->GetController()))
		{
			if (APlayerCameraManager* CamManager = PC->PlayerCameraManager)
			{
				CamManager->SetFOV(mDefaultFOV);
			}
		}
	}
}

void AHP_PrecisionRifle::UpdateDispersion(float DeltaSeconds)
{
	if (!GetInstigatorCharacter())
	{
		return;
	}

	// Protection : si le magazine n'est pas encore initialisé, ne rien faire.
	if (!mCurrentMagazineObject)
	{
		return;
	}

	// Sauvegarde la dispersion actuelle avant que la classe parente ne la modifie.
	const float PreviousDispersion = mCurrentDispersion;

	// Laisse la classe parente faire son calcul normal.
	Super::UpdateDispersion(DeltaSeconds);

	// Calcule la différence ajoutée par le parent et applique notre multiplicateur.
	const float AddedDispersion = mCurrentDispersion - PreviousDispersion;
	const float Multiplier = mIsScoped ? ScopedDispersionMultiplier : UnscopedDispersionMultiplier;

	// Recalcule la dispersion avec le multiplicateur approprié.
	mCurrentDispersion = PreviousDispersion + (AddedDispersion * Multiplier);
}
