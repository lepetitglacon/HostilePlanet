#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Creature/FGCreature.h" // EMoveSpeed (vitesses réglées sur la créature)
#include "HP_HogLikeBuildableAttackComponent.generated.h"

class AFGCreatureController;
class UFGCreatureActionCharge;

/** Phase de combat d'une créature de siège face à son bâtiment cible. */
enum class EHPSiegePhase : uint8
{
	/** Trop loin : on marche simplement vers la cible. */
	Approach,
	/** Proche : on tourne autour de la cible (feinte) avant de foncer. */
	Circle,
	/** On fonce (action Charge native du jeu, ou repli sprint maison). */
	Charge,
};

/**
 * Fait qu'une créature (Hog...) prenne d'assaut les constructions du joueur, l'une après l'autre.
 *
 * Modèle (boucle de siège, étapes 2-3-4) :
 *   - On cible le AFGBuildable le plus proche (TargetSearchRadius, illimité par défaut), on fonce
 *     dessus (ramming) et on le tape jusqu'à destruction (via son UHP_BuildingHealthComponent).
 *   - Cible détruite -> on RE-CIBLE le bâtiment suivant, aussi loin soit-il (c'est ce qui évite
 *     que la créature reste plantée sur les ruines).
 *   - Plus aucune construction dans le monde -> on se rabat sur la marche vers MarchTarget.
 *
 * COMBAT (reprise du feeling vanilla) : Approche -> Cercle -> Charge, en boucle.
 * La charge réutilise l'action C++ du jeu (UFGCreatureActionCharge, récupérée sur la créature via
 * GetAllCreatureActions) : on hérite de sa vitesse, ses montages d'anim et son knockback. Le
 * "tourner autour", lui, n'existe pas en C++ dans le jeu (il vit dans le Behavior Tree/EQS, des
 * assets binaires) : on le refait ici en orbite calculée.
 * NB : UFGCreatureActionCharge::ProcessHit ne traite que les AFGCharacterBase -> les dégâts au
 * bâtiment restent appliqués par nous (UHP_BuildingHealthComponent), pas par la charge.
 *
 * Le Behavior Tree FG (qui ciblerait le joueur) est coupé une fois (StopLogic) ; on pilote le
 * déplacement en code (MoveToActor / MoveToLocation). Autorité serveur uniquement.
 */
UCLASS(ClassGroup = (HostilePlanet), meta = (BlueprintSpawnableComponent))
class HOSTILEPLANET_API UHP_HogLikeBuildableAttackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHP_HogLikeBuildableAttackComponent();

	/** Destination de marche (point B). À appeler avant RegisterComponent (voir /siege). */
	void SetMarchTarget(const FVector& InTarget);

	/**
	 * Re-pointe les `UFGAction` d'une créature sur son controller ACTUEL.
	 *
	 * ⚠️ INDISPENSABLE APRÈS TOUT REMPLACEMENT DE CONTROLLER (crash vécu 2026-08-08, pile
	 * symbolisée) : les actions gardent un weak vers le controller qui les a initialisées, et le
	 * jeu — comme nous — ne ré-initialise que ce qui ne l'a JAMAIS été (`HasBeenInitialized`).
	 * Détruire un controller (rétrogradation de forme) empoisonne donc les actions pour tous les
	 * controllers suivants : le premier Behavior Tree ou la première charge qui les exécute part
	 * avec un controller nul (`SetupTarget` -> `GetRandomWeightedTarget(this=null)`).
	 */
	static void ReinitializeCreatureActions(class AFGCreature* Creature, AController* Controller);

	/** Destination de marche courante (photographiée par le subsystem à la sauvegarde). */
	FVector GetMarchTarget() const { return MarchTarget; }

	/** Intervalle (s) de la boucle de décision. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float UpdateInterval = 0.5f;

	/** Rayon d'acceptation (cm) des ordres de déplacement. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float AcceptanceRadius = 200.f;

	/**
	 * Rayon (cm) de recherche d'une cible, 0 = illimité (défaut).
	 * Illimité par défaut : une fois sa cible détruite, la créature doit repartir vers le
	 * bâtiment suivant même s'il est loin — sinon elle reste plantée sur les ruines.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float TargetSearchRadius = 0.f;

	/** Distance (cm) à la destination sous laquelle on considère être arrivé. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float ReachedRadius = 600.f;

	/**
	 * Distance (cm) à la SURFACE du bâtiment sous laquelle le coup porte.
	 *
	 * À la surface et non au centre — c'était le bug : sur une fondation ou une grosse machine, le
	 * hog bute contre la paroi sans jamais approcher le centre à 7 m, donc le coup ne partait
	 * jamais et la créature s'acharnait pour rien. La valeur est basse (2,5 m) justement parce
	 * qu'elle se compte maintenant depuis le bord et non depuis le milieu.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float AttackRange = 250.f;

	/** Dégâts par coup. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float AttackDamage = 100.f;

	/** Délai (s) entre deux coups (rechargement). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float AttackInterval = 1.5f;

	// --- Combat : cercle puis charge (feeling vanilla) ----------------------

	/** Active la boucle Approche -> Cercle -> Charge. Si false : on fonce droit au but (ancien). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	bool bUseCirclingBehavior = true;

	/** Distance (cm) à la cible sous laquelle la créature arrête d'approcher et se met à tourner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	float ChargeRadius = 1500.f;

	/** Rayon (cm) de l'orbite décrite autour de la cible pendant la phase Cercle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	float CircleRadius = 900.f;

	/** Durée (s) de la phase Cercle avant de déclencher la charge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	float CircleDuration = 3.f;

	/** Pas angulaire (degrés) parcouru sur l'orbite à chaque boucle de décision. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	float CircleAngleStep = 45.f;

	/** Sécurité (s) : durée max d'une charge avant de repasser en Cercle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	float ChargeTimeout = 4.f;

	/** Distance (cm) au-delà de la cible visée par la charge, pour "traverser" au lieu de freiner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	float ChargeOvershoot = 500.f;

	/**
	 * Oriente le modèle dans sa direction de déplacement (au lieu de garder le regard sur la cible).
	 * Sans ça la créature se déplace en crabe pendant l'orbite.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	bool bOrientToMovement = true;

	/**
	 * Vitesse de rotation (°/s) pendant le siège. Le hog est à 90°/s hors combat (mDefaultRotationRate),
	 * ce qui fait des trajectoires molles ; le jeu monte à 360 en combat (mCombatRotationRate).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	float SiegeRotationRate = 360.f;

	// --- Réévaluation de la cible ------------------------------------------
	// Une cible prise une fois pour toutes tenait tant que le siège etait un aller simple vers une
	// base figée. Dès que le joueur POSE quelque chose pendant l'assaut, ou que la cible se révèle
	// impossible à toucher, une créature qui ne se repose jamais la question reste bloquée.

	/** Période (s) de remise en question de la cible. 0 = jamais (ancien comportement). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Ciblage")
	float RetargetInterval = 4.f;

	/**
	 * On ne change de cible que pour NETTEMENT mieux : la nouvelle doit être à moins de cette
	 * fraction de la distance de l'actuelle. Sans cette marge, deux bâtiments à distance voisine
	 * se voleraient la créature à chaque réévaluation et elle ferait des allers-retours.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Ciblage")
	float RetargetImprovement = 0.6f;

	/**
	 * Délai (s) sans avoir réussi à toucher la cible au bout duquel on l'abandonne.
	 *
	 * Le garde-fou de dernier recours : quelle que soit la raison (cible inatteignable, coincée
	 * derrière un mur, pathfinding qui n'arrive pas), une créature qui n'obtient aucun résultat
	 * doit aller voir ailleurs plutôt que de mimer un assaut pour l'éternité.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Ciblage")
	float GiveUpTimeout = 15.f;

	/** Durée (s) pendant laquelle une cible abandonnée est ignorée. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Ciblage")
	float GiveUpCooldown = 60.f;

	/** Résumé lisible de l'état de combat (cheat /siege debug). */
	FString GetDebugStatus();

	/**
	 * Priorité de cible : plus petit = attaqué en premier, -1 = jamais attaqué (#47).
	 *
	 * CE QUE LE JOUEUR RESSENT DÉCIDE, PAS CE QUI SERAIT « LOGIQUE ». Une créature qui viserait le
	 * plus dommageable s'en prendrait aux générateurs — sauf qu'une centrale coupée entraîne une
	 * boucle rétroactive pénible à relancer (plus d'énergie, donc plus de production de carburant,
	 * donc plus d'énergie). Ça produit de la corvée, pas de la tension. Les machines de PRODUCTION
	 * d'abord : leur perte se voit tout de suite sur les compteurs, se répare sans rien redémarrer,
	 * et raconte exactement ce qu'on veut raconter.
	 *
	 * Convoyeurs, tuyaux et HUB sont EXCLUS, et c'est une décision de jeu :
	 *   - un convoyeur cassé coûterait un kit pour un bout de tapis, cent fois par partie — la
	 *     réparation deviendrait une taxe au lieu d'un choix ;
	 *   - le HUB est le point de reprise du joueur ; l'attaquer serait une punition, pas un défi.
	 *
	 * ⚠️ PUBLIC PARCE QUE LA RÉSOLUTION ABSTRAITE DES VAGUES S'EN SERT AUSSI (#50). C'est même le
	 * point : une vague qui se résout hors champ doit choisir ses cibles avec EXACTEMENT la même
	 * règle qu'une créature sur place, sinon les deux modes divergent sur la NATURE de ce qu'ils
	 * cassent — le risque que #50 signalait comme le plus coûteux du système. Réécrire un tri
	 * « équivalent » ailleurs serait la façon la plus sûre de le faire arriver.
	 */
	static int32 GetTargetPriority(const AActor* Building);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Boucle : cible un bâtiment à portée et le tape, sinon avance vers la destination. */
	void UpdateSiege();

	/** Branché sur UFGHealthComponent::DeathDelegate : coupe tout dès que la créature meurt. */
	UFUNCTION()
	void OnCreatureDied(AActor* DeadActor);

	/** Arrête la boucle et annule la charge en cours (indispensable à la mort : cf. OnCreatureDied). */
	void StopSiegeLoop();

	/** Bâtiment le plus proche dans MaxRange (0 = illimité), ou nullptr si aucun. */
	/**
	 * Rend la main a l'IA vanilla : relance le Behavior Tree et retire ce composant.
	 *
	 * Appele quand il ne reste plus rien a attaquer. C'est ce qui donne la priorite
	 * « batiments d'abord, joueur ensuite » sans faire cohabiter deux controleurs.
	 */
	void ReleaseToVanillaAI(class AFGCreatureController* Controller);

	AActor* FindNearestBuildingWithin(float MaxRange) const;

	/**
	 * Distance à la SURFACE du bâtiment (boîte englobante de ses composants qui collisionnent).
	 *
	 * Toute la logique de siège se mesurait au centre de l'acteur, ce qui n'a de sens que pour une
	 * cible ponctuelle. Un bâtiment n'est pas un point : sur une fondation de 8 m, le centre est à
	 * 4 m de la paroi la plus proche, et sur une grosse machine bien davantage. Faute de quoi une
	 * créature collée au mur se croit encore « loin ».
	 *
	 * Repli sur le centre si l'acteur n'a pas de volume mesurable.
	 */
	static float GetDistanceToTarget(const AActor* Target, const FVector& From);

	/** Cette cible est-elle sur la liste noire temporaire ? */
	bool IsIgnored(const AActor* Building) const;

	/** Abandonne la cible courante et l'ignore un moment. */
	void GiveUpOnTarget(float Now);

	/** Un bâtiment est-il une cible valable ? (vivant, pas en cours de destruction, HP > 0). */
	static bool IsValidTarget(AActor* Building);

	/** Récupère le controller IA, en le spawnant si la possession n'a pas encore eu lieu. */
	AFGCreatureController* EnsureController();

	/**
	 * Applique une allure via l'API du jeu (AFGCreature::SetMoveSpeed), qui utilise les vitesses
	 * réglées sur la créature elle-même. Ne JAMAIS forcer MaxWalkSpeed à la main : la valeur lue
	 * quand le Behavior Tree est coupé est celle de l'état passif (~100 cm/s = un pas de sénateur).
	 */
	void ApplyMoveSpeed(AFGCreature* Creature, EMoveSpeed DesiredSpeed);

	// --- Combat ------------------------------------------------------------

	/** Pilote la phase de combat courante (Approche / Cercle / Charge). */
	void UpdateCombat(AFGCreature* Creature, AFGCreatureController* Controller, AActor* Target, const FVector& OwnerLoc, float Now);

	/** Change de phase et horodate le changement. */
	void SetPhase(EHPSiegePhase NewPhase, float Now);

	/** Envoie la créature au point suivant de son orbite autour de la cible. */
	void MoveAlongOrbit(AFGCreatureController* Controller, const FVector& OwnerLoc, const FVector& TargetLoc);

	/** Action Charge native du jeu portée par cette créature, ou nullptr si elle n'en a pas. */
	UFGCreatureActionCharge* GetChargeAction(AFGCreature* Creature, AFGCreatureController* Controller);

	/** Destination de marche (point B). */
	FVector MarchTarget = FVector::ZeroVector;
	bool bHasMarchTarget = false;

	/** Bâtiment actuellement pris pour cible (weak : peut être détruit à tout moment). */
	TWeakObjectPtr<AActor> CurrentTarget;

	/** Instant (temps de jeu) où la cible courante a été prise, pour mesurer l'enlisement. */
	float TargetAcquiredTime = 0.f;

	/** Dernier coup RÉUSSI sur la cible courante — c'est lui qui prouve qu'on progresse. */
	float LastHitOnTargetTime = 0.f;

	float LastRetargetTime = 0.f;

	/** Une cible abandonnée et jusqu'à quand on l'ignore. */
	struct FIgnoredTarget
	{
		TWeakObjectPtr<AActor> Building;
		float Until = 0.f;
	};

	TArray<FIgnoredTarget> IgnoredTargets;

	/** Le Behavior Tree a-t-il déjà été coupé ? (une seule fois). */
	bool bBrainStopped = false;

	/** Temps de jeu (s) du dernier coup, pour le rechargement. */
	float LastAttackTime = -1000.f;

	/** Dernière allure demandée, pour ne pas re-notifier le serveur à chaque boucle. */
	EMoveSpeed CurrentMoveSpeed = EMoveSpeed::MS_Undefined;

	/** Phase de combat courante et instant (temps de jeu) de son démarrage. */
	EHPSiegePhase Phase = EHPSiegePhase::Approach;
	float PhaseStartTime = 0.f;

	/** La charge a-t-elle déjà été lancée dans la phase Charge courante ? */
	bool bChargeStarted = false;

	/** Point visé par la charge en cours : figé au départ, pour une trajectoire RECTILIGNE. */
	FVector ChargeDestination = FVector::ZeroVector;

	/** La configuration de rotation a-t-elle déjà été appliquée ? (une seule fois) */
	bool bRotationConfigured = false;

	/** Sens de rotation de l'orbite, tiré au hasard par créature (varie le rendu d'une horde). */
	bool bOrbitClockwise = false;

	/** Action Charge du jeu, résolue une fois (weak : elle appartient à la créature). */
	TWeakObjectPtr<UFGCreatureActionCharge> CachedChargeAction;
	bool bChargeActionResolved = false;

	FTimerHandle SiegeTimerHandle;
};
