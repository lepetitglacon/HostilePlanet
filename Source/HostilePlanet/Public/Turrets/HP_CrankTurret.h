#pragma once

#include "CoreMinimal.h"
#include "Buildables/FGBuildableStorage.h"
#include "HP_CrankTurret.generated.h"

class AFGCharacterPlayer;
class UFGInventoryComponent;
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
 * ---------------------------------------------------------------------------------------------
 * POURQUOI UN BÂTIMENT ET PAS UN VÉHICULE (décision du 2026-08-12, après essai)
 *
 * Première version : `AFGVehicle`, pour avoir la 3ᵉ personne « gratuitement ». En pratique, le
 * système caméra des véhicules s'est révélé impossible à faire fonctionner depuis un mod : les
 * `.cpp` de FactoryGame livrés avec le starter sont des STUBS (`CalcCamera(...){ }`), le vrai code
 * vit dans le binaire du jeu, et les véhicules vanilla branchent leur caméra depuis une coquille
 * Blueprint. Quatre correctifs à l'aveugle plus tard, la vue restait plantée à l'origine de
 * l'acteur.
 *
 * Le constat : on payait un système entier pour QUATRE besoins, dont trois sont gratuits ailleurs.
 *
 *   monter dessus    -> `IFGUseableInterface`, que `AFGBuildable` implémente déjà ;
 *   3ᵉ personne      -> `AFGCharacterPlayer::SetCameraMode()`, public, et c'est LA caméra qui
 *                       marche déjà — celle du joueur ;
 *   viser            -> la rotation de son contrôleur, qu'on lit sans rien posséder ;
 *   être immobilisé  -> couper son déplacement. Une règle de jeu, pas un rouage moteur.
 *
 * Le joueur n'est donc PAS assis au sens du moteur : il reste lui-même, debout derrière la
 * tourelle, ancré et privé de déplacement. Pour une manivelle, c'est même plus juste qu'un siège.
 * Et tout ce que `AFGBuildable` apporte — pose, démontage, sauvegarde, clearance — est un terrain
 * qu'on maîtrise déjà ici (tourelle auto, nid, poste de maintenance).
 *
 * POURQUOI `AFGBuildableStorage` ET PAS `AFGBuildable` — pour le MAGASIN, uniquement. Le widget
 * d'inventaire du jeu (`Widget_Storage`) caste vers `AFGBuildableStorage` : depuis un buildable
 * ordinaire, la fenêtre s'ouvrirait vide. En héritant du stockage, on obtient l'inventaire géré par
 * le jeu ET la vraie fenêtre — glisser-déposer, « tout prendre », tri — sans écrire une ligne d'UI.
 * La couche « usine » qui vient avec ne sert à rien ici et ne coûte rien : sans connecteur
 * électrique, la tourelle ne consomme pas de courant, ce que l'issue exige.
 *
 * CE QU'ELLE N'EST PAS — elle n'acquiert AUCUNE cible et ne s'inscrit PAS au
 * `AHP_TargetingSubsystem` (#54). C'est le joueur qui vise. Tout automatisme ici détruirait la
 * raison d'être de l'objet.
 *
 * ---------------------------------------------------------------------------------------------
 * CE QUE LE MESH MODÉLISÉ DEVRA PORTER (Blender, quand le contrôle sera bon — règle de #61)
 *
 *   `SOCKET_Operator` : où le tireur se tient. Il doit être sur la partie TOURNANTE, pas sur le
 *                       socle : c'est lui qui fait tourner le joueur autour de la tourelle quand
 *                       il vise. Remplacera `OperatorAnchor` et son offset provisoire.
 *   `SOCKET_Muzzle`   : d'où part le tir, orienté dans l'axe du canon (+X sortant). Remplacera le
 *                       « pivot du canon + 150 cm » de `GetMuzzleLocation()`.
 *
 * Deux repères posés à l'œil dans Blender valent mieux que deux offsets devinés ici.
 */
UCLASS()
class HOSTILEPLANET_API AHP_CrankTurret : public AFGBuildableStorage
{
	GENERATED_BODY()

public:
	AHP_CrankTurret();

	// --- Réglages du modèle ---------------------------------------------------------------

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

	/** La classe de widget ouverte devant le magasin. Le coffre vanilla, résolu au constructeur. */
	UPROPERTY()
	TSubclassOf<class UFGInteractWidget> StorageWidgetClass;

	/** Son du coup de feu. Résolu au BeginPlay : l'event vit dans le pak du jeu, pas dans le projet. */
	UPROPERTY()
	TObjectPtr<class UAkAudioEvent> FireSound;

	/** Son joué au point d'impact, décor compris — c'est ce qui dit au joueur où sa balle est tombée. */
	UPROPERTY()
	TObjectPtr<class UAkAudioEvent> ImpactSound;

	/**
	 * Le type de dégâts VANILLA appliqué à l'impact, et pas un `UDamageType` nu : c'est LUI qui
	 * porte les étincelles, le décal et le son de choc du jeu. Sans lui, la créature perd des PV en
	 * silence et rien ne montre où la balle a frappé.
	 */
	UPROPERTY()
	TSubclassOf<class UFGDamageType> ImpactDamageClass;

	/**
	 * Où le tireur se tient, RELATIVEMENT À LA TÊTE qui pivote — pas à la tourelle.
	 *
	 * C'est ce qui fait tourner le joueur AUTOUR de la tourelle quand il vise : une manivelle, on en
	 * fait le tour en la manœuvrant, on ne reste pas planté derrière pendant que le canon balaie.
	 *
	 * Valeur provisoire tant qu'il n'y a pas de modèle : environ 2 m derrière l'axe. Elle
	 * disparaîtra au profit d'un socket `SOCKET_Operator` du mesh (voir le commentaire de classe).
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|CrankTurret")
	FVector OperatorOffset = FVector(-200.f, 0.f, 0.f);

	// --- État lisible ---------------------------------------------------------------------

	/** Régime courant, 0 (ralenti) à 1 (plein régime). */
	UFUNCTION(BlueprintPure, Category = "HostilePlanet|CrankTurret")
	float GetSpinFraction() const { return SpinFraction; }

	UFUNCTION(BlueprintPure, Category = "HostilePlanet|CrankTurret")
	int32 GetAmmoCount() const;

	/** Le magasin, c'est l'inventaire de stockage du jeu — celui que la fenêtre affiche. */
	UFUNCTION(BlueprintPure, Category = "HostilePlanet|CrankTurret")
	UFGInventoryComponent* GetAmmoInventory() const;

	/**
	 * Charge des rebars dans le magasin ; rend le nombre réellement ajouté.
	 *
	 * PROVISOIRE — c'est le cheat `/turret ammo` qui l'appelle. Le vrai chargement (interface au
	 * survol, ou convoyeur) reste à faire : sans lui, le magasin est impossible à remplir en jeu
	 * puisque E prend les commandes au lieu d'ouvrir un inventaire.
	 */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|CrankTurret")
	int32 LoadAmmo(int32 Count);

	/** Vide les rebars de l'inventaire du joueur dans le magasin. Rend le nombre transféré. */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|CrankTurret")
	int32 LoadAmmoFrom(AFGCharacterPlayer* Character);

	/** Le joueur aux commandes, ou null. */
	UFUNCTION(BlueprintPure, Category = "HostilePlanet|CrankTurret")
	AFGCharacterPlayer* GetOperator() const { return Operator.Get(); }

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|CrankTurret")
	int32 Shots = 0;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|CrankTurret")
	int32 Kills = 0;

	// --- Prise et lâcher des commandes -----------------------------------------------------

	/** Met `Character` aux commandes : ancré, immobilisé, en 3ᵉ personne, entrées branchées. */
	void StartOperating(AFGCharacterPlayer* Character);

	/** Rend la main au joueur. Idempotent — c'est LA porte de sortie, tous chemins confondus. */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|CrankTurret")
	void StopOperating();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;

	//~ Begin IFGUseableInterface
	virtual void OnUse_Implementation(AFGCharacterPlayer* byCharacter, const FUseState& state) override;
	virtual void UpdateUseState_Implementation(AFGCharacterPlayer* byCharacter, const FVector& atLocation,
		UPrimitiveComponent* componentHit, FUseState& out_useState) override;

	/**
	 * ⚠️ SANS CETTE SURCHARGE, LE JEU NE PROPOSE MÊME PAS D'APPUYER SUR E.
	 *
	 * `AFGBuildable::IsUseable_Implementation()` rend `mIsUseable`, un champ **privé** initialisé à
	 * `false` et sans setter : en C++ pur, on ne peut pas le passer à vrai. C'est pour ça que la
	 * tourelle automatique du mod coche « Is Useable » sur sa coquille Blueprint.
	 *
	 * La méthode, elle, est virtuelle — la surcharger court-circuite le champ et évite d'imposer un
	 * Blueprint juste pour un booléen.
	 */
	virtual bool IsUseable_Implementation() const override { return true; }

	/** Le texte affiché quand on regarde la tourelle. Sans lui, l'invite d'interaction est vide. */
	virtual FText GetLookAtDecription_Implementation(AFGCharacterPlayer* byCharacter, const FUseState& state) const override;
	//~ End IFGUseableInterface

private:
	/** Aligne progressivement la tête et le canon sur la visée de l'opérateur. */
	void UpdateAim(float DeltaTime);

	/** Fait monter ou retomber le régime, et tire quand le compte à rebours arrive à zéro. */
	void UpdateCrank(float DeltaTime);

	/** Un coup : consomme un rebar, trace, applique les dégâts. */
	void FireOnce();

	/** Bout du canon, orienté par la visée. */
	FVector GetMuzzleLocation() const;

	/** Marque la fin de course de la balle, touche ou non. */
	void PlayImpact(const FVector& Location) const;

	/** Le trait de tir, visible EN JEU (line batcher — DrawDebugLine n'existe pas en Shipping). */
	void DrawTracer(const FVector& From, const FVector& To) const;

	/** Position monde du poste de tir — dérivée de l'ancre, donc déjà tournée avec la tête. */
	FVector GetOperatorLocation() const;

	void OnFirePressed();
	void OnFireReleased();
	void OnLeavePressed();

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BaseMesh;

	/** Tourne en lacet (yaw) — porte le canon. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> YawMesh;

	/** Bascule en site (pitch) — d'où part le tir. */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> BarrelMesh;

	/**
	 * LE MAGASIN, une pièce à part sur le socle — et c'est tout l'intérêt : regarder CETTE pièce et
	 * appuyer sur E recharge, regarder le reste prend les commandes.
	 *
	 * Même principe que les véhicules du jeu : le coffre d'un camion et son siège sont deux zones
	 * distinctes du même objet. `FUseState::UseComponent` dit laquelle le joueur vise.
	 */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> AmmoBoxMesh;

	/**
	 * LE POSTE DE TIR : un point accroché à la TÊTE, donc solidaire de la rotation.
	 *
	 * Le joueur y est attaché (pas téléporté à chaque frame) : il tourne avec la tourelle sans une
	 * ligne de code, et le moteur s'occupe de la transformation. Quand le mesh modélisé arrivera,
	 * ce composant se posera sur le socket `SOCKET_Operator` du squelette.
	 */
	UPROPERTY()
	TObjectPtr<USceneComponent> OperatorAnchor;

	UPROPERTY()
	TSubclassOf<class UFGItemDescriptor> RebarClass;

	/** Actions du joueur, résolues au constructeur (ConstructorHelpers n'est légal que là). */
	UPROPERTY()
	TObjectPtr<class UInputAction> FireAction;

	UPROPERTY()
	TObjectPtr<class UInputAction> LeaveAction;

	/** Le joueur aux commandes. Weak : s'il se déconnecte ou meurt, on ne le retient pas. */
	TWeakObjectPtr<AFGCharacterPlayer> Operator;

	/** Mode caméra du joueur avant qu'il ne prenne les commandes — on le lui rend en partant. */
	uint8 PreviousCameraMode = 0;

	bool bCranking = false;
	float SpinFraction = 0.f;
	float NextShotIn = 0.f;
	float CurrentYaw = 0.f;
	float CurrentPitch = 0.f;
};
