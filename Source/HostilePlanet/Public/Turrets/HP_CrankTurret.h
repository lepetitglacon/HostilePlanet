#pragma once

#include "CoreMinimal.h"
#include "FGVehicle.h"
#include "HP_CrankTurret.generated.h"

class UCameraComponent;
class UFGInventoryComponent;
class USpringArmComponent;
class UStaticMeshComponent;

/**
 * LA TOURELLE À MANIVELLE (#86) — la première défense, celle qui IMMOBILISE.
 *
 * POURQUOI ELLE EXISTE — la tourelle automatique arrive avec la poudre, pas avant. Avant elle, le
 * joueur défend à la main. Et c'est le meilleur objet du palier mécanique justement parce qu'il
 * coûte du TEMPS DE JOUEUR : on ne peut pas défendre et produire en même temps, et elle ne sert à
 * rien pendant une absence. C'est la mise en scène de « pourquoi l'automatisation vaut le
 * détour » — quand la tourelle automatique arrive, le joueur sait exactement ce qu'il achète.
 *
 * POURQUOI UN VÉHICULE ET PAS UN BUILDABLE — décision du proprio : on veut la 3ᵉ personne, donc un
 * pawn possédé. `AFGVehicle` donne TOUT ce que l'issue réclame, sans qu'on l'écrive :
 *   - `IFGUseableInterface`   : appuyer sur E pour monter ;
 *   - `DriverEnter/DriverLeave`, `PlaceExitingDriver`, `GetSafeExitLocation` : la sortie propre —
 *     « ne jamais laisser le joueur coincé » est du code du JEU, pas du nôtre ;
 *   - `IFGDismantleInterface` : le déplacement (on démonte, on repose) ;
 *   - clearance, sauvegarde, significance, réplication.
 * Le placement passe par `AFGVehicleHologram`, qui construit le pawn depuis le descriptor.
 *
 * CE QU'ELLE N'EST PAS — elle n'acquiert AUCUNE cible et ne s'inscrit PAS au
 * `AHP_TargetingSubsystem` (#54). C'est le joueur qui vise. Tout automatisme ici détruirait la
 * raison d'être de l'objet.
 */
UCLASS()
class HOSTILEPLANET_API AHP_CrankTurret : public AFGVehicle
{
	GENERATED_BODY()

public:
	AHP_CrankTurret();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// --- Réglages du modèle (défauts de classe, comme la tourelle auto) -------------------

	/** Dégâts d'un rebar tiré. Le rebar vanilla en fait ~50 ; on reste dans cet ordre. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|CrankTurret")
	float Damage = 50.f;

	/** Cadence au tout début du tir (coups/s) — la manivelle démarre lentement. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|CrankTurret")
	float FireRateMin = 1.f;

	/** Cadence en régime établi (coups/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|CrankTurret")
	float FireRateMax = 6.f;

	/** Secondes de tir maintenu pour passer de `FireRateMin` à `FireRateMax`. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|CrankTurret")
	float SpinUpSeconds = 3.f;

	/**
	 * Secondes pour retomber au ralenti après relâchement. PLUS COURT que la montée : c'est ce
	 * rapport qui punit le tapotage et récompense de tenir le tir sur toute une vague.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|CrankTurret")
	float SpinDownSeconds = 1.5f;

	/** Débattement vertical (degrés). Une tourelle ne vise ni ses pieds ni le zénith. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|CrankTurret")
	float PitchMin = -15.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|CrankTurret")
	float PitchMax = 55.f;

	/** Vitesse de rotation de la tête (deg/s). Basse = on ne suit pas un mob qui court en cercle. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|CrankTurret")
	float TraverseSpeed = 120.f;

	/** Rebars que la tourelle peut stocker. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|CrankTurret")
	int32 AmmoSlots = 1;

	// --- État lisible (HUD, cheats) ------------------------------------------------------

	/** Régime courant, 0 (ralenti) à 1 (plein régime). */
	UFUNCTION(BlueprintPure, Category = "HostilePlanet|CrankTurret")
	float GetSpinFraction() const { return SpinFraction; }

	/** Rebars restants dans le magasin. */
	UFUNCTION(BlueprintPure, Category = "HostilePlanet|CrankTurret")
	int32 GetAmmoCount() const;

	UFUNCTION(BlueprintPure, Category = "HostilePlanet|CrankTurret")
	UFGInventoryComponent* GetAmmoInventory() const { return AmmoInventory; }

	/** Tirs effectués et créatures tuées depuis la construction — pour `/turret stats`. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|CrankTurret")
	int32 Shots = 0;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|CrankTurret")
	int32 Kills = 0;

protected:
	virtual void BeginPlay() override;

	/** Déclare nos composants caméra au pawn — sur l'INSTANCE, jamais dans le constructeur. */
	virtual void PostInitializeComponents() override;

	/** Repose le pilote sur le siège : sans socket squelettique, la base l'attache au niveau du sol. */
	virtual void AttachDriver(class AFGCharacterPlayer* Driver) override;

	/**
	 * LE point de décision de la caméra. On le surcharge parce que l'implémentation du jeu ne
	 * trouve pas la nôtre et retombe sur l'origine de l'acteur — vue dans le sol, sans orbite.
	 */
	virtual void CalcCamera(float DeltaTime, struct FMinimalViewInfo& OutResult) override;
	virtual void Tick(float DeltaTime) override;

	// Begin AFGDriveablePawn
	/** Le paramètre ne s'appelle pas `InputComponent` : ce nom masque `AActor::InputComponent` (C4458 au ship). */
	virtual void AddInputBindings(UInputComponent* PawnInput) override;
	virtual void OnDrivingStatusChanged() override;
	// End AFGDriveablePawn

private:
	/** Aligne progressivement la tête et le canon sur la visée du pilote. */
	void UpdateAim(float DeltaTime);

	/** Fait monter ou retomber le régime, et tire quand le compte à rebours arrive à zéro. */
	void UpdateCrank(float DeltaTime);

	/** Un coup : consomme un rebar, lance le projectile, applique les dégâts au premier touché. */
	void FireOnce();

	/** Point de sortie du canon (bout du canon, tourné par la visée). */
	FVector GetMuzzleLocation() const;

	void OnFirePressed();
	void OnFireReleased();

	/** Rotation caméra : le regard est branché par le personnage, donc un véhicule doit le refaire. */
	void OnLook(const struct FInputActionValue& Value);

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BaseMesh;

	/** Tourne en lacet (yaw) — porte le canon. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> YawMesh;

	/** Bascule en site (pitch) — d'où part le tir. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BarrelMesh;

	/** Où le pilote s'assoit. Remplace le socket de siège tant qu'il n'y a pas de mesh modélisé. */
	UPROPERTY()
	TObjectPtr<USceneComponent> SeatComponent;

	UPROPERTY()
	TObjectPtr<USpringArmComponent> CameraArm;

	UPROPERTY()
	TObjectPtr<UCameraComponent> Camera;

	/**
	 * Le magasin. Rempli à la main AVANT la vague (décision du proprio) : la tourelle ne pioche
	 * pas dans l'inventaire du joueur en plein combat, on prépare sa défense ou on la subit.
	 */
	UPROPERTY(SaveGame, Replicated)
	TObjectPtr<UFGInventoryComponent> AmmoInventory;

	/** La classe du rebar, résolue au constructeur (ConstructorHelpers y est le seul endroit légal). */
	UPROPERTY()
	TSubclassOf<class UFGItemDescriptor> RebarClass;

	/** Les actions du joueur, résolues au constructeur (jamais ailleurs). */
	UPROPERTY()
	TObjectPtr<class UInputAction> FireAction;

	UPROPERTY()
	TObjectPtr<class UInputAction> LookAction;

	/** Vrai tant que le pilote maintient le tir. */
	bool bCranking = false;

	/** 0 = ralenti, 1 = plein régime. Interpolé, jamais posé d'un coup. */
	float SpinFraction = 0.f;

	/** Secondes avant le prochain coup, dérivé de la cadence courante. */
	float NextShotIn = 0.f;

	/** Angles courants de la tête (degrés, repère de l'acteur). */
	float CurrentYaw = 0.f;
	float CurrentPitch = 0.f;
};
