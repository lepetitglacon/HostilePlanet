#include "Weapons/HP_PrecisionRifle.h"
#include "Weapons/HP_PrecisionRifleAmmo.h"
#include "Weapons/HP_PrecisionRifleDescriptor.h"
#include "Weapons/HP_ScopeAlignComponent.h"

#include "CharacterAnimationTypes.h"
#include "Equipment/FGAmmoType.h"
#include "FGCameraModifierLimitFOV.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerControllerBase.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "FGInventoryComponent.h"
#include "FGInventoryComponentEquipment.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Resources/FGItemDescriptor.h"
#include "GameFramework/PlayerController.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPRifleScope, Log, All);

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
	// (garanti sur une arme à 1 balle). Attaché au mesh de l'arme : il suit
	// l'alignement de visée sans traitement particulier.
	MagazineMeshComponent = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("RifleMagazineMesh"));
	MagazineMeshComponent->SetupAttachment(RifleMeshComponent);
	mCurrentMagazineMesh = MagazineMeshComponent;

	// Le mesh custom (modélisé sous Blender, voir docs/recettes/import-blender-ue5-arme.md).
	// Il est modélisé aux conventions dont ce code a besoin : canon vers +X (donc
	// aucune rotation de montage à compenser) et ORIGINE À LA POIGNÉE (c'est ce
	// point qui se pose sur hand_rSocket). La lunette y est intégrée.
	WeaponMeshAsset = TSoftObjectPtr<USkeletalMesh>(
		FSoftObjectPath(TEXT("/HostilePlanet/Weapons/SK_HP_PrecisionRifle.SK_HP_PrecisionRifle")));

	// Le chargeur fait partie du mesh custom : lui donner en plus le chargeur
	// vanilla collerait un second magasin flottant sur l'arme. On laisse le
	// COMPOSANT en place (mCurrentMagazineMesh ne doit pas être nul, le jeu s'en
	// sert au rechargement) mais sans asset.
	MagazineMeshAsset.Reset();

	// Corps de l'arme : du CAOUTCHOUC vanilla, noir et mat par nature. Le matériau
	// du Rifle vanilla portait la livrée FICSIT (orange et bleu, très brillante),
	// qui ne convient pas à une arme de précision. Pas de variante 1P pour le
	// caoutchouc : on réutilise le même en première personne, on perd juste la
	// correction panini sur les bords.
	// Alternatives sombres si celui-ci est trop lisse : MI_ConveyorBelt_Mk1_01
	// (caoutchouc à crampons) ou MI_Beams_01 (métal sombre).
	BodyMaterialAsset = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(
		TEXT("/Game/FactoryGame/Resource/Parts/Rubber/Material/MI_Rubber_01.MI_Rubber_01")));
	BodyMaterial1pAsset = BodyMaterialAsset;

	// --- Lunette 3D (assemblage de meshes vanilla, voir BuildScopeAssembly) --
	// Le montage : son origine est l'OCULAIRE (ouverture arrière du tube), son
	// X+ l'axe optique vers l'avant. Tube et réticule sont posés dans ce repère.
	ScopeMountComponent = CreateDefaultSubobject<USceneComponent>(TEXT("ScopeMount"));
	ScopeMountComponent->SetupAttachment(RifleMeshComponent);

	ScopeTubeComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ScopeTube"));
	ScopeTubeComponent->SetupAttachment(ScopeMountComponent);

	ReticleHComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ScopeReticleH"));
	ReticleHComponent->SetupAttachment(ScopeMountComponent);

	ReticleVComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ScopeReticleV"));
	ReticleVComponent->SetupAttachment(ScopeMountComponent);

	// Décor pur : aucune pièce de lunette ne doit ni bloquer un tir ni
	// projeter d'ombre dans l'œil du tireur.
	for (UStaticMeshComponent* Part : { ScopeTubeComponent.Get(), ReticleHComponent.Get(), ReticleVComponent.Get() })
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCastShadow(false);
	}

	// LE point de visée (équivalent C++ du SOCKET_Aim) : à l'origine du montage,
	// donc au centre de l'oculaire, X+ le long de l'axe optique. Tout
	// l'alignement de UHP_ScopeAlignComponent repose sur lui.
	AimPointComponent = CreateDefaultSubobject<USceneComponent>(TEXT("ScopeAimPoint"));
	AimPointComponent->SetupAttachment(ScopeMountComponent);

	// L'alignement œil-lunette : tick TG_PostUpdateWork, coupé hors visée.
	// On ne touche PAS au tick de l'acteur (TG_PrePhysics, désactivé par le CDO
	// d'AFGEquipment) : la logique d'AFGWeapon compte dessus.
	ScopeAlignComponent = CreateDefaultSubobject<UHP_ScopeAlignComponent>(TEXT("ScopeAlign"));
	ScopeAlignComponent->SetupAttachment(RifleMeshComponent);

	// Assets vanilla de la lunette (vérifiés présents dans le pak du jeu) :
	//   - réticule : cylindre moteur (Ø 100 uu × 100 uu, pivot centre, axe Z),
	//     référencé par DefaultGame.ini vanilla donc sûr en Shipping ;
	//   - matériau : plafonnier vanilla passé en MID émissif rouge-orangé,
	//     repli signal de train rouge si le MID échoue.
	//
	// Le CORPS de la lunette, lui, a droit à une liste de candidats : on ne peut pas
	// lire la géométrie d'un .uasset depuis le disque. SM_SteelPipe_01 avait été
	// choisi sur la foi de son nom et s'est révélé être un FAGOT DE TROIS TUYAUX
	// (c'est le mesh de l'objet d'inventaire), d'où trois ouvertures en jeu. Leçon :
	// préférer un mesh de BUILDABLE — un segment de conduite se répète le long d'un
	// tuyau, il ne peut donc être qu'un tube unique, droit, ouvert aux deux bouts.
	// Les suivants permettent de cycler en jeu (/hp rifle scope tube N) sans repayer
	// un ship de 35 min par essai.
	ScopeTubeMeshCandidates = {
		// [0] segment droit du pipeline : tube unique par construction.
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
			TEXT("/Game/FactoryGame/Buildable/Factory/Pipeline/Mesh/SM_Pipe.SM_Pipe"))),
		// [1] la même conduite en version non-spline.
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
			TEXT("/Game/FactoryGame/Buildable/Factory/Pipeline/Mesh/SM_Pipe_Static.SM_Pipe_Static"))),
		// [2] cylindre VFX : coque ouverte, sans bouchons.
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
			TEXT("/Game/FactoryGame/VFX/Mesh/SM_VFX_Cylinder_01.SM_VFX_Cylinder_01"))),
		// [3] le fagot de trois tuyaux d'origine, gardé comme témoin.
		TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(
			TEXT("/Game/FactoryGame/Resource/Parts/SteelPipe/SM_SteelPipe_01.SM_SteelPipe_01"))),
	};
	ScopeTubeVariant = 0;
	ScopeTubeMeshAsset = ScopeTubeMeshCandidates[ScopeTubeVariant];

	ReticleBarMeshAsset = TSoftObjectPtr<UStaticMesh>(
		FSoftObjectPath(TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	ReticleMaterialAsset = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/Factory/CeilingLight/Material/MI_CeilingLight_01.MI_CeilingLight_01")));
	ReticleMaterialFallbackAsset = TSoftObjectPtr<UMaterialInterface>(
		FSoftObjectPath(TEXT("/Game/FactoryGame/Buildable/Factory/Train/Signal/MI_TrainSignal_Red.MI_TrainSignal_Red")));

	// Sockets, repris du Rifle vanilla (Equip_Rifle) :
	//   - hand_rSocket : main droite du squelette 1P du joueur (1PCharacter_Skeleton)
	//   - MuzzleSocket : bouche du canon sur le squelette de SK_Rifle_01
	// Sans eux l'arme s'attache au pivot du mesh (donc aux pieds) et les tirs
	// partent du centre de l'arme au lieu du canon.
	mAttachSocket = TEXT("hand_rSocket");
	mMuzzleSocketName = TEXT("MuzzleSocket");

	// ⚠️ LA LIGNE QUI FAIT TENIR L'ARME. Sans elle, mArmAnimation vaut AE_None :
	// le personnage n'a AUCUNE pose de tenue d'arme, ses bras restent en pose par
	// défaut, et comme l'arme est juste attachée au socket de la main elle part à
	// la verticale hors de l'écran (symptôme observé debout ; accroupi, l'anim de
	// base tombait par hasard sur quelque chose de plausible).
	//
	// COMMENT LE JEU FAIT — il n'y a PAS de poses à écrire arme par arme. Le
	// Blueprint d'animation du personnage contient un jeu COMPLET de poses par
	// CATÉGORIE d'équipement (repos, marche, course, accroupi, saut, glissade), et
	// cet enum choisit la catégorie. AE_Rifle = celle du fusil vanilla : on hérite
	// donc gratuitement de la tenue à deux mains et de la course avec arme.
	// (Même mécanisme que HP_RepairTool, qui prend AE_Generic1Hand.)
	mArmAnimation = EArmEquipment::AE_Rifle;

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

	// La lunette : chargement des assets vanilla + mise à l'échelle mesurée.
	BuildScopeAssembly();

	// Initialise le magazine. Normalement fait par le Blueprint lors de l'equip,
	// mais comme notre arme est spawnée directement en C++ il faut le faire ici.
	if (!mCurrentMagazineObject && mCurrentAmmunitionClass)
	{
		InitializeMagazineObject();
	}
}

void AHP_PrecisionRifle::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Filet : mort ou destruction en pleine visée (UnEquip couvre le chemin
	// normal). Rend FOV, sensibilité et pose avant que l'acteur ne disparaisse.
	if (mIsScoped)
	{
		ExitScope();
	}

	// Le modificateur de FOV appartient au CameraManager du joueur, pas à nous :
	// on le retire pour ne pas en accumuler un par fusil équipé.
	if (APlayerCameraManager* CamManager = mScopeCameraManager.Get())
	{
		if (UFGCameraModifierLimitFOV* Modifier = mScopeFOVModifier.Get())
		{
			CamManager->RemoveCameraModifier(Modifier);
		}
	}
	mScopeFOVModifier = nullptr;
	mScopeCameraManager = nullptr;

	Super::EndPlay(EndPlayReason);
}

UMaterialInterface* AHP_PrecisionRifle::CreateReticleMaterial()
{
	// MID émissif rouge-orangé sur le plafonnier vanilla. Le paramètre s'appelle
	// vraiment « Emissive Strenght » — la faute de frappe est dans l'asset du jeu,
	// ne pas la « corriger » : un nom inconnu échoue en silence.
	if (UMaterialInterface* BaseMaterial = ReticleMaterialAsset.LoadSynchronous())
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMaterial, this))
		{
			MID->SetVectorParameterValue(TEXT("Emissive Color"), FLinearColor(1.0f, 0.22f, 0.05f));
			MID->SetScalarParameterValue(TEXT("Emissive Strenght"), 20.0f);
			return MID;
		}
	}

	// Repli : le rouge fixe du signal de train.
	return ReticleMaterialFallbackAsset.LoadSynchronous();
}

void AHP_PrecisionRifle::ApplyCustomMeshMaterials()
{
	if (!RifleMeshComponent)
	{
		return;
	}

	// Slot 0 = corps, slot 1 = réticule : l'ordre vient du mesh Blender. Un slot
	// laissé vide rend le mesh invisible ou magenta, donc on pose les deux.
	UMaterialInterface* BodyMaterial = BodyMaterialAsset.LoadSynchronous();
	UMaterialInterface* ReticleMaterial = CreateReticleMaterial();

	if (BodyMaterial)
	{
		RifleMeshComponent->SetMaterial(0, BodyMaterial);
	}
	if (ReticleMaterial)
	{
		RifleMeshComponent->SetMaterial(1, ReticleMaterial);
	}

	UE_LOG(LogHPRifleScope, Log,
		TEXT("Mesh custom : %d slot(s), corps %s, reticule %s"),
		RifleMeshComponent->GetNumMaterials(),
		BodyMaterial ? TEXT("ok") : TEXT("INTROUVABLE"),
		ReticleMaterial ? TEXT("ok") : TEXT("INTROUVABLE"));

	// --- Vue première personne -------------------------------------------
	// mComponentNameToFirstPersonMaterials remappe, PAR NOM DE COMPOSANT, les
	// matériaux vers leur variante 1P (celle qui a le switch panini). La table
	// doit avoir AUTANT D'ENTRÉES QUE LE MESH A DE SLOTS : un remap incomplet ne
	// s'applique pas du tout.
	UMaterialInterface* Body1p = BodyMaterial1pAsset.LoadSynchronous();
	if (Body1p || ReticleMaterial)
	{
		FFirstPersonMaterialArray Materials1p;
		Materials1p.FirstPersonMaterials.Add(Body1p ? Body1p : BodyMaterial);
		Materials1p.FirstPersonMaterials.Add(ReticleMaterial);
		mComponentNameToFirstPersonMaterials.Add(RifleMeshComponent->GetFName(), Materials1p);
	}
}

void AHP_PrecisionRifle::BuildScopeAssembly()
{
	// Position du montage sur l'arme — réglable en jeu (/hp rifle scope offset|rot)
	// puis à figer dans les défauts des UPROPERTY.
	if (ScopeMountComponent)
	{
		ScopeMountComponent->SetRelativeLocation(ScopeMountOffset);
		ScopeMountComponent->SetRelativeRotation(ScopeMountRotation);
	}

	// --- Mesh custom : la lunette est DANS le mesh ------------------------
	// Plus rien à assembler : le montage ci-dessus a placé AimPointComponent à
	// l'oculaire, et c'est tout ce dont l'alignement a besoin. On coupe les
	// pièces de l'assemblage de secours pour ne pas doubler l'optique.
	if (bScopeIsPartOfWeaponMesh)
	{
		for (UStaticMeshComponent* Part : { ScopeTubeComponent.Get(), ReticleHComponent.Get(), ReticleVComponent.Get() })
		{
			if (Part)
			{
				Part->SetStaticMesh(nullptr);
				Part->SetVisibility(false);
			}
		}

		ApplyCustomMeshMaterials();
		return;
	}

	// --- Le tube --------------------------------------------------------
	UStaticMesh* TubeMesh = ScopeTubeMeshAsset.LoadSynchronous();
	if (TubeMesh && ScopeTubeComponent)
	{
		ScopeTubeComponent->SetStaticMesh(TubeMesh);
		// Un seul slot de matériau, déjà correct sur le tuyau vanilla : on n'y touche pas.

		// Dimensions réelles du tuyau : inconnues depuis le disque, on les mesure
		// (même pattern que le conteneur de munitions des tourelles).
		const FBox Box = TubeMesh->GetBoundingBox();
		const FVector Size = Box.GetSize();
		UE_LOG(LogHPRifleScope, Log,
			TEXT("Tube de lunette %s : boite %s, centre %s"),
			*TubeMesh->GetName(), *Size.ToString(), *Box.GetCenter().ToString());

		// L'axe du tube = celui qui N'EST PAS un des deux côtés de la section.
		// Un tube a une section circulaire : deux dimensions égales (le diamètre)
		// et une troisième qui est la longueur. On cherche donc l'INTRUS, pas le
		// plus grand — les mesures en jeu ont démenti l'heuristique « plus grand
		// côté » : SM_Pipe fait 100 x 150 x 150, son axe est X, soit le PLUS PETIT
		// (150 est son diamètre). SM_SteelPipe_01 fait 74 x 70 x 99, axe Z.
		const float DiffX = FMath::Abs(Size.Y - Size.Z); // X intrus si Y ≈ Z
		const float DiffY = FMath::Abs(Size.X - Size.Z);
		const float DiffZ = FMath::Abs(Size.X - Size.Y);

		int32 LongAxis = 0;
		if (DiffY < DiffX) { LongAxis = 1; }
		if (DiffZ < FMath::Min(DiffX, DiffY)) { LongAxis = 2; }

		// Cylindre parfait (les trois côtés égaux, ex. SM_VFX_Cylinder_01 en
		// 200x200x200) : l'intrus est indécidable, on prend Z — les cylindres
		// d'UE et des VFX sont modélisés debout.
		if (DiffX <= KINDA_SMALL_NUMBER && DiffY <= KINDA_SMALL_NUMBER && DiffZ <= KINDA_SMALL_NUMBER)
		{
			LongAxis = 2;
		}

		// Échelle calculée depuis les dimensions mesurées : ~32 cm de long, Ø ~5 cm.
		FVector Scale(1.0f);
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const float TargetSize = (Axis == LongAxis) ? ScopeTubeLength : ScopeTubeOuterDiameter;
			Scale[Axis] = (Size[Axis] > KINDA_SMALL_NUMBER) ? TargetSize / Size[Axis] : 1.0f;
		}

		// Rotation qui couche l'axe long du tuyau sur X+ (l'axe optique).
		FVector LongAxisVector = FVector::ZeroVector;
		LongAxisVector[LongAxis] = 1.0f;
		const FQuat Rotation = FQuat::FindBetweenNormals(LongAxisVector, FVector::XAxisVector);

		// Translation : l'ouverture ARRIÈRE (oculaire) sur l'origine du montage,
		// le tube s'étend de X=0 (œil) à X=ScopeTubeLength (objectif).
		// Composant : p' = R·(S·p) + T, donc T = centre_voulu − R·(S·centre_mesuré).
		const FVector Location =
			FVector(ScopeTubeLength * 0.5f, 0.0f, 0.0f) - Rotation.RotateVector(Scale * Box.GetCenter());

		ScopeTubeComponent->SetRelativeTransform(FTransform(Rotation, Location, Scale));
	}
	else
	{
		UE_LOG(LogHPRifleScope, Warning, TEXT("Tube de lunette introuvable : %s"),
			*ScopeTubeMeshAsset.ToString());
	}

	// --- Le réticule ------------------------------------------------------
	UMaterialInterface* ReticleMaterial = CreateReticleMaterial();

	if (UStaticMesh* BarMesh = ReticleBarMeshAsset.LoadSynchronous())
	{
		// Croix en + aux 2/3 avant du tube. Barres : Ø ~1,8 mm (un trait, pas un
		// poteau), longueur ≈ diamètre du tube (les bouts s'enfoncent dans la paroi).
		const float ReticleX = ScopeTubeLength * (2.0f / 3.0f);
		const float BarLength = ScopeTubeOuterDiameter * 0.92f;
		const float BarDiameter = 0.18f;
		// Cylindre moteur : Ø 100 uu × 100 uu de haut, pivot au centre, axe Z.
		const FVector BarScale(BarDiameter / 100.0f, BarDiameter / 100.0f, BarLength / 100.0f);

		if (ReticleHComponent)
		{
			ReticleHComponent->SetStaticMesh(BarMesh);
			// Roll 90° : l'axe Z du cylindre se couche sur Y — barre horizontale.
			ReticleHComponent->SetRelativeTransform(
				FTransform(FRotator(0.0f, 0.0f, 90.0f), FVector(ReticleX, 0.0f, 0.0f), BarScale));
			if (ReticleMaterial)
			{
				ReticleHComponent->SetMaterial(0, ReticleMaterial);
			}
		}

		if (ReticleVComponent)
		{
			ReticleVComponent->SetStaticMesh(BarMesh);
			// Axe Z du cylindre déjà vertical — barre verticale telle quelle.
			ReticleVComponent->SetRelativeTransform(
				FTransform(FRotator::ZeroRotator, FVector(ReticleX, 0.0f, 0.0f), BarScale));
			if (ReticleMaterial)
			{
				ReticleVComponent->SetMaterial(0, ReticleMaterial);
			}
		}
	}
	else
	{
		UE_LOG(LogHPRifleScope, Warning, TEXT("Barre de reticule introuvable : %s"),
			*ReticleBarMeshAsset.ToString());
	}

	// AimPointComponent reste à l'identité sur le montage : centre de l'oculaire,
	// X+ le long de l'axe optique. Rien à poser, c'est sa définition.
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

	ApplyGripTransform();

	// Allume le tick du composant : il porte le recul, qui doit fonctionner dès le
	// tir de hanche et pas seulement en visée.
	if (ScopeAlignComponent)
	{
		ScopeAlignComponent->SetEquipped(true);
	}
}

void AHP_PrecisionRifle::PlayFireEffect_Implementation(UFGAmmoType* AmmoTypeObject)
{
	Super::PlayFireEffect_Implementation(AmmoTypeObject);

	// Recul et secousse sont de la CAMÉRA : joueur local uniquement.
	if (!IsLocalInstigator())
	{
		return;
	}

	// Relance le cycle depuis zéro (un tir pendant un recul en cours l'écrase
	// plutôt que de s'y ajouter — sinon deux tirs rapprochés enverraient la visée
	// au plafond).
	mRecoilElapsed = 0.0f;
	mRecoilRandomYaw = FMath::FRandRange(-RecoilYaw, RecoilYaw);
}

void AHP_PrecisionRifle::TickRecoil(float DeltaSeconds)
{
	if (mRecoilElapsed < 0.0f)
	{
		return;
	}

	AFGCharacterPlayer* Character = GetInstigatorCharacter();
	APlayerController* PC = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (!PC)
	{
		mRecoilElapsed = -1.0f;
		return;
	}

	mRecoilElapsed += DeltaSeconds;
	const float T = (RecoilDuration > KINDA_SMALL_NUMBER)
		? FMath::Clamp(mRecoilElapsed / RecoilDuration, 0.0f, 1.0f) : 1.0f;

	// Courbe du recul : sin(pi*T) monte vite et redescend a zero — le canon se
	// cabre puis revient. L'arme n'emporte donc PAS la visee du joueur.
	const float Envelope = FMath::Sin(PI * T);
	// Secousse : oscillation rapide qui s'eteint avec (1-T).
	const float Shake = FMath::Sin(T * 55.0f) * (1.0f - T);

	const float TargetPitch = RecoilPitch * Envelope + RecoilShake * Shake;
	const float TargetYaw = mRecoilRandomYaw * Envelope + RecoilShake * 0.5f * Shake;

	// On applique le DELTA par rapport a ce qui est deja en place : la rotation de
	// controle appartient au joueur, on ne fait que la decaler temporairement.
	const float DeltaPitch = TargetPitch - mRecoilAppliedPitch;
	const float DeltaYaw = TargetYaw - mRecoilAppliedYaw;

	FRotator Rot = PC->GetControlRotation();
	Rot.Pitch += DeltaPitch;   // + = vers le haut
	Rot.Yaw += DeltaYaw;
	PC->SetControlRotation(Rot);

	mRecoilAppliedPitch = TargetPitch;
	mRecoilAppliedYaw = TargetYaw;

	if (T >= 1.0f)
	{
		// Fin de cycle : l'enveloppe vaut 0, donc l'offset applique est nul et la
		// visee est exactement revenue d'ou elle venait.
		mRecoilElapsed = -1.0f;
		mRecoilAppliedPitch = 0.0f;
		mRecoilAppliedYaw = 0.0f;
	}
}

void AHP_PrecisionRifle::ApplyGripTransform()
{
	// AE_Rifle pose la main du personnage pour la géométrie du fusil VANILLA.
	// Notre mesh custom n'a ni la même poignée ni le même équilibre : il faut donc
	// pouvoir décaler l'arme dans la main. Réglable en jeu (/hp rifle grip ...)
	// puis à figer ici — on ne devine pas un placement à la main, on le voit.
	if (RifleMeshComponent)
	{
		RifleMeshComponent->SetRelativeLocation(GripOffset);
		RifleMeshComponent->SetRelativeRotation(GripRotation);
	}
}

void AHP_PrecisionRifle::SetGripOffset(const FVector& NewOffset)
{
	GripOffset = NewOffset;
	ApplyGripTransform();
}

void AHP_PrecisionRifle::SetGripRotation(const FRotator& NewRotation)
{
	GripRotation = NewRotation;
	ApplyGripTransform();
}

void AHP_PrecisionRifle::UnEquip()
{
	// Sort du mode visée si on y est encore.
	if (mIsScoped)
	{
		ExitScope();
	}

	// Arme rangée : plus de recul à faire avancer, on coupe le tick.
	mRecoilElapsed = -1.0f;
	mRecoilAppliedPitch = 0.0f;
	mRecoilAppliedYaw = 0.0f;
	if (ScopeAlignComponent)
	{
		ScopeAlignComponent->SetEquipped(false);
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

	// L'état de visée vaut PARTOUT : la dispersion réduite (UpdateDispersion)
	// doit s'appliquer aussi côté serveur, qui reçoit le même événement.
	mIsScoped = true;

	// Tout ce qui suit est caméra/écran/souris : joueur LOCAL uniquement.
	// HandleDefaultEquipmentActionEvent tourne aussi côté serveur — sans cette
	// garde, un hôte écope du zoom des clients.
	if (!IsLocalInstigator())
	{
		return;
	}

	AFGCharacterPlayer* Character = GetInstigatorCharacter();
	APlayerController* PC = Character ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (!PC)
	{
		return;
	}

	// --- FOV : UFGCameraModifierLimitFOV du jeu -------------------------
	// Fondu natif (mFadeOutDuration) et surtout : il RESPECTE le FOV que le
	// joueur a choisi dans ses options, contrairement à l'ancien
	// SetFOV(mDefaultFOV=90 en dur) qui l'écrasait à la sortie.
	if (APlayerCameraManager* CamManager = PC->PlayerCameraManager)
	{
		mScopeCameraManager = CamManager;

		UFGCameraModifierLimitFOV* Modifier = mScopeFOVModifier.Get();
		if (!Modifier)
		{
			Modifier = Cast<UFGCameraModifierLimitFOV>(
				CamManager->AddNewCameraModifier(UFGCameraModifierLimitFOV::StaticClass()));
			mScopeFOVModifier = Modifier;
		}

		// FOV « avant visée », référence du ratio de sensibilité. Le POV du cache
		// est ce qui est réellement rendu : on ne le prend que si notre propre
		// zoom n'est pas encore en train de s'y appliquer (re-visée pendant le
		// fondu de sortie).
		const float CachedFOV = CamManager->GetCameraCacheView().FOV;
		const bool bZoomStillActive = (Modifier && Modifier->IsCameraModifierActive()) || mUsedDirectFOVLock;
		if (!bZoomStillActive && CachedFOV > 5.0f)
		{
			mPreScopeFOV = CachedFOV;
		}
		else if (mPreScopeFOV <= 5.0f)
		{
			mPreScopeFOV = 90.0f; // repli si on n'a jamais rien mesuré
		}

		// PAS de SetTargetFOV(ScopeFOV) ici : ce serait un zoom instantané.
		// C'est ApplyScopeBlend(), appelé chaque frame par le composant
		// d'alignement, qui fait monter le FOV en même temps que l'arme.
		if (!Modifier)
		{
			// Repli si le modificateur n'a pas pu être créé : verrou direct,
			// piloté lui aussi frame par frame. La sortie propre est UnlockFOV().
			mUsedDirectFOVLock = true;
		}
	}

	// --- Sensibilité souris proportionnelle au zoom ----------------------
	// Sans ça, à 3-4x la souris balaye trop vite et la visée est injouable.
	// Mono-axe (X) en v1 : SetMouseSensitivity règle les deux axes ensemble.
	if (AFGPlayerControllerBase* PCBase = Cast<AFGPlayerControllerBase>(PC))
	{
		mScopedController = PCBase;
		mSavedSensitivityX = PCBase->GetMouseSensitivityX();
		PCBase->SetMouseSensitivity(mSavedSensitivityX * (ScopeFOV / mPreScopeFOV));
		mSensitivityScaled = true;
	}

	// --- Alignement œil-lunette ------------------------------------------
	if (ScopeAlignComponent)
	{
		ScopeAlignComponent->StartAlign();
	}
}

void AHP_PrecisionRifle::ExitScope()
{
	if (!mIsScoped)
	{
		return;
	}

	mIsScoped = false;

	// Tout ce qui suit ne concerne que le joueur local — et n'a rien posé
	// ailleurs : les refs faibles sont nulles chez les autres.

	// Lance la DESCENTE (pose + FOV). Le composant redescend l'alpha puis appelle
	// OnScopeBlendFinished() : c'est là que le FOV est vraiment rendu.
	const bool bWillBlendOut = ScopeAlignComponent && ScopeAlignComponent->IsComponentTickEnabled();
	if (ScopeAlignComponent)
	{
		ScopeAlignComponent->StopAlign();
	}

	// Si le composant ne tickera pas (arme déséquipée, acteur détruit, jamais
	// entré en alignement), personne ne finira la descente : on rend la caméra
	// tout de suite, sinon le joueur reste zoomé pour de bon.
	if (!bWillBlendOut)
	{
		ReleaseScopeCamera();
	}

	// Rend sa sensibilité au joueur.
	if (mSensitivityScaled)
	{
		if (AFGPlayerControllerBase* PCBase = mScopedController.Get())
		{
			PCBase->SetMouseSensitivity(mSavedSensitivityX);
		}
		mSensitivityScaled = false;
	}
}

void AHP_PrecisionRifle::ApplyScopeBlend(float Alpha)
{
	// Le FOV suit l'alpha de la pose : zoom et geste d'épaulé arrivent ensemble.
	// SetTargetFOV engage instantanément, donc c'est à NOUS de lui donner une
	// valeur déjà interpolée à chaque frame.
	const float BlendedFOV = FMath::Lerp(mPreScopeFOV, ScopeFOV, FMath::Clamp(Alpha, 0.0f, 1.0f));

	if (APlayerCameraManager* CamManager = mScopeCameraManager.Get())
	{
		// LES DEUX MECANISMES, vers la MEME valeur. Le modificateur du jeu est le
		// chemin « propre », mais rien ne garantit qu'il l'emporte sur le FOV
		// scaling des options FG ; le verrou direct, lui, est deterministe. Viser
		// la meme valeur avec les deux ne peut pas se contredire, et evite un
		// aller-retour de diagnostic pour savoir lequel gagne. La sortie relache
		// les deux (ResetTargetFOV + UnlockFOV).
		if (UFGCameraModifierLimitFOV* Modifier = mScopeFOVModifier.Get())
		{
			Modifier->SetTargetFOV(BlendedFOV);
		}
		CamManager->SetFOV(BlendedFOV);
		mUsedDirectFOVLock = true;
	}
}

void AHP_PrecisionRifle::OnScopeBlendFinished()
{
	// La descente est terminée : le FOV est revenu à mPreScopeFOV, on peut rendre
	// la main au joueur pour de bon (sinon son réglage d'options resterait figé).
	ReleaseScopeCamera();
}

void AHP_PrecisionRifle::ReleaseScopeCamera()
{
	if (APlayerCameraManager* CamManager = mScopeCameraManager.Get())
	{
		if (UFGCameraModifierLimitFOV* Modifier = mScopeFOVModifier.Get())
		{
			Modifier->ResetTargetFOV();
		}
		if (mUsedDirectFOVLock)
		{
			CamManager->UnlockFOV();
		}
	}
	mUsedDirectFOVLock = false;
}

float AHP_PrecisionRifle::GetCurrentCameraFOV() const
{
	// Le POV du cache est ce qui est REELLEMENT rendu, modificateurs compris :
	// si ce nombre reste a ~90 en visee, le zoom ne s'applique pas.
	if (const APlayerCameraManager* CamManager = mScopeCameraManager.Get())
	{
		return CamManager->GetCameraCacheView().FOV;
	}
	return -1.0f;
}

float AHP_PrecisionRifle::GetScopeBlendAlpha() const
{
	return ScopeAlignComponent ? ScopeAlignComponent->GetBlendAlpha() : -1.0f;
}

float AHP_PrecisionRifle::GetScopeBlendInTime() const
{
	return ScopeAlignComponent ? ScopeAlignComponent->GetBlendInTime() : 0.0f;
}

float AHP_PrecisionRifle::GetScopeBlendOutTime() const
{
	return ScopeAlignComponent ? ScopeAlignComponent->GetBlendOutTime() : 0.0f;
}

void AHP_PrecisionRifle::SetScopeBlendInTime(float NewTime)
{
	if (ScopeAlignComponent)
	{
		ScopeAlignComponent->SetBlendInTime(NewTime);
	}
}

void AHP_PrecisionRifle::SetScopeBlendOutTime(float NewTime)
{
	if (ScopeAlignComponent)
	{
		ScopeAlignComponent->SetBlendOutTime(NewTime);
	}
}

bool AHP_PrecisionRifle::SetScopeTubeVariant(int32 Index, FString& OutLabel)
{
	// Le sélecteur ne servait qu'à trouver un tube potable parmi les meshes
	// vanilla, faute de pouvoir lire leur géométrie depuis le disque. Le mesh
	// custom rend la question sans objet.
	if (bScopeIsPartOfWeaponMesh)
	{
		OutLabel = TEXT("sans effet : la lunette fait partie du mesh de l'arme");
		return false;
	}

	if (!ScopeTubeMeshCandidates.IsValidIndex(Index))
	{
		OutLabel = FString::Printf(TEXT("index hors bornes (0 a %d)"),
			ScopeTubeMeshCandidates.Num() - 1);
		return false;
	}

	ScopeTubeVariant = Index;
	ScopeTubeMeshAsset = ScopeTubeMeshCandidates[Index];

	// BuildScopeAssembly re-mesure la boite englobante du nouveau mesh et recalcule
	// echelle, rotation et position : chaque candidat a ses propres dimensions, donc
	// on ne peut pas se contenter de remplacer le mesh.
	BuildScopeAssembly();

	OutLabel = FString::Printf(TEXT("tube %d/%d : %s"),
		Index, ScopeTubeMeshCandidates.Num() - 1,
		*ScopeTubeMeshAsset.GetAssetName());
	return true;
}

void AHP_PrecisionRifle::SetScopeMountOffset(const FVector& NewOffset)
{
	ScopeMountOffset = NewOffset;
	if (ScopeMountComponent)
	{
		ScopeMountComponent->SetRelativeLocation(ScopeMountOffset);
	}
}

void AHP_PrecisionRifle::SetScopeMountRotation(const FRotator& NewRotation)
{
	ScopeMountRotation = NewRotation;
	if (ScopeMountComponent)
	{
		ScopeMountComponent->SetRelativeRotation(ScopeMountRotation);
	}
}

void AHP_PrecisionRifle::SetScopeFOV(float NewFOV)
{
	// Sous 5° le moteur devient inutilisable, au-dessus de 120° ce n'est plus un
	// zoom. (Rappel : plafond UTILE ~19° — au-delà de 6x le mesh 1P se déforme.)
	ScopeFOV = FMath::Clamp(NewFOV, 5.0f, 120.0f);

	// Si on est en visée, applique immédiatement (zoom ET sensibilité) : c'est
	// tout l'intérêt du réglage live.
	if (mIsScoped && IsLocalInstigator())
	{
		if (UFGCameraModifierLimitFOV* Modifier = mScopeFOVModifier.Get())
		{
			Modifier->SetTargetFOV(ScopeFOV);
		}
		else if (mUsedDirectFOVLock && mScopeCameraManager.IsValid())
		{
			mScopeCameraManager->SetFOV(ScopeFOV);
		}

		if (mSensitivityScaled && mScopedController.IsValid() && mPreScopeFOV > 5.0f)
		{
			mScopedController->SetMouseSensitivity(mSavedSensitivityX * (ScopeFOV / mPreScopeFOV));
		}
	}
}

float AHP_PrecisionRifle::GetScopeEyeDistance() const
{
	return ScopeAlignComponent ? ScopeAlignComponent->GetEyeDistance() : 0.0f;
}

void AHP_PrecisionRifle::SetScopeEyeDistance(float NewDistance)
{
	if (ScopeAlignComponent)
	{
		// Le composant borne (near clip ~10 cm + parois single-face du tube).
		ScopeAlignComponent->SetEyeDistance(NewDistance);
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
