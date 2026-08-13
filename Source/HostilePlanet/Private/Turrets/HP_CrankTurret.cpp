#include "Turrets/HP_CrankTurret.h"

#include "Components/LineBatchComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Creature/FGCreature.h"
#include "EnhancedInputComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGHealthComponent.h"
#include "FGInventoryComponent.h"
#include "FGPlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/DamageType.h"
#include "AkAudioEvent.h"
#include "AkGameplayStatics.h"
#include "DamageTypes/FGDamageType.h"
#include "FGHUD.h"
#include "Hologram/FGBuildableHologram.h"
#include "InputAction.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPCrankTurret, Log, All);

namespace
{
	/** Portée utile du tir (cm). Au-delà, le rebar ne fait plus rien — c'est une arme de contact. */
	constexpr float CrankRangeCm = 6000.f;
}

AHP_CrankTurret::AHP_CrankTurret()
{
	// ⚠️ LES DEUX LIGNES, PAS UNE.
	//
	// `AFGBuildable` coupe le tick dans SON constructeur — `bCanEverTick = false` ET
	// `bStartWithTickEnabled = false` — et le nôtre s'exécute après. Remettre `bCanEverTick` seul
	// autorise le tick sans jamais le DÉMARRER : la fonction n'est appelée aucune fois, en silence.
	// Aucune visée, aucun repositionnement, aucune manivelle, et rien dans les logs pour le dire.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false; // allumé seulement quand quelqu'un est aux commandes

	// ---- Le corps : socle fixe, tête qui tourne, canon qui bascule ----
	//
	// Trois composants et pas un mesh unique : ce sont EUX que la visée bouge, et c'est la structure
	// qu'un vrai mesh reprendra. Mesh provisoire ASSUMÉ tant que le contrôle n'est pas bon (#61).
	BaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaseMesh"));
	BaseMesh->SetMobility(EComponentMobility::Movable);
	RootComponent = BaseMesh;

	YawMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("YawMesh"));
	YawMesh->SetupAttachment(BaseMesh);
	YawMesh->SetRelativeLocation(FVector(0.f, 0.f, 120.f));

	BarrelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BarrelMesh"));
	BarrelMesh->SetupAttachment(YawMesh);
	BarrelMesh->SetRelativeLocation(FVector(60.f, 0.f, 0.f));

	// LE MAGASIN : sur le SOCLE, pas sur la tête — on recharge une tourelle par le côté, elle ne
	// promène pas sa caisse de munitions en pivotant. C'est aussi ce qui le rend visable de façon
	// stable, quelle que soit l'orientation du canon.
	AmmoBoxMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AmmoBoxMesh"));
	AmmoBoxMesh->SetupAttachment(BaseMesh);
	AmmoBoxMesh->SetRelativeLocation(FVector(0.f, 70.f, 20.f));
	AmmoBoxMesh->SetRelativeScale3D(FVector(0.5f));

	// LE POSTE DE TIR, accroché à la TÊTE et non au socle : c'est ce qui fait tourner le joueur
	// AUTOUR de la tourelle quand il vise. Une manivelle, on en fait le tour en la manœuvrant.
	OperatorAnchor = CreateDefaultSubobject<USceneComponent>(TEXT("OperatorAnchor"));
	OperatorAnchor->SetupAttachment(YawMesh);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> RotorMesh(
		TEXT("/Game/FactoryGame/Resource/Parts/Rotor/SM_Rotor_01.SM_Rotor_01"));
	if (RotorMesh.Succeeded())
	{
		BaseMesh->SetStaticMesh(RotorMesh.Object);
		YawMesh->SetStaticMesh(RotorMesh.Object);
		BarrelMesh->SetStaticMesh(RotorMesh.Object);
		AmmoBoxMesh->SetStaticMesh(RotorMesh.Object);
		BaseMesh->SetWorldScale3D(FVector(2.f));
	}

	// Seul le socle bloque : la tête et le canon traversent, sinon les tirs partiraient dans leur
	// propre tourelle.
	BaseMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	YawMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BarrelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// Le magasin doit être VISABLE pour qu'on puisse le distinguer du reste : sans collision de
	// requête, le trace du joueur le traverserait et on ne saurait jamais qu'il le regarde.
	AmmoBoxMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

	// Hologramme : obligatoire, sinon cliquer l'objet dans le menu de construction crashe le jeu.
	mHologramClass = AFGBuildableHologram::StaticClass();

	// Le magasin est l'inventaire de STOCKAGE du jeu (`mStorageInventory`, créé par la classe de
	// base) : deux emplacements suffisent pour des rebars, et c'est lui que la fenêtre affichera.
	mInventorySizeX = 2;
	mInventorySizeY = 1;

	// La fenêtre du coffre vanilla. Elle caste vers `AFGBuildableStorage` — d'où le choix de la
	// classe de base. On l'ouvre nous-mêmes (`AFGHUD::OpenInteractUI`, publique) parce que le champ
	// `mInteractWidgetSoftClass` du buildable est PRIVÉ et ne se règle que sur une coquille BP.
	static ConstructorHelpers::FClassFinder<UFGInteractWidget> StorageWidget(
		TEXT("/Game/FactoryGame/Buildable/-Shared/Widgets/Widget_Storage.Widget_Storage_C"));
	if (StorageWidget.Succeeded())
	{
		StorageWidgetClass = StorageWidget.Class;
	}

	// ---- Les entrées ----
	// On se branche sur les actions DU JOUEUR : il tirera et sortira avec ses propres touches,
	// remapping compris. ⚠️ ConstructorHelpers UNIQUEMENT ici : ailleurs, ça compile et ça plante.
	static ConstructorHelpers::FObjectFinder<UInputAction> PrimaryFire(
		TEXT("/Game/FactoryGame/Inputs/Player/Actions/IA_PrimaryFire.IA_PrimaryFire"));
	if (PrimaryFire.Succeeded())
	{
		FireAction = PrimaryFire.Object;
	}

	static ConstructorHelpers::FObjectFinder<UInputAction> Use(
		TEXT("/Game/FactoryGame/Inputs/Player/Actions/IA_Use.IA_Use"));
	if (Use.Succeeded())
	{
		LeaveAction = Use.Object;
	}

	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> Rebar(
		TEXT("/Game/FactoryGame/Resource/Parts/SpikedRebar/Desc_SpikedRebar.Desc_SpikedRebar_C"));
	if (Rebar.Succeeded())
	{
		RebarClass = Rebar.Class;
	}
}

void AHP_CrankTurret::BeginPlay()
{
	Super::BeginPlay();

	// L'offset est un réglage : on l'applique ici, pas au constructeur, pour qu'une valeur changée
	// sur la classe (ou plus tard sur la coquille BP) prenne effet sans recompiler.
	if (OperatorAnchor)
	{
		OperatorAnchor->SetRelativeLocation(OperatorOffset);
	}

	// Son et impact : `LoadObject`/`LoadClass` au BeginPlay, JAMAIS ConstructorHelpers hors
	// constructeur. Ces assets vivent dans le pak du jeu et pas dans le projet — on les résout donc
	// au runtime, et leur absence ne casse rien (tir muet, mais tir).
	FireSound = LoadObject<UAkAudioEvent>(nullptr,
		TEXT("/Game/WwiseAudio/Events/Equipment/RebarGun/Play_RebarGun_Fire.Play_RebarGun_Fire"));
	if (!FireSound)
	{
		// Repli sur un event dont on est SÛR qu'il existe : le katana s'en sert déjà.
		FireSound = LoadObject<UAkAudioEvent>(nullptr,
			TEXT("/Game/WwiseAudio/Events/Equipment/RebarGun/Play_RebarGun_StunFire.Play_RebarGun_StunFire"));
	}

	// Le type de dégâts du jeu porte les ÉTINCELLES, le décal et le son de choc. C'est ce qui rend
	// l'impact visible, exactement comme pour le fusil et le katana.
	// Le choc au point d'impact : l'atterrissage du projectile de spitter, déjà utilisé par l'onde
	// du katana, donc un event dont on sait qu'il existe.
	ImpactSound = LoadObject<UAkAudioEvent>(nullptr,
		TEXT("/Game/WwiseAudio/Events/Character/Enemy/Spitter/Play_E_Spitter_Projectile_Land.Play_E_Spitter_Projectile_Land"));

	ImpactDamageClass = LoadClass<UFGDamageType>(nullptr,
		TEXT("/Game/FactoryGame/-Shared/Blueprint/DamageTypes/BP_PointDamageType_Energy.BP_PointDamageType_Energy_C"));

	// On DIT ce qui a été résolu : ces assets vivent dans le pak du jeu, un chemin faux ne produit
	// aucune erreur — juste un tir muet qu'on passerait une soirée à chercher ailleurs.
	UE_LOG(LogHPCrankTurret, Log,
		TEXT("[HP] Tourelle a manivelle : tir=%s impact=%s degats=%s"),
		FireSound ? TEXT("OK") : TEXT("INTROUVABLE"),
		ImpactSound ? TEXT("OK") : TEXT("INTROUVABLE"),
		ImpactDamageClass ? TEXT("OK") : TEXT("INTROUVABLE"));

	// Un seul type accepté : c'est le magasin d'une arme, pas un coffre. Sans la restriction, on
	// pourrait y ranger du minerai et croire avoir rechargé.
	if (UFGInventoryComponent* Magazine = GetAmmoInventory())
	{
		if (RebarClass)
		{
			for (int32 Index = 0; Index < Magazine->GetSizeLinear(); ++Index)
			{
				Magazine->SetAllowedItemOnIndex(Index, RebarClass);
			}
		}
		else
		{
			UE_LOG(LogHPCrankTurret, Warning,
				TEXT("[HP] Tourelle a manivelle : Desc_SpikedRebar introuvable — le magasin accepte tout."));
		}
	}
}

void AHP_CrankTurret::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Démontée pendant qu'on tire : rendre la main AVANT de disparaître, sinon le joueur reste
	// immobilisé pour le reste de la partie sans rien pour le libérer.
	StopOperating();

	Super::EndPlay(EndPlayReason);
}

// ---------------------------------------------------------------------------
// Prendre et lâcher les commandes
// ---------------------------------------------------------------------------

void AHP_CrankTurret::UpdateUseState_Implementation(AFGCharacterPlayer* byCharacter, const FVector& atLocation,
	UPrimitiveComponent* componentHit, FUseState& out_useState)
{
	Super::UpdateUseState_Implementation(byCharacter, atLocation, componentHit, out_useState);
}

FText AHP_CrankTurret::GetLookAtDecription_Implementation(AFGCharacterPlayer* byCharacter, const FUseState& state) const
{
	// L'invite doit dire ce que CETTE pièce fait : c'est elle qui apprend au joueur que la tourelle
	// a deux zones, sans qu'on ait à l'écrire nulle part.
	if (state.UseComponent && state.UseComponent == AmmoBoxMesh)
	{
		return FText::FromString(FString::Printf(
			TEXT("Charger des rebars  (magasin : %d)"), GetAmmoCount()));
	}

	if (Operator.IsValid())
	{
		return Operator.Get() == byCharacter
			? FText::FromString(TEXT("Lacher les commandes"))
			: FText::FromString(TEXT("Occupee"));
	}

	return FText::FromString(FString::Printf(
		TEXT("Prendre les commandes  (%d rebars)"), GetAmmoCount()));
}

void AHP_CrankTurret::OnUse_Implementation(AFGCharacterPlayer* byCharacter, const FUseState& state)
{
	if (!byCharacter)
	{
		return;
	}

	// DEUX ZONES, COMME UN VÉHICULE DU JEU : le magasin se recharge, le reste se pilote — exactement
	// le coffre et le siège d'un camion. `FUseState::UseComponent` dit laquelle le joueur visait.
	if (state.UseComponent && state.UseComponent == AmmoBoxMesh)
	{
		// La vraie fenêtre d'inventaire du jeu : glisser-déposer, « tout prendre », tri. Seul un
		// contrôleur LOCAL peut créer un widget — sur un serveur dédié, il n'y a rien à ouvrir.
		APlayerController* PlayerController = Cast<APlayerController>(byCharacter->GetController());
		if (StorageWidgetClass && PlayerController && PlayerController->IsLocalPlayerController())
		{
			if (AFGHUD* Hud = Cast<AFGHUD>(PlayerController->GetHUD()))
			{
				Hud->OpenInteractUI(StorageWidgetClass, this);
				return;
			}
		}

		// Repli si la fenêtre manque : on transfère quand même, plutôt que de ne rien faire du tout
		// devant un joueur qui vient d'appuyer sur une touche.
		const int32 Loaded = LoadAmmoFrom(byCharacter);
		UE_LOG(LogHPCrankTurret, Warning,
			TEXT("[HP] Tourelle a manivelle : fenetre indisponible, %d rebar(s) transfere(s) directement."),
			Loaded);
		return;
	}

	// Occupée par quelqu'un d'autre : on ne prend pas sa place.
	if (Operator.IsValid() && Operator.Get() != byCharacter)
	{
		return;
	}

	StartOperating(byCharacter);
}

void AHP_CrankTurret::StartOperating(AFGCharacterPlayer* Character)
{
	if (!Character || Operator.Get() == Character)
	{
		return;
	}

	AFGPlayerController* PlayerController = Cast<AFGPlayerController>(Character->GetController());
	if (!PlayerController)
	{
		return;
	}

	Operator = Character;

	// 1. L'ancrage. Le joueur GARDE SON CORPS — on le coupe du déplacement et on le POSE au poste de
	//    tir à chaque frame (voir le Tick).
	//
	//    ⚠️ PAS d'`AttachToComponent` : un `ACharacter` ne suit pas une attache. Son
	//    `UCharacterMovementComponent` continue de ticker même en `MOVE_None` et réimpose la
	//    position qu'il a mémorisée — le joueur reste sur place pendant que l'ancre tourne, et on
	//    ne voit plus que la rotation. Poser la position nous-mêmes est déterministe et ne dépend
	//    d'aucune subtilité du mouvement de personnage.
	if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
	{
		Movement->DisableMovement();
		// La VÉLOCITÉ aussi : `DisableMovement` arrête de déplacer le personnage mais lui laisse sa
		// vitesse résiduelle, dont l'animation continue de se nourrir. Sans ça, le pionnier court
		// sur place au poste de tir.
		Movement->Velocity = FVector::ZeroVector;
		Movement->StopMovementImmediately();
	}
	Character->SetActorLocation(GetOperatorLocation(), /*bSweep=*/false);

	// RANGER L'ÉQUIPEMENT. C'est ce que fait le jeu quand on monte dans un véhicule — et sans ça, le
	// clic de tir de la tourelle déclenche AUSSI l'arme tenue en main : le pionnier balance des
	// coups de katana en manœuvrant sa manivelle.
	Character->UnEquipAllEquipment();

	// GELER L'ANIMATION, sur le mesh 3ᵉ PERSONNE — c'est celui qu'on voit ici.
	// ⚠️ `GetMesh()` est le mesh 1ʳᵉ personne (`GetMesh1P()` le renvoie tel quel) : le mettre en
	// pause ne change rien à ce que le joueur a sous les yeux. Le pionnier continuait donc de
	// s'animer alors que la pause était bien appliquée — au mauvais squelette.
	if (USkeletalMeshComponent* Mesh3P = Character->GetMesh3P())
	{
		Mesh3P->bPauseAnims = true;
	}
	if (USkeletalMeshComponent* Mesh1P = Character->GetMesh1P())
	{
		Mesh1P->bPauseAnims = true; // au cas où le joueur rebascule en 1ʳᵉ personne
	}

	// 2. La 3ᵉ personne, avec la caméra QUI MARCHE : la sienne. C'est ce que le détour par
	//    AFGVehicle promettait sans jamais y arriver.
	PreviousCameraMode = static_cast<uint8>(Character->GetCameraMode());
	Character->SetCameraMode(ECameraMode::ECM_ThirdPerson);

	// 3. Les entrées. Un acteur peut recevoir les entrées du joueur sans le posséder : c'est ce qui
	//    nous évite tout le système de pawn pilotable.
	EnableInput(PlayerController);
	if (UEnhancedInputComponent* Enhanced = Cast<UEnhancedInputComponent>(InputComponent))
	{
		if (FireAction)
		{
			Enhanced->BindAction(FireAction, ETriggerEvent::Started, this, &AHP_CrankTurret::OnFirePressed);
			Enhanced->BindAction(FireAction, ETriggerEvent::Completed, this, &AHP_CrankTurret::OnFireReleased);
			Enhanced->BindAction(FireAction, ETriggerEvent::Canceled, this, &AHP_CrankTurret::OnFireReleased);
		}
		if (LeaveAction)
		{
			Enhanced->BindAction(LeaveAction, ETriggerEvent::Started, this, &AHP_CrankTurret::OnLeavePressed);
		}
	}

	// Le tick ne tourne QUE pendant l'occupation : une tourelle posée et laissée là ne coûte rien,
	// et c'est aussi ce qui rend l'oubli du démarrage (voir le constructeur) invisible au repos.
	SetActorTickEnabled(true);

	UE_LOG(LogHPCrankTurret, Log, TEXT("[HP] Tourelle a manivelle : %s prend les commandes."),
		*Character->GetName());
}

void AHP_CrankTurret::StopOperating()
{
	AFGCharacterPlayer* Character = Operator.Get();
	Operator = nullptr;

	// On coupe le tir dans TOUS les cas, même si le joueur a disparu entre-temps : une tourelle
	// qui garde son régime sans personne dessus tirerait toute seule.
	bCranking = false;
	SpinFraction = 0.f;
	NextShotIn = 0.f;
	SetActorTickEnabled(false);

	if (!Character)
	{
		return;
	}

	if (AFGPlayerController* PlayerController = Cast<AFGPlayerController>(Character->GetController()))
	{
		DisableInput(PlayerController);
	}

	// Rendre l'animation AVANT le déplacement : un personnage qui remarche avec son arbre
	// d'animation en pause glisserait au sol comme un mannequin.
	if (USkeletalMeshComponent* Mesh3P = Character->GetMesh3P())
	{
		Mesh3P->bPauseAnims = false;
	}
	if (USkeletalMeshComponent* Mesh1P = Character->GetMesh1P())
	{
		Mesh1P->bPauseAnims = false;
	}

	// Rendre son arme. `ReEquipExistingEquipment` est la fonction que le jeu utilise en sortant
	// d'un véhicule : elle remet ce que le joueur avait, sans qu'on ait à le mémoriser.
	Character->ReEquipExistingEquipment();

	if (UCharacterMovementComponent* Movement = Character->GetCharacterMovement())
	{
		Movement->SetMovementMode(MOVE_Walking); // rendre le déplacement, sinon le joueur est figé à vie.
	}

	Character->SetCameraMode(static_cast<ECameraMode>(PreviousCameraMode));

	UE_LOG(LogHPCrankTurret, Log, TEXT("[HP] Tourelle a manivelle : %s lache les commandes."),
		*Character->GetName());
}

void AHP_CrankTurret::OnLeavePressed()
{
	StopOperating();
}

void AHP_CrankTurret::OnFirePressed()
{
	bCranking = true;

	// UN COUP PART TOUT DE SUITE. Sans cette remise à zéro, le compte à rebours du tir précédent
	// courait encore : au ralenti (1 coup/s), relâcher puis recliquer pouvait laisser une seconde
	// entière sans rien — le clic paraissait ignoré. La montée en régime reste la contrainte ;
	// le premier coup, lui, est dû.
	NextShotIn = 0.f;
}

void AHP_CrankTurret::OnFireReleased()
{
	bCranking = false;
}

// ---------------------------------------------------------------------------
// La boucle
// ---------------------------------------------------------------------------

void AHP_CrankTurret::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Filet : le tick est censé être éteint quand personne n'est aux commandes (voir StopOperating).
	AFGCharacterPlayer* Character = Operator.Get();
	if (!Character)
	{
		return;
	}

	// Le joueur est mort, s'est déconnecté, ou s'est éloigné (téléportation, véhicule…) : on rend
	// la main de force plutôt que de le laisser lié à une tourelle qu'il ne pilote plus.
	if (!IsValid(Character) || !Character->GetController())
	{
		StopOperating();
		return;
	}

	// LE JOUEUR TOURNE AVEC LA TOURELLE. `GetOperatorLocation()` lit l'ancre, qui est accrochée à la
	// TÊTE : dès que la visée pivote, le poste de tir décrit un arc autour du socle et le tireur
	// suit. C'est la différence entre « faire le tour d'une manivelle en la manœuvrant » et rester
	// planté derrière pendant que le canon balaie.
	//
	// L'ordre compte : on vise D'ABORD (la tête bouge), on repose le joueur ENSUITE, sinon il
	// accuserait une frame de retard sur sa propre tourelle.
	UpdateAim(DeltaTime);
	Character->SetActorLocation(GetOperatorLocation(), /*bSweep=*/false);

	UpdateCrank(DeltaTime);
}

void AHP_CrankTurret::UpdateAim(float DeltaTime)
{
	const AFGCharacterPlayer* Character = Operator.Get();
	const AController* CharacterController = Character ? Character->GetController() : nullptr;
	if (!CharacterController || !YawMesh || !BarrelMesh)
	{
		return;
	}

	// Où l'opérateur regarde, exprimé dans le repère de la tourelle : c'est ce qui garde la visée
	// juste même quand la tourelle est posée de travers sur une pente.
	const FRotator Desired = (CharacterController->GetControlRotation() - GetActorRotation()).GetNormalized();

	// La tête SUIT, elle ne saute pas. TraverseSpeed est ce qui empêche de tenir un mob qui court en
	// cercle autour de la tourelle — la contrainte de l'objet est là, pas dans les dégâts.
	CurrentYaw = FMath::FixedTurn(CurrentYaw, Desired.Yaw, TraverseSpeed * DeltaTime);
	const float TargetPitch = FMath::Clamp(Desired.Pitch, PitchMin, PitchMax);
	CurrentPitch = FMath::FixedTurn(CurrentPitch, TargetPitch, TraverseSpeed * DeltaTime);

	YawMesh->SetRelativeRotation(FRotator(0.f, CurrentYaw, 0.f));
	BarrelMesh->SetRelativeRotation(FRotator(CurrentPitch, 0.f, 0.f));
}

void AHP_CrankTurret::UpdateCrank(float DeltaTime)
{
	// LA MANIVELLE : le régime monte tant qu'on tient le tir, retombe sinon — et la descente est
	// plus RAPIDE que la montée. C'est ce rapport qui punit le tapotage et récompense de tenir le
	// tir sur toute une vague.
	const float SpinUp = FMath::Max(SpinUpSeconds, KINDA_SMALL_NUMBER);
	const float SpinDown = FMath::Max(SpinDownSeconds, KINDA_SMALL_NUMBER);

	const bool bCanFire = bCranking && GetAmmoCount() > 0;
	SpinFraction = bCanFire
		? FMath::Min(SpinFraction + DeltaTime / SpinUp, 1.f)
		: FMath::Max(SpinFraction - DeltaTime / SpinDown, 0.f);

	if (!bCanFire || !HasAuthority())
	{
		return;
	}

	const float Rate = FMath::Lerp(FMath::Max(FireRateMin, 0.1f), FMath::Max(FireRateMax, FireRateMin), SpinFraction);

	NextShotIn -= DeltaTime;
	if (NextShotIn > 0.f)
	{
		return;
	}

	FireOnce();
	NextShotIn = 1.f / Rate;
}

FVector AHP_CrankTurret::GetOperatorLocation() const
{
	// L'ancre EST la vérité : accrochée à la tête, elle porte déjà la rotation de la visée. Calculer
	// la position depuis l'acteur redonnerait un poste fixe, et le joueur cesserait de tourner.
	return OperatorAnchor ? OperatorAnchor->GetComponentLocation()
	                      : GetActorTransform().TransformPosition(OperatorOffset);
}

FVector AHP_CrankTurret::GetMuzzleLocation() const
{
	if (!BarrelMesh)
	{
		return GetActorLocation();
	}

	// Bout du canon : on avance depuis le pivot du canon, dans SA direction — pas celle du joueur.
	// Le tir part donc d'où la tourelle pointe VRAIMENT, canon en retard compris.
	return BarrelMesh->GetComponentLocation() + BarrelMesh->GetForwardVector() * 150.f;
}

void AHP_CrankTurret::DrawTracer(const FVector& From, const FVector& To) const
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// LE TRAIT DE TIR : sans lui, on ne sait pas d'où part la balle ni où elle va, et viser au jugé
	// est impossible. Il vaut aussi diagnostic — c'est ce trait qui dit si le canon pointe là où le
	// joueur croit.
	//
	// ⚠️ PAS `DrawDebugLine` : tout `DrawDebugHelpers.h` est derrière `#if ENABLE_DRAW_DEBUG`, faux
	// en Shipping — le tracé serait compilé en néant dans le jeu livré. Le line batcher, lui, est le
	// canal que DrawDebugLine utilise en interne et n'est pas conditionné.
	if (ULineBatchComponent* Batcher = World->GetLineBatcher(UWorld::ELineBatcherType::World))
	{
		Batcher->DrawLine(From, To, FLinearColor(1.f, 0.9f, 0.5f), SDPG_World, 2.f, 0.08f);
	}
}

void AHP_CrankTurret::PlayImpact(const FVector& Location) const
{
	UWorld* World = GetWorld();
	if (!World || !ImpactSound)
	{
		return;
	}

	// Un son 3D au point d'impact : c'est le retour le plus lisible dont on dispose sans asset de
	// particules. Les étincelles, elles, viennent du type de dégâts vanilla — donc seulement sur ce
	// qui encaisse vraiment, c'est-à-dire les créatures.
	UAkGameplayStatics::PostAkEventAtLocation(World, ImpactSound, Location, FRotator::ZeroRotator);
}

int32 AHP_CrankTurret::LoadAmmo(int32 Count)
{
	UFGInventoryComponent* Magazine = GetAmmoInventory();
	if (!Magazine || !RebarClass || Count <= 0)
	{
		return 0;
	}

	// `allowPartialAdd` : un magasin presque plein accepte ce qu'il peut au lieu de tout refuser —
	// on veut savoir combien est entré, pas se faire renvoyer un échec binaire.
	return Magazine->AddStack(FInventoryStack(Count, RebarClass), /*allowPartialAdd=*/true);
}

UFGInventoryComponent* AHP_CrankTurret::GetAmmoInventory() const
{
	// `GetStorageInventory()` n'est pas const côté jeu : on retire la constance de `this` plutôt que
	// de dupliquer un pointeur qui pourrait diverger de celui de la classe de base.
	return const_cast<AHP_CrankTurret*>(this)->GetStorageInventory();
}

int32 AHP_CrankTurret::LoadAmmoFrom(AFGCharacterPlayer* Character)
{
	UFGInventoryComponent* Magazine = GetAmmoInventory();
	if (!Character || !Magazine || !RebarClass)
	{
		return 0;
	}

	UFGInventoryComponent* PlayerInventory = Character->GetInventory();
	if (!PlayerInventory)
	{
		return 0;
	}

	// Ce que le joueur porte, borné par ce que le magasin peut encore prendre : on ne lui vide pas
	// les poches pour rien, et on ne prétend pas avoir chargé ce qui n'est pas entré.
	const int32 Owned = PlayerInventory->GetNumItems(RebarClass);
	if (Owned <= 0)
	{
		return 0;
	}

	const int32 Loaded = Magazine->AddStack(
		FInventoryStack(Owned, RebarClass), /*allowPartialAdd=*/true);
	if (Loaded > 0)
	{
		PlayerInventory->Remove(RebarClass, Loaded);
	}

	return Loaded;
}

int32 AHP_CrankTurret::GetAmmoCount() const
{
	const UFGInventoryComponent* Magazine = GetAmmoInventory();
	return (Magazine && RebarClass) ? Magazine->GetNumItems(RebarClass) : 0;
}

void AHP_CrankTurret::FireOnce()
{
	UWorld* World = GetWorld();
	UFGInventoryComponent* Magazine = GetAmmoInventory();
	if (!World || !Magazine || !RebarClass || !BarrelMesh)
	{
		return;
	}

	Magazine->Remove(RebarClass, 1);
	++Shots;

	// Le coup de feu se joue TOUJOURS, touché ou raté : c'est le retour qui dit au joueur que la
	// manivelle mord et que sa munition est partie.
	const FVector Muzzle = GetMuzzleLocation();
	if (FireSound)
	{
		UAkGameplayStatics::PostAkEventAtLocation(World, FireSound, Muzzle, GetActorRotation());
	}

	// HITSCAN et pas projectile : ici c'est le JOUEUR qui vise, la sanction doit être immédiate et
	// lisible. Un projectile à tête chercheuse viserait à sa place, un projectile balistique
	// demanderait de compenser la vitesse — deux façons de reprendre ce qu'on lui donne en le
	// collant à la manivelle.
	const FVector Start = Muzzle;
	const FVector End = Start + BarrelMesh->GetForwardVector() * CrankRangeCm;

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (const AFGCharacterPlayer* Character = Operator.Get())
	{
		Params.AddIgnoredActor(Character); // le tireur se tient dans l'axe.
	}

	FHitResult Hit;
	if (!World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		// Rien dans la portée : la balle se perd. On marque quand même la fin de course, sinon un
		// tir vers le ciel n'a aucun retour et le joueur croit que l'arme s'est enrayée.
		PlayImpact(End);
		DrawTracer(Start, End);
		return;
	}

	// L'IMPACT SE JOUE PARTOUT — décor compris. C'est lui qui dit au joueur OÙ sa balle est partie,
	// et sans lui viser au jugé est impossible : on ne corrige pas un tir qu'on ne voit pas tomber.
	PlayImpact(Hit.ImpactPoint);
	DrawTracer(Start, Hit.ImpactPoint);

	AFGCreature* Creature = Cast<AFGCreature>(Hit.GetActor());
	if (!Creature)
	{
		// Décor ou bâtiment : le rebar est perdu. On ne lui applique AUCUN dégât — un tir raté ne
		// doit pas démolir l'usine du joueur.
		return;
	}

	UFGHealthComponent* Health = Creature->GetHealthComponent();
	if (!Health || Health->IsDead())
	{
		return;
	}

	// Le type de dégâts VANILLA plutôt qu'un UDamageType nu : il porte les étincelles, le décal et
	// le son de choc du jeu. C'est ce qui montre l'impact, comme pour le fusil.
	const UDamageType* ImpactDamage = ImpactDamageClass
		? GetDefault<UDamageType>(ImpactDamageClass)
		: GetDefault<UDamageType>();
	Health->TakeDamage(Creature, Damage, ImpactDamage, nullptr, this);

	if (Health->IsDead())
	{
		++Kills;
	}
}
