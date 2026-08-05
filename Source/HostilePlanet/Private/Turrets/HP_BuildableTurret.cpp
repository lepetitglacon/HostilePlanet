#include "Turrets/HP_BuildableTurret.h"

#include "Turrets/HP_TurretComponent.h"
#include "Turrets/HP_TurretFireRecipe.h"
#include "Turrets/HP_CasingDescriptor.h"
#include "Turrets/HP_TurretLegs.h"
#include "FGInventoryComponent.h"
#include "FGFactoryConnectionComponent.h"
#include "FGPowerConnectionComponent.h"
#include "Hologram/FGFactoryHologram.h"
#include "FGClearanceData.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Resources/FGItemDescriptor.h"
#include "UObject/ConstructorHelpers.h"
#include "TimerManager.h"
#include "Engine/World.h"

// Tags que la coquille BP_Turret doit poser sur ses composants mesh. Contrat BP <-> C++.
const FName AHP_BuildableTurret::TagYaw(TEXT("hp.yaw"));
const FName AHP_BuildableTurret::TagPitch(TEXT("hp.pitch"));
const FName AHP_BuildableTurret::TagBase(TEXT("hp.base"));
const FName AHP_BuildableTurret::TagFeed(TEXT("hp.feed"));

// Sockets du mesh de base : ils viennent des empties SOCKET_Input0 / SOCKET_Output0 / SOCKET_Power
// de docs/blender_satisfactory_turret.py. C'est le MODÈLE qui décide où sont les branchements.
const FName AHP_BuildableTurret::SocketInput0(TEXT("Input0"));
const FName AHP_BuildableTurret::SocketOutput0(TEXT("Output0"));
const FName AHP_BuildableTurret::SocketPower(TEXT("Power"));

namespace
{
	/** Premier composant de scène portant `Tag` (y compris ceux ajoutés dans le Blueprint enfant). */
	USceneComponent* FindTaggedSceneComponent(const AActor* Actor, const FName Tag)
	{
		if (!Actor)
		{
			return nullptr;
		}
		TInlineComponentArray<USceneComponent*> Components;
		Actor->GetComponents(Components);
		for (USceneComponent* Comp : Components)
		{
			if (Comp && Comp->ComponentHasTag(Tag))
			{
				return Comp;
			}
		}
		return nullptr;
	}
}

AHP_BuildableTurret::AHP_BuildableTurret()
{
	// Racine + logique SEULEMENT. Aucun mesh ici : un bâtiment se rend via l'Abstract Instance, pas
	// via un UStaticMeshComponent C++ (invisible en jeu). Les meshes vivent dans la coquille BP_Turret.
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	// Hologramme d'usine (et non l'hologramme générique) : c'est celui des machines du jeu. Il pose le
	// bâtiment à plat sur le sol/les fondations et gère l'orientation comme un Constructor, au lieu de
	// laisser la tourelle se coller à la normale de n'importe quelle pente.
	mHologramClass = AFGFactoryHologram::StaticClass();

	// CLEARANCE — la boîte que l'hologramme affiche et qui empêche de construire dans un autre bâtiment.
	// Sans elle, la tourelle s'encastre dans tout. Valeurs en CENTIMÈTRES, calées sur la géométrie
	// Blender : empreinte 8 x 9.5 m, + les colliers de tapis qui débordent de 15 cm à l'arrière (-X)
	// et la prise électrique de 25 cm sur le flanc (+Y) ; hauteur = sommet de la base (3.00 m) + tête
	// (~2.2 m). NI le canon NI l'antenne n'y sont inclus : ils balaient l'espace et bloqueraient la
	// construction de tout ce qui passe devant ou au-dessus.
	{
		FFGClearanceData Clearance;
		Clearance.Type = EClearanceType::CT_Default;
		Clearance.ClearanceBox = FBox(FVector(-430.f, -490.f, 0.f), FVector(400.f, 490.f, 520.f));
		mClearanceData.Add(Clearance);
	}

	mDisplayName = FText::FromString(TEXT("Tourelle de defense"));
	mDescription = FText::FromString(
		TEXT("Machine de defense : consomme des munitions, tire sur les creatures et ejecte des douilles."));

	// UI d'interaction = le widget natif du constructor (look, slots I/O, barre de progression gratuits).
	// mIsUseable / mInteractWidgetSoftClass sont PRIVÉS côté jeu (pas de setter) → se posent sur la
	// coquille BP_Turret (Class Defaults) : Is Useable = coché, Interact Widget Class = Widget_Manufacturing.
	// C'est aussi ce que fait la doc SML (SimpleInteraction.md).

	// Connecteurs de tapis. Le manufacturer les câble tout seul à ses inventaires d'entrée/sortie
	// (AssignInputAccessIndices / AssignOutputAccessIndices lors du SetRecipe) : on NE fait PAS de
	// SetInventory à la main ici. POSITIONS : posées au BeginPlay d'après les sockets du mesh de base
	// (Blender fait foi, cf. PlaceConnectorsFromBaseSockets) ; les valeurs ci-dessous ne servent que
	// de repli si le mesh n'a pas (encore) ses sockets.
	Input0 = CreateDefaultSubobject<UFGFactoryConnectionComponent>(TEXT("Input0"));
	Input0->SetupAttachment(Root);
	Input0->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));
	Input0->SetDirection(EFactoryConnectionDirection::FCD_INPUT);
	Input0->SetConnectorClearance(100.f);

	Output0 = CreateDefaultSubobject<UFGFactoryConnectionComponent>(TEXT("Output0"));
	Output0->SetupAttachment(Root);
	Output0->SetDirection(EFactoryConnectionDirection::FCD_OUTPUT);
	Output0->SetConnectorClearance(100.f);

	PowerConnection = CreateDefaultSubobject<UFGPowerConnectionComponent>(TEXT("PowerConnection"));
	PowerConnection->SetupAttachment(Root);

	// Pieds : adaptation au terrain irrégulier, comme les autres bâtiments. Les sockets foot_01..04
	// viennent du mesh de base (Blender fait foi, comme pour Input0/Output0/Power) ; mLegSocketNames
	// est réglé une fois pour toutes dans le constructeur de UHP_TurretLegs (mLegSocketNames protected).
	Legs = CreateDefaultSubobject<UHP_TurretLegs>(TEXT("Legs"));
	Legs->SetupAttachment(Root);

	// La tourelle EXIGE du courant : RunsOnPower() devient vrai, HasPower() gate la production.
	OverridePowerConsumption(true);

	// Sécurité : sans vitesse de fabrication, aucun cycle ne tourne.
	mManufacturingSpeed = 1.f;

	// Munition consommée : la cartouche standard du jeu. Résolue ICI (ConstructorHelpers interdit ailleurs).
	static ConstructorHelpers::FClassFinder<UFGItemDescriptor> Cartridge(
		TEXT("/Game/FactoryGame/Resource/Parts/CartridgeStandard/Desc_CartridgeStandard.Desc_CartridgeStandard_C"));
	if (Cartridge.Succeeded())
	{
		AmmoItemClass = Cartridge.Class;
	}

	// Recette interne « munition -> douille » (classe C++, pas d'asset à trouver). Imposée via SetRecipe
	// au BeginPlay (la consommation d'entrée marche déjà ainsi ; c'est la TAILLE du slot de sortie qui
	// manque, forcée à part par SizeSlot0).
	FireRecipeClass = UHP_TurretFireRecipe::StaticClass();

	// Le composant de tir/visée, en mode « pilotage externe » : il ne tire plus sur son propre timer,
	// c'est le cycle de production qui déclenche chaque tir (Factory_ConsumeIngredients).
	Turret = CreateDefaultSubobject<UHP_TurretComponent>(TEXT("TurretLogic"));
	Turret->bExternalFireControl = true;
}

float AHP_BuildableTurret::GetProductionCycleTime() const
{
	// Le rechargement (barre de progression) suit FireInterval : une seule source de vérité, et
	// /turret set rate reste effectif en jeu.
	if (Turret)
	{
		return FMath::Max(Turret->FireInterval, 0.05f);
	}
	return Super::GetProductionCycleTime();
}

int32 AHP_BuildableTurret::GetAmmoCount() const
{
	const UFGInventoryComponent* In = GetInputInventory();
	return (In && AmmoItemClass) ? In->GetNumItems(AmmoItemClass) : 0;
}

int32 AHP_BuildableTurret::GetCasingCount() const
{
	const UFGInventoryComponent* Out = GetOutputInventory();
	return Out ? Out->GetNumItems(UHP_CasingDescriptor::StaticClass()) : 0;
}

void AHP_BuildableTurret::BeginPlay()
{
	Super::BeginPlay();

	// Retrouve la tête (yaw) et le canon (pitch) posés dans la coquille BP par leur tag, et confie-les
	// au composant : c'est lui qui les oriente vers la cible chaque frame. (Visée = rendu local, sur
	// serveur ET clients.)
	if (Turret)
	{
		USceneComponent* YawComp = FindTaggedSceneComponent(this, TagYaw);
		USceneComponent* PitchComp = FindTaggedSceneComponent(this, TagPitch);
		Turret->SetAimingParts(YawComp, PitchComp);

		// Chargeur de munitions (tag hp.feed, enfant de YawMesh) : translate en boucle tant que la
		// tourelle produit, cf. UHP_TurretComponent::SetFeedPart / GetOwnerProductionProgress.
		USceneComponent* FeedComp = FindTaggedSceneComponent(this, TagFeed);
		Turret->SetFeedPart(FeedComp);
	}

	PlaceConnectorsFromBaseSockets();

	// La production/visée/tir ne tournent que côté serveur (comme le siège). Le client se contente
	// d'afficher l'UI native (répliquée).
	if (!HasAuthority())
	{
		return;
	}

	// Impose la recette interne (serveur ; le client la reçoit par réplication) : configure les slots
	// d'entrée/sortie et fait exister la barre de progression.
	if (FireRecipeClass)
	{
		SetRecipe(FireRecipeClass);
	}

	// La config de recette du manufacturer ne dimensionne pas nos slots (log « slotSize -1 » -> douille
	// jamais ajoutée). Le FILTRE seul (SetAllowedItemOnIndex) ne suffit pas : le jeu cherche une TAILLE
	// via « arbitrary / item en slot / itemDescriptor passé ». On pose donc explicitement une taille
	// arbitraire (= stack size de l'item) sur le slot 0 de chaque inventaire.
	// ⚠️ On ne touche QU'À LA SORTIE. Toucher l'inventaire d'ENTRÉE (Resize / SetAllowedItemOnIndex)
	// casse la détection d'ingrédients du manufacturer -> la tourelle ne produit plus donc ne tire plus
	// (régression vécue). L'entrée est déjà correctement configurée par SetRecipe.
	// Le log « Can't find a slot size! No arbitrary, no item in the slot and no itemDescriptor passed »
	// dit exactement le problème : le slot ne sait pas QUEL item il contient, donc il ne peut pas
	// calculer sa capacité. On lui pose le FILTRE d'item : il en dérive alors la taille depuis le
	// descripteur (mStackSize = SS_BIG = 500).
	//
	// ⚠️ On NE force PLUS de taille arbitraire : un écart entre la capacité forcée et le stack size du
	// descripteur faisait calculer au jeu un « stackSize - nbItems » négatif au dismantle
	// -> « Trying to resize TArray to an invalid size of -47 » (crash).
	// ⚠️ Et on ne touche QU'À LA SORTIE : configurer l'entrée casse la détection d'ingrédients du
	// manufacturer -> la tourelle ne tire plus.
	if (UFGInventoryComponent* Out = GetOutputInventory())
	{
		if (Out->GetSizeLinear() >= 1)
		{
			Out->SetAllowedItemOnIndex(0, UHP_CasingDescriptor::StaticClass());
		}
	}

	// Gate : au repos, en pause (pas de cible -> pas de gaspillage). Le timer game-thread applique la
	// pause effective ET exécute les tirs en attente. bLastEffectivePaused = false force le 1er push.
	bManuallyStopped = false;
	bLastEffectivePaused = false;
	ApplyGate();
	GetWorldTimerManager().SetTimer(TurretTimerHandle, this, &AHP_BuildableTurret::ServerTurretTick, 0.1f, true);
}

void AHP_BuildableTurret::PlaceConnectorsFromBaseSockets()
{
	// LE MODÈLE DÉCIDE. Les empties SOCKET_Input0 / SOCKET_Output0 / SOCKET_Power du .blend deviennent
	// des sockets du static mesh à l'import FBX ; on y colle simplement les connecteurs. Déplacer une
	// entrée = bouger l'empty dans Blender et réimporter — ni C++ ni réglage dans le Blueprint.
	// Le +X du socket est la direction SORTANTE : on reprend donc aussi sa ROTATION, c'est elle qui
	// dit au tapis de quel côté il part.
	UStaticMeshComponent* BaseMesh = Cast<UStaticMeshComponent>(FindTaggedSceneComponent(this, TagBase));

	auto PlaceFromSocket = [this, BaseMesh](USceneComponent* Connector, const FName SocketName) -> bool
	{
		if (!Connector || !BaseMesh || !BaseMesh->DoesSocketExist(SocketName))
		{
			return false;
		}
		// Socket -> monde -> repère de l'acteur : passe par le monde pour rester juste même si le
		// mesh de base est décalé ou tourné dans la coquille BP.
		const FTransform Relative =
			BaseMesh->GetSocketTransform(SocketName, RTS_World).GetRelativeTransform(GetActorTransform());
		Connector->SetRelativeLocationAndRotation(Relative.GetLocation(), Relative.GetRotation());
		return true;
	};

	const bool bInputPlaced = PlaceFromSocket(Input0, SocketInput0);
	const bool bOutputPlaced = PlaceFromSocket(Output0, SocketOutput0);
	const bool bPowerPlaced = PlaceFromSocket(PowerConnection, SocketPower);

	if (bInputPlaced && bOutputPlaced && bPowerPlaced)
	{
		return;
	}

	// REPLI (mesh sans sockets, ou tag hp.base absent du BP) : l'ancien placement sur les faces du
	// volume englobant — entrée = -X, sortie = +X, élec = +Y. Moins juste, mais jamais de connecteur
	// perdu au centre du bâtiment.
	FVector WorldOrigin, WorldExtent;
	GetActorBounds(/*bOnlyCollidingComponents=*/false, WorldOrigin, WorldExtent);
	const FVector LocalCenter = GetActorTransform().InverseTransformPosition(WorldOrigin);
	if (!bInputPlaced && Input0)
	{
		Input0->SetRelativeLocation(FVector(LocalCenter.X - WorldExtent.X, LocalCenter.Y, LocalCenter.Z));
	}
	if (!bOutputPlaced && Output0)
	{
		Output0->SetRelativeLocation(FVector(LocalCenter.X + WorldExtent.X, LocalCenter.Y, LocalCenter.Z));
	}
	if (!bPowerPlaced && PowerConnection)
	{
		PowerConnection->SetRelativeLocation(FVector(LocalCenter.X, LocalCenter.Y + WorldExtent.Y, LocalCenter.Z));
	}
}

void AHP_BuildableTurret::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TurretTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void AHP_BuildableTurret::SetIsProductionPaused(bool isPaused)
{
	// Appelé par le bouton On/Off natif du widget : on mémorise l'INTENTION du joueur. La pause réelle
	// est ensuite décidée par ApplyGate (l'arrêt manuel prime sur la gate). On NE relaie PAS directement
	// à Super ici : c'est ApplyGate qui écrit l'état effectif.
	bManuallyStopped = isPaused;
	ApplyGate();
}

void AHP_BuildableTurret::ApplyGate()
{
	// Pause effective = le joueur a coupé, OU aucune cible à portée. On n'écrit sur Super que si l'état
	// change (SetIsProductionPaused réplique).
	const bool bTargetInRange = Turret && Turret->HasTargetInRange();
	const bool bEffectivePaused = bManuallyStopped || !bTargetInRange;
	if (bEffectivePaused != bLastEffectivePaused)
	{
		bLastEffectivePaused = bEffectivePaused;
		Super::SetIsProductionPaused(bEffectivePaused);
	}
}

void AHP_BuildableTurret::Factory_ConsumeIngredients()
{
	Super::Factory_ConsumeIngredients();

	// ⚠️ THREAD USINE ASYNCHRONE. Interdit de toucher au gameplay ici (TakeDamage -> anim de la créature
	// -> assert IsInGameThread -> crash). On se contente de marquer un tir en attente ; ServerTurretTick
	// l'exécutera sur le game thread.
	FPlatformAtomics::InterlockedIncrement(&PendingShots);
}

void AHP_BuildableTurret::ServerTurretTick()
{
	// Game thread : on draine les tirs déclenchés par les cycles de prod et on les applique réellement
	// (dégât + tracer, conditionnés à l'alignement dans le composant). La douille est produite en
	// parallèle par le manufacturer.
	const int32 Shots = FPlatformAtomics::InterlockedExchange(&PendingShots, 0);
	if (Turret)
	{
		for (int32 i = 0; i < Shots; ++i)
		{
			Turret->FireAtCurrentTarget();
		}
	}

	ApplyGate();
}
