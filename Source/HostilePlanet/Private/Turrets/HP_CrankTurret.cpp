#include "Turrets/HP_CrankTurret.h"

#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Creature/FGCreature.h"
#include "EnhancedInputComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "FGCharacterPlayer.h"
#include "FGHealthComponent.h"
#include "FGInventoryComponent.h"
#include "GameFramework/DamageType.h"
#include "GameFramework/SpringArmComponent.h"
#include "Hologram/FGVehicleHologram.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"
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
	PrimaryActorTick.bCanEverTick = true;

	// ---- LA RACINE APPARTIENT À AFGVehicle, ON NE LA REMPLACE PAS ----
	//
	// ⚠️ `AFGVehicle` crée DÉJÀ son mesh squelettique (`mMesh`, sous-objet « VehicleMesh ») et en
	// fait sa racine. Le recréer soi-même est fatal au cook : « Default subobject
	// SkeletalMeshComponent VehicleMesh already exists ».
	//
	// Mais lui voler la racine (`RootComponent = <notre mesh>`) est presque aussi grave, et
	// silencieux celui-là : `mMesh` se retrouve orphelin, donc à l'origine du monde — et comme
	// c'est LUI que le jeu interroge (`GetMesh()`) pour l'effet de construction et pour asseoir le
	// pilote, les matériaux de construction volent vers (0,0,0) et le pilote s'attache à côté de la
	// tourelle. Aucun log ne le signale.
	//
	// La règle : on ACCROCHE nos composants à `mMesh`, on ne le remplace jamais.
	USceneComponent* VehicleRoot = mMesh ? static_cast<USceneComponent*>(mMesh) : GetRootComponent();

	// ---- Le corps : socle fixe, tête qui tourne, canon qui bascule ----
	//
	// Trois composants et pas un mesh unique : ce sont EUX que la visée bouge, et c'est aussi la
	// structure qu'un vrai mesh reprendra (mêmes noms, mêmes pivots) — le mesh provisoire est
	// ASSUMÉ tant que le contrôle n'est pas bon (règle de #61).
	BaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaseMesh"));
	BaseMesh->SetMobility(EComponentMobility::Movable);
	if (VehicleRoot)
	{
		BaseMesh->SetupAttachment(VehicleRoot);
	}
	else
	{
		RootComponent = BaseMesh; // filet : un acteur sans racine ne se pose pas.
	}

	// La tourelle ne pivote PAS avec la souris : c'est sa TÊTE qui suit, à vitesse limitée. Sans
	// ces trois lignes, APawn oriente l'acteur entier sur le contrôleur (bUseControllerRotationYaw
	// vaut true par défaut) et le socle tournerait avec le joueur.
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	YawMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("YawMesh"));
	YawMesh->SetupAttachment(BaseMesh);
	YawMesh->SetRelativeLocation(FVector(0.f, 0.f, 120.f));

	BarrelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BarrelMesh"));
	BarrelMesh->SetupAttachment(YawMesh);
	BarrelMesh->SetRelativeLocation(FVector(60.f, 0.f, 0.f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> RotorMesh(
		TEXT("/Game/FactoryGame/Resource/Parts/Rotor/SM_Rotor_01.SM_Rotor_01"));
	if (RotorMesh.Succeeded())
	{
		BaseMesh->SetStaticMesh(RotorMesh.Object);
		YawMesh->SetStaticMesh(RotorMesh.Object);
		BarrelMesh->SetStaticMesh(RotorMesh.Object);
		BaseMesh->SetWorldScale3D(FVector(2.f));
	}

	// Seul le socle bloque : la tête et le canon traversent, sinon le joueur qui monte se coincerait
	// dans son propre canon et les tirs partiraient dans leur propre tourelle.
	BaseMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	YawMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BarrelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// ---- La caméra : 3ᵉ personne, c'est LA raison d'avoir fait un véhicule ----
	//
	// Accrochée à la RACINE et pas à la tête : le bras suit la rotation du contrôleur, alors que la
	// tête, elle, est en retard (TraverseSpeed). Sur la tête, la caméra hériterait de ce retard et
	// donnerait une visée molle — on veut voir tout de suite où l'on pointe, et voir le canon
	// rattraper.
	CameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraArm"));
	CameraArm->SetupAttachment(BaseMesh);
	CameraArm->TargetArmLength = 500.f;
	CameraArm->SocketOffset = FVector(0.f, 0.f, 150.f);
	CameraArm->bUsePawnControlRotation = true;  // la souris pilote le bras...
	CameraArm->bInheritYaw = true;
	CameraArm->bInheritPitch = true;
	CameraArm->bDoCollisionTest = true;         // ...et la caméra ne traverse pas le décor.

	// ⚠️ ATTACHER AU SOCKET DU BRAS, PAS AU BRAS. Sans `USpringArmComponent::SocketName`, la caméra
	// se colle à l'ORIGINE du bras au lieu de son bout : `TargetArmLength` n'a plus aucun effet, et
	// la vue pivote sur elle-même au centre de l'objet au lieu d'orbiter autour. Le bras a bien
	// l'air de fonctionner (il tourne), d'où le temps qu'on peut y perdre.
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CameraArm, USpringArmComponent::SocketName);
	Camera->bUsePawnControlRotation = false; // c'est le BRAS qui tourne, pas la caméra sur elle-même.

	// Le SIÈGE : un simple point dans l'espace, à la hauteur où le joueur doit être assis.
	//
	// Sans lui, `mShouldAttachDriver` attache le pilote à la RACINE, c'est-à-dire au niveau du sol —
	// d'où le joueur enterré jusqu'à la taille. Les véhicules du jeu utilisent un socket de leur
	// mesh squelettique (`mDriverSeatSocket`) ; le nôtre est vide tant qu'on n'a pas modélisé, donc
	// on porte le point nous-mêmes et on surcharge `AttachDriver`.
	SeatComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Seat"));
	SeatComponent->SetupAttachment(BaseMesh);
	SeatComponent->SetRelativeLocation(FVector(-60.f, 0.f, 140.f)); // derrière la tourelle, en hauteur

	// ---- Le magasin ----
	AmmoInventory = CreateDefaultSubobject<UFGInventoryComponent>(TEXT("AmmoInventory"));

	// ⚠️ SANS CETTE LIGNE, CLIQUER L'OBJET DANS LE MENU DE CONSTRUCTION CRASHE LE JEU.
	// `UFGVehicleDescriptor` va chercher l'hologramme dans le CDO du véhicule (`mHologramClass`,
	// déclaré sur AFGVehicle) : nul = déréférencement d'une UClass nulle côté UMG, access violation
	// à l'offset 0x38, sans le moindre log. Même piège que `mHologramClass` sur les buildables —
	// il se rejoue à l'identique sur les véhicules.
	mHologramClass = AFGVehicleHologram::StaticClass();

	// ---- Le pilote ----
	// Attaché ET visible : on veut voir le joueur assis, c'est tout l'intérêt de la 3ᵉ personne.
	mShouldAttachDriver = true;
	mIsDriverVisible = true;
	mDriverExitOffset = FVector(0.f, 200.f, 100.f); // on ressort SUR LE CÔTÉ, pas dans le canon.

	// Contexte d'entrées : celui des véhicules du jeu. Il apporte `IA_Vehicles_Leave` — la sortie
	// est donc câblée sans qu'on écrive une ligne, ni qu'on produise le moindre asset.
	static ConstructorHelpers::FObjectFinder<UInputMappingContext> VehicleContext(
		TEXT("/Game/FactoryGame/Inputs/Vehicles/Context/MC_Vehicles.MC_Vehicles"));
	if (VehicleContext.Succeeded())
	{
		mMappingContext = VehicleContext.Object;
	}

	// ---- Munition et projectile ----
	// ⚠️ ConstructorHelpers UNIQUEMENT ici : ailleurs ça compile et ça plante au chargement.
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> Rebar(
		TEXT("/Game/FactoryGame/Resource/Parts/SpikedRebar/Desc_SpikedRebar.Desc_SpikedRebar_C"));
	if (Rebar.Succeeded())
	{
		RebarClass = Rebar.Class;
	}

	// L'action de tir du JOUEUR : il tirera avec la touche avec laquelle il tire déjà, remapping
	// compris. Résolue ICI et pas dans AddInputBindings : un ConstructorHelpers hors constructeur
	// compile et plante au chargement (piège déjà payé par ce mod).
	static ConstructorHelpers::FObjectFinder<UInputAction> PrimaryFire(
		TEXT("/Game/FactoryGame/Inputs/Player/Actions/IA_PrimaryFire.IA_PrimaryFire"));
	if (PrimaryFire.Succeeded())
	{
		FireAction = PrimaryFire.Object;
	}

	// ⚠️ LA ROTATION CAMÉRA N'EST PAS ACQUISE. Le regard est branché par le PERSONNAGE du joueur ;
	// dès qu'on possède un autre pawn, ce branchement disparaît et la souris ne fait plus rien.
	// Un véhicule doit donc relier `IA_LookAxis` lui-même — sinon on monte dessus et on est aveugle.
	static ConstructorHelpers::FObjectFinder<UInputAction> LookAxis(
		TEXT("/Game/FactoryGame/Inputs/Player/Movement/IA_LookAxis.IA_LookAxis"));
	if (LookAxis.Succeeded())
	{
		LookAction = LookAxis.Object;
	}

	SetReplicates(true);
}

void AHP_CrankTurret::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AHP_CrankTurret, AmmoInventory);
}

void AHP_CrankTurret::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// ⚠️ ICI, ET SURTOUT PAS DANS LE CONSTRUCTEUR.
	//
	// `mSpringArmComponent` et `mCameraComponent` sont des `TSoftObjectPtr` : ils retiennent un
	// CHEMIN, pas un pointeur. Assignés au constructeur, ce chemin désigne les composants du CDO —
	// l'objet modèle, qui n'est dans aucun monde — et pas ceux de la tourelle posée. Le jeu résout
	// alors une caméra qui n'est pas la nôtre, et la vue retombe à l'origine de l'acteur.
	//
	// Sur l'INSTANCE, le chemin désigne les vrais composants. C'est ce que `CalcCamera` lira.
	mSpringArmComponent = CameraArm;
	mCameraComponent = Camera;
}

void AHP_CrankTurret::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	// ON DÉCIDE NOUS-MÊMES DE LA VUE.
	//
	// `AFGDriveablePawn::CalcCamera` est surchargée par le jeu et ne trouve pas notre caméra : elle
	// retombe sur le point de vue par défaut du pawn, c'est-à-dire l'ORIGINE DE L'ACTEUR — donc dans
	// le sol, sans recul ni orbite. Trois tentatives pour entrer dans son système (déclarer les
	// composants, le socket du bras, l'assignation sur l'instance) n'y ont rien changé, et son
	// implémentation n'est pas lisible depuis les headers.
	//
	// Cette fonction EST le point de décision de la caméra : la surcharger est déterministe, se lit
	// en trois lignes, et ne dépend d'aucune supposition sur le code du jeu. Si un jour on veut la
	// bascule 1ʳᵉ/3ᵉ personne des véhicules (`IA_Vehicles_ToggleCamera`), c'est ici qu'elle vivra.
	if (Camera)
	{
		Camera->GetCameraView(DeltaTime, OutResult);
		return;
	}

	Super::CalcCamera(DeltaTime, OutResult);
}

void AHP_CrankTurret::AttachDriver(AFGCharacterPlayer* Driver)
{
	Super::AttachDriver(Driver);

	// Le jeu vient d'attacher le pilote à la racine (aucun `mDriverSeatSocket` : notre mesh
	// squelettique est vide). On le repose sur le siège — sinon il est assis au niveau du sol,
	// enterré jusqu'à la taille.
	if (Driver && SeatComponent)
	{
		Driver->AttachToComponent(SeatComponent, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	}
}

void AHP_CrankTurret::BeginPlay()
{
	Super::BeginPlay();

	if (AmmoInventory)
	{
		AmmoInventory->Resize(FMath::Max(1, AmmoSlots));
		if (RebarClass)
		{
			// Un seul type accepté : le magasin d'une arme, pas un coffre. Sans la restriction on
			// pourrait y ranger du minerai, et le joueur croirait avoir rechargé.
			for (int32 Index = 0; Index < AmmoInventory->GetSizeLinear(); ++Index)
			{
				AmmoInventory->SetAllowedItemOnIndex(Index, RebarClass);
			}
		}
		else
		{
			UE_LOG(LogHPCrankTurret, Warning,
				TEXT("[HP] Tourelle a manivelle : Desc_SpikedRebar introuvable — le magasin accepte n'importe quoi."));
		}
	}
}

void AHP_CrankTurret::OnDrivingStatusChanged()
{
	Super::OnDrivingStatusChanged();

	// Descendre coupe TOUT : sans ça une tourelle abandonnée en plein régime continuerait de
	// tirer toute seule — exactement l'automatisme que cet objet ne doit pas offrir.
	if (!IsDriving())
	{
		bCranking = false;
		SpinFraction = 0.f;
		NextShotIn = 0.f;
	}
}

// ⚠️ Le paramètre ne s'appelle PAS `InputComponent` : ce nom masque `AActor::InputComponent`, ce
// que MSVC refuse en Shipping (C4458, warnings-as-errors) alors que clang laisse passer. Même
// piège que la locale `Owner` du ciblage — il ne se voit qu'au ship.
void AHP_CrankTurret::AddInputBindings(UInputComponent* PawnInput)
{
	Super::AddInputBindings(PawnInput);

	UEnhancedInputComponent* Enhanced = Cast<UEnhancedInputComponent>(PawnInput);
	if (!Enhanced)
	{
		return;
	}

	if (!FireAction)
	{
		UE_LOG(LogHPCrankTurret, Warning,
			TEXT("[HP] Tourelle a manivelle : IA_PrimaryFire introuvable au constructeur, aucun tir possible."));
		return;
	}

	Enhanced->BindAction(FireAction, ETriggerEvent::Started, this, &AHP_CrankTurret::OnFirePressed);
	Enhanced->BindAction(FireAction, ETriggerEvent::Completed, this, &AHP_CrankTurret::OnFireReleased);
	Enhanced->BindAction(FireAction, ETriggerEvent::Canceled, this, &AHP_CrankTurret::OnFireReleased);

	if (LookAction)
	{
		Enhanced->BindAction(LookAction, ETriggerEvent::Triggered, this, &AHP_CrankTurret::OnLook);
	}
}

void AHP_CrankTurret::OnLook(const FInputActionValue& Value)
{
	// On alimente la rotation du CONTRÔLEUR : c'est elle que suit le bras de caméra
	// (`bUsePawnControlRotation`) et c'est elle que lit la visée. Le Y est inversé ici parce que le
	// jeu applique déjà ses propres modificateurs à l'action ; si l'axe vertical part à l'envers en
	// jeu, c'est CE signe qu'il faut retourner, rien d'autre.
	const FVector2D Look = Value.Get<FVector2D>();
	AddControllerYawInput(Look.X);
	AddControllerPitchInput(-Look.Y);
}

void AHP_CrankTurret::OnFirePressed()
{
	bCranking = true;
}

void AHP_CrankTurret::OnFireReleased()
{
	bCranking = false;
}

void AHP_CrankTurret::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Aucun pilote = aucun coût. Une tourelle posée et laissée là ne tick pour rien.
	if (!IsDriving())
	{
		return;
	}

	UpdateAim(DeltaTime);
	UpdateCrank(DeltaTime);
}

void AHP_CrankTurret::UpdateAim(float DeltaTime)
{
	const AFGCharacterPlayer* Driver = GetDriver();
	if (!Driver || !YawMesh || !BarrelMesh)
	{
		return;
	}

	const AController* DriverController = Driver->GetController();
	if (!DriverController)
	{
		return;
	}

	// Où le pilote regarde, exprimé dans le repère de la tourelle : c'est ce qui rend la visée
	// juste même quand la tourelle est posée de travers sur une pente.
	const FRotator Desired = (DriverController->GetControlRotation() - GetActorRotation()).GetNormalized();

	// La tête SUIT, elle ne saute pas. TraverseSpeed est ce qui empêche de tenir un mob qui court
	// en cercle autour de la tourelle — la contrainte de l'objet est là, pas dans les dégâts.
	CurrentYaw = FMath::FixedTurn(CurrentYaw, Desired.Yaw, TraverseSpeed * DeltaTime);
	const float TargetPitch = FMath::Clamp(Desired.Pitch, PitchMin, PitchMax);
	CurrentPitch = FMath::FixedTurn(CurrentPitch, TargetPitch, TraverseSpeed * DeltaTime);

	YawMesh->SetRelativeRotation(FRotator(0.f, CurrentYaw, 0.f));
	BarrelMesh->SetRelativeRotation(FRotator(CurrentPitch, 0.f, 0.f));
}

void AHP_CrankTurret::UpdateCrank(float DeltaTime)
{
	// LA MANIVELLE (décision du proprio) : le régime monte tant qu'on tient le tir, retombe sinon —
	// et la descente est plus RAPIDE que la montée. C'est ce rapport qui punit le tapotage et
	// récompense de tenir le tir sur toute une vague.
	const float SpinUp = FMath::Max(SpinUpSeconds, KINDA_SMALL_NUMBER);
	const float SpinDown = FMath::Max(SpinDownSeconds, KINDA_SMALL_NUMBER);

	const bool bCanFire = bCranking && GetAmmoCount() > 0;
	SpinFraction = bCanFire
		? FMath::Min(SpinFraction + DeltaTime / SpinUp, 1.f)
		: FMath::Max(SpinFraction - DeltaTime / SpinDown, 0.f);

	if (!bCanFire)
	{
		return;
	}

	// Seul le serveur décide des tirs et des dégâts, comme partout ailleurs dans le mod.
	if (!HasAuthority())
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

int32 AHP_CrankTurret::GetAmmoCount() const
{
	if (!AmmoInventory || !RebarClass)
	{
		return 0;
	}

	return AmmoInventory->GetNumItems(RebarClass);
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
	// lisible. Un projectile à tête chercheuse (celui de la tourelle auto) viserait à sa place, et
	// un projectile balistique demanderait de compenser la vitesse — deux façons de retirer au
	// joueur ce qu'on lui donne en le collant à la manivelle.
	const FVector Start = GetMuzzleLocation();
	const FVector End = Start + BarrelMesh->GetForwardVector() * CrankRangeCm;

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (const AFGCharacterPlayer* Driver = GetDriver())
	{
		Params.AddIgnoredActor(Driver); // le pilote est assis DANS la ligne de tir.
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
