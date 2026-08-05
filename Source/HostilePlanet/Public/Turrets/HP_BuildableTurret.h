#pragma once

#include "CoreMinimal.h"
#include "Buildables/FGBuildableManufacturer.h"
#include "HP_BuildableTurret.generated.h"

class UHP_TurretComponent;
class UHP_TurretLegs;
class USceneComponent;
class UFGInventoryComponent;
class UFGItemDescriptor;
class UFGFactoryConnectionComponent;
class UFGPowerConnectionComponent;
class UFGRecipe;

/**
 * La tourelle de défense = un VRAI manufacturer (comme un constructor).
 *
 * Base = AFGBuildableManufacturer (et non plus AFGBuildableFactory) : c'est LE virage de conception.
 * Au lieu de recréer à la main l'UI, les inventaires et la barre de recharge d'une machine, on hérite
 * de tout ça du jeu. La tourelle fabrique en boucle une recette interne « 1 munition -> 1 douille vide »
 * (UHP_TurretFireRecipe) :
 *   - le slot d'entrée = les munitions, le slot de sortie = les douilles (inventaires natifs) ;
 *   - la barre de progression du widget natif = le rechargement ;
 *   - UN cycle de consommation = UN tir (voir Factory_ConsumeIngredients).
 *
 * L'UI d'interaction est donc le widget natif du constructor (Widget_Manufacturing), branché en C++ :
 * ZÉRO widget custom à maintenir.
 *
 * Différence avec une usine ordinaire — une tourelle ne doit pas cramer ses munitions sans ennemi :
 * la production est GATÉE sur « une cible vivante est à portée » (ApplyGate -> SetIsProductionPaused).
 * Sans cible, la machine est en pause (le rechargement gèle) ; dès qu'une créature entre à portée, elle
 * reprend, termine ses cycles, et tire. L'ARRÊT MANUEL du joueur (bouton standby) prime sur la gate.
 * L'alignement (visée) ne gate PAS la production (sinon les cycles ne finiraient jamais) : il conditionne
 * seulement le DÉGÂT du tir.
 *
 * CE QUI EST SPATIAL VIENT DE BLENDER, PAS D'ICI. Les positions des connecteurs (tapis d'entrée, tapis
 * de sortie, prise électrique) sont lues au BeginPlay sur les SOCKETS du mesh de base — les empties
 * SOCKET_Input0 / SOCKET_Output0 / SOCKET_Power de docs/blender_satisfactory_turret.py. Pour déplacer
 * un branchement on bouge l'empty et on réimporte le FBX : aucune ligne à toucher ici. Restent en dur
 * dans ce fichier les deux choses qu'un mesh ne porte pas : la CLEARANCE (la boîte que l'hologramme
 * affiche et qui interdit de construire dans un autre bâtiment) et la classe d'hologramme.
 *
 * La VISÉE et les DÉGÂTS restent dans UHP_TurretComponent (le même que le cheat /turret), piloté ici en
 * « external fire control » : il ne tire plus sur son propre timer, c'est le cycle de production qui
 * déclenche chaque tir. Les MESHES vivent toujours dans la coquille Blueprint BP_Turret (tête/canon
 * retrouvés par tag hp.yaw / hp.pitch au BeginPlay).
 */
UCLASS()
class HOSTILEPLANET_API AHP_BuildableTurret : public AFGBuildableManufacturer
{
	GENERATED_BODY()

public:
	AHP_BuildableTurret();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Conso électrique (MW), réglable par modèle sur la coquille BP. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet|Turret")
	float PowerConsumption = 10.f;

	/** Conso élec effective lue par la factory (mPowerConsumption est privé côté jeu). */
	virtual float GetProducingPowerConsumptionBase() const override { return PowerConsumption; }

	// La capacité du bac à douilles n'est PAS réglée ici : elle dérive du descripteur
	// (UHP_CasingDescriptor::mStackSize = SS_BIG = 500), via le filtre d'item posé sur le slot au
	// BeginPlay. Toute valeur forcée en parallèle créerait une incohérence (crash au dismantle).

	/** Durée d'un cycle de fabrication = rechargement = FireInterval du composant. Source unique : le
	 *  cheat /turret set rate reste effectif sur la vitesse de tir. */
	virtual float GetProductionCycleTime() const override;

	/** Interception du bouton On/Off natif : mémorise l'intention du joueur (arrêt manuel), qui prime
	 *  ensuite sur la gate automatique. Sans ça, la gate rallumait la tourelle dès qu'un mob passait. */
	virtual void SetIsProductionPaused(bool isPaused) override;

	/** Munitions en stock (slot d'entrée natif) — pour l'observabilité (/turret ammo, stats). */
	UFUNCTION(BlueprintPure, Category = "HostilePlanet|Turret")
	int32 GetAmmoCount() const;

	/** Douilles accumulées (slot de sortie natif). */
	UFUNCTION(BlueprintPure, Category = "HostilePlanet|Turret")
	int32 GetCasingCount() const;

	/** La logique de tir ET de visée, partagée avec le cheat /turret (ici en external fire control). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HostilePlanet|Turret")
	TObjectPtr<UHP_TurretComponent> Turret;

	/** Racine stable (les connecteurs et les meshes du BP s'y rattachent). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HostilePlanet|Turret")
	TObjectPtr<USceneComponent> Root;

	/** Tags que la coquille BP pose sur ses composants mesh (contrat BP <-> C++). */
	static const FName TagYaw;   // "hp.yaw"   -> tête pivotante (autour de Z)
	static const FName TagPitch; // "hp.pitch" -> canon (autour de Y), enfant de la tête
	static const FName TagBase;  // "hp.base"  -> socle fixe : porte les sockets de connecteurs
	static const FName TagFeed;  // "hp.feed"  -> chargeur de munitions (translation), enfant de la tête

	/** Sockets attendus sur le mesh de base (créés dans Blender par les empties SOCKET_*). */
	static const FName SocketInput0;  // "Input0"  -> tapis d'entrée (munitions)
	static const FName SocketOutput0; // "Output0" -> tapis de sortie (douilles)
	static const FName SocketPower;   // "Power"   -> prise électrique

	/** Munition consommée (cartouche standard), résolue AU CONSTRUCTEUR. Sert au cheat /turret ammo. */
	UPROPERTY()
	TSubclassOf<UFGItemDescriptor> AmmoItemClass;

	/** La recette interne « munition -> douille », résolue au constructeur, imposée au BeginPlay. */
	UPROPERTY()
	TSubclassOf<UFGRecipe> FireRecipeClass;

	/** Connecteur de tapis ENTRÉE (munitions). Câblé à l'inventaire d'entrée par le manufacturer. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HostilePlanet|Turret")
	TObjectPtr<UFGFactoryConnectionComponent> Input0;

	/** Connecteur de tapis SORTIE (douilles). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HostilePlanet|Turret")
	TObjectPtr<UFGFactoryConnectionComponent> Output0;

	/** Connecteur électrique : on y branche un câble. Sans courant, pas de production (donc pas de tir). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HostilePlanet|Turret")
	TObjectPtr<UFGPowerConnectionComponent> PowerConnection;

	/** Adaptation au terrain irrégulier (sockets foot_01..04 du mesh de base). Voir HP_TurretLegs.h. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HostilePlanet|Turret")
	TObjectPtr<UHP_TurretLegs> Legs;

protected:
	/** Consommation d'un cycle = un coup part. ⚠️ Ce hook tourne sur le THREAD USINE ASYNCHRONE, pas le
	 *  game thread : on ne fait qu'incrémenter un compteur atomique. Le vrai tir (dégâts/anim, qui DOIT
	 *  être game thread) est exécuté par ServerTurretTick. */
	virtual void Factory_ConsumeIngredients() override;

private:
	/** Tick serveur (game thread) : draine les tirs en attente (les applique) puis met à jour la gate. */
	void ServerTurretTick();

	/** Pose Input0 / Output0 / PowerConnection d'après les sockets du mesh de base (Blender fait foi).
	 *  Retombe sur un placement calculé depuis les bounds pour tout connecteur sans socket. */
	void PlaceConnectorsFromBaseSockets();

	/** Recalcule la pause effective = arrêt manuel OU pas de cible à portée. N'écrit que sur changement. */
	void ApplyGate();

	/** Timer game-thread : tir différé + gate. */
	FTimerHandle TurretTimerHandle;

	/** Tirs déclenchés par des cycles de prod, en attente d'exécution sur le game thread. Écrit sur le
	 *  thread usine (InterlockedIncrement), drainé sur le game thread (InterlockedExchange). */
	volatile int32 PendingShots = 0;

	/** Intention du joueur : true = arrêt manuel (bouton standby). Prime sur la gate automatique. */
	UPROPERTY(SaveGame)
	bool bManuallyStopped = false;

	/** Dernière pause effective poussée, pour ne pas spammer Super::SetIsProductionPaused (qui réplique). */
	bool bLastEffectivePaused = false;
};
