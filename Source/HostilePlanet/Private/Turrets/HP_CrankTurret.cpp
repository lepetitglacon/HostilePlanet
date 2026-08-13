#include "Turrets/HP_CrankTurret.h"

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

	AmmoInventory = CreateDefaultSubobject<UFGInventoryComponent>(TEXT("AmmoInventory"));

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

	if (AmmoInventory)
	{
		AmmoInventory->Resize(FMath::Max(1, AmmoSlots));
		if (RebarClass)
		{
			// Un seul type accepté : c'est le magasin d'une arme, pas un coffre. Sans la
			// restriction, on pourrait y ranger du minerai et croire avoir rechargé.
			for (int32 Index = 0; Index < AmmoInventory->GetSizeLinear(); ++Index)
			{
				AmmoInventory->SetAllowedItemOnIndex(Index, RebarClass);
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
		const int32 Loaded = LoadAmmoFrom(byCharacter);
		UE_LOG(LogHPCrankTurret, Log, TEXT("[HP] Tourelle a manivelle : %d rebar(s) charge(s), magasin %d."),
			Loaded, GetAmmoCount());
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
	}
	Character->SetActorLocation(GetOperatorLocation(), /*bSweep=*/false);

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

int32 AHP_CrankTurret::LoadAmmo(int32 Count)
{
	if (!AmmoInventory || !RebarClass || Count <= 0)
	{
		return 0;
	}

	// `allowPartialAdd` : un magasin presque plein accepte ce qu'il peut au lieu de tout refuser —
	// on veut savoir combien est entré, pas se faire renvoyer un échec binaire.
	return AmmoInventory->AddStack(FInventoryStack(Count, RebarClass), /*allowPartialAdd=*/true);
}

int32 AHP_CrankTurret::LoadAmmoFrom(AFGCharacterPlayer* Character)
{
	if (!Character || !AmmoInventory || !RebarClass)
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

	const int32 Loaded = AmmoInventory->AddStack(
		FInventoryStack(Owned, RebarClass), /*allowPartialAdd=*/true);
	if (Loaded > 0)
	{
		PlayerInventory->Remove(RebarClass, Loaded);
	}

	return Loaded;
}

int32 AHP_CrankTurret::GetAmmoCount() const
{
	return (AmmoInventory && RebarClass) ? AmmoInventory->GetNumItems(RebarClass) : 0;
}

void AHP_CrankTurret::FireOnce()
{
	UWorld* World = GetWorld();
	if (!World || !AmmoInventory || !RebarClass || !BarrelMesh)
	{
		return;
	}

	AmmoInventory->Remove(RebarClass, 1);
	++Shots;

	// HITSCAN et pas projectile : ici c'est le JOUEUR qui vise, la sanction doit être immédiate et
	// lisible. Un projectile à tête chercheuse viserait à sa place, un projectile balistique
	// demanderait de compenser la vitesse — deux façons de reprendre ce qu'on lui donne en le
	// collant à la manivelle.
	const FVector Start = GetMuzzleLocation();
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
		return;
	}

	AFGCreature* Creature = Cast<AFGCreature>(Hit.GetActor());
	if (!Creature)
	{
		return; // décor touché : le rebar est perdu, et c'est très bien ainsi.
	}

	UFGHealthComponent* Health = Creature->GetHealthComponent();
	if (!Health || Health->IsDead())
	{
		return;
	}

	Health->TakeDamage(Creature, Damage, GetDefault<UDamageType>(), nullptr, this);

	if (Health->IsDead())
	{
		++Kills;
	}
}
