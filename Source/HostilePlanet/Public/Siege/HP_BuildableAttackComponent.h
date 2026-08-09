#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Creature/FGCreature.h" // EMoveSpeed (vitesses réglées sur la créature)
#include "HP_BuildableAttackComponent.generated.h"

class AFGCreatureController;

/**
 * CE QUI NE DÉPEND PAS DE LA FAÇON DE FRAPPER (#78, étape 8 du plan director) : choix de la cible,
 * priorité, re-ciblage, abandon, application des dégâts, cycle de vie, controller. Les sous-classes
 * ne définissent que l'APPROCHE et la FRAPPE (`UpdateCombat`) — un hog tourne et charge, un
 * cracheur restera à distance, un volant plongera.
 *
 * ⚠️ `GetTargetPriority` vit ICI, sur l'abstraite : c'est ce qui garantit qu'une attaque en champ
 * et une résolution abstraite hors champ (`AHP_FaunaDirector::FindAbstractTarget`) visent les
 * mêmes bâtiments. Réécrire un tri « équivalent » ailleurs serait la façon la plus sûre de faire
 * diverger les deux modes (#50).
 *
 * La séquence « bâtiments d'abord, joueur ensuite » sort du cycle de vie : notre logique tant
 * qu'il reste une cible, puis `ReleaseToVanillaAI` réveille le BT du controller D'ORIGINE — jamais
 * de controller neuf, les `UFGAction` de la créature ne survivent pas à un remplacement.
 */
UCLASS(Abstract)
class HOSTILEPLANET_API UHP_BuildableAttackComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	/** Destination de marche (point B). À appeler avant RegisterComponent. */
	void SetMarchTarget(const FVector& InTarget);

	/** Destination de marche courante. */
	FVector GetMarchTarget() const { return MarchTarget; }

	/**
	 * Initialise les `UFGAction` encore vierges d'une créature sur son controller.
	 *
	 * Ne sert qu'à la PREMIÈRE possession : les actions gardent un weak vers le controller qui
	 * les a initialisées, et le jeu — comme nous — ne ré-initialise JAMAIS (`HasBeenInitialized`).
	 * C'est pour ça qu'un controller ne se remplace pas du vivant de sa créature (crashes AIModule
	 * du 2026-08-08 et 2026-08-09) : plus personne ne détruit ni brain ni controller hors mort.
	 */
	static void ReinitializeCreatureActions(class AFGCreature* Creature, AController* Controller);

	/**
	 * Priorité de cible : plus petit = attaqué en premier, -1 = jamais attaqué (#47).
	 * Production d'abord, générateurs ensuite, jamais les convoyeurs ni le HUB — voir le corps
	 * pour le POURQUOI de chaque rang.
	 */
	static int32 GetTargetPriority(const AActor* Building);

	/** Résumé lisible de l'état de combat (cheat de debug). */
	virtual FString GetDebugStatus();

	// --- Réglages génériques (voir les corps pour les raisons des valeurs) ---

	/** Intervalle (s) de la boucle de décision. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float UpdateInterval = 0.5f;

	/** Rayon d'acceptation (cm) des ordres de déplacement. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float AcceptanceRadius = 200.f;

	/** Rayon (cm) de recherche d'une cible, 0 = illimité (défaut). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float TargetSearchRadius = 0.f;

	/** Distance (cm) à la destination sous laquelle on considère être arrivé. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float ReachedRadius = 600.f;

	/** Distance (cm) à la SURFACE du bâtiment sous laquelle le coup porte. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float AttackRange = 250.f;

	/** Dégâts par coup (barème 2026-08-08 : 100 = 15 coups par machine de phase 1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float AttackDamage = 100.f;

	/** Délai (s) entre deux coups (rechargement). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float AttackInterval = 1.5f;

	/** Oriente le modèle dans sa direction de déplacement (sinon il se déplace en crabe). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	bool bOrientToMovement = true;

	/** Vitesse de rotation (°/s) pendant l'attaque (le jeu monte à 360 en combat). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float SiegeRotationRate = 360.f;

	/** Période (s) de remise en question de la cible. 0 = jamais. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Ciblage")
	float RetargetInterval = 4.f;

	/** On ne change de cible que pour NETTEMENT mieux (fraction de la distance actuelle). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Ciblage")
	float RetargetImprovement = 0.6f;

	/** Délai (s) sans coup réussi au bout duquel on abandonne la cible. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Ciblage")
	float GiveUpTimeout = 15.f;

	/** Durée (s) pendant laquelle une cible abandonnée est ignorée. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Ciblage")
	float GiveUpCooldown = 60.f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 * LA COUTURE ENTRE BASE ET SOUS-CLASSE : pilote l'approche et la frappe une fois la cible
	 * choisie par la base. Le coup au contact, lui, est DÉJÀ porté par la boucle générique —
	 * cette fonction ne fait que la chorégraphie du déplacement.
	 */
	virtual void UpdateCombat(AFGCreature* Creature, AFGCreatureController* Controller, AActor* Target, const FVector& OwnerLoc, float Now)
		PURE_VIRTUAL(UHP_BuildableAttackComponent::UpdateCombat, );

	/** La cible vient de changer (prise, cassée, abandonnée) : la sous-classe remet son état à zéro. */
	virtual void OnTargetChanged(float Now) {}

	/** Arrête la boucle. Les sous-classes annulent ici ce qu'elles ont lancé (charge...). */
	virtual void StopAttackLoop();

	/** Boucle : cible un bâtiment et le tape, sinon avance vers la destination. */
	void UpdateAttack();

	/** Branché sur UFGHealthComponent::DeathDelegate : coupe tout dès que la créature meurt. */
	UFUNCTION()
	void OnCreatureDied(AActor* DeadActor);

	/** Rend la main à l'IA vanilla : controller NEUF (le brain de celui-ci est mort) + retrait. */
	void ReleaseToVanillaAI(class AFGCreatureController* Controller);

	AActor* FindNearestBuildingWithin(float MaxRange) const;

	/**
	 * Existe-t-il un chemin navmesh complet jusqu'à ce bâtiment ?
	 *
	 * C'est la règle qui décide de ce qu'une créature TERRESTRE peut menacer. Une base surélevée ou
	 * une plateforme flottante n'est donc plus attaquée du tout — assumé (#79) : l'altitude sera
	 * l'affaire des créatures volantes, dans un jalon ultérieur.
	 */
	bool IsReachable(const AActor* Building) const;

	/** Le joueur le plus proche s'il est à portée de ruée ET atteignable, sinon nullptr. */
	class AFGCharacterPlayer* FindReachablePlayerNearby() const;

	/** Poste la créature au pied de la base inaccessible et l'y maintient. */
	void UpdateSiegeHold(class AFGCreature* Creature, class AFGCreatureController* Controller, const FVector& OwnerLoc);

	/**
	 * Combien de temps (s) une cible jugée injoignable reste écartée.
	 *
	 * Plus long que le cooldown d'abandon ordinaire : une cible hors navmesh ne le redevient pas
	 * toute seule, sauf si le joueur construit une rampe. Inutile de repayer une requête de chemin
	 * pour elle toutes les cinq secondes.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Siege")
	float UnreachableCooldown = 30.f;

	// --- Siège : quand rien n'est atteignable (#79) --------------------------

	/**
	 * LE SIÈGE. Il faut distinguer deux « plus de cible », que le code confondait :
	 *
	 *   - **tout est détruit** — l'assaut a réussi, la créature rend la main au jeu, qui sait
	 *     chasser, errer et rentrer. C'est le comportement d'origine, il est bon.
	 *   - **tout est hors d'atteinte** — base surélevée, plateforme flottante. Rendre la main ici
	 *     serait un contresens : l'IA vanilla ramènerait la créature chez elle, et le joueur perché
	 *     verrait sa horde repartir toute seule.
	 *
	 * Dans le second cas la créature se poste au pied de la base et **attend**. Construire en
	 * hauteur ne protège plus : ça assiège. On est intouchable et coincé, et le prix se paie en
	 * redescendant.
	 */
	bool bSiegeHolding = false;

	/** Point navmesh le plus proche de la cible injoignable : le pied de la base. */
	FVector SiegeHoldPoint = FVector::ZeroVector;

	/**
	 * Distance (cm) à laquelle un joueur redescendu déclenche la ruée.
	 *
	 * À ce moment-là on rend la main au jeu : le siège a fini son office, et l'IA vanilla sait
	 * chasser un joueur bien mieux que notre pilotage, qui ne sait taper que des bâtiments.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Siege")
	float SiegePlayerTriggerRadius = 2500.f;

	/** Distance à la SURFACE du bâtiment (boîte englobante), repli sur le centre. */
	static float GetDistanceToTarget(const AActor* Target, const FVector& From);

	bool IsIgnored(const AActor* Building) const;

	void GiveUpOnTarget(float Now);

	/** Un bâtiment est-il une cible valable ? (vivant, pas un nid, intégrité > 0). */
	static bool IsValidTarget(AActor* Building);

	/** Récupère le controller IA, en le spawnant si besoin — et TUE son brain (anti-aggro). */
	AFGCreatureController* EnsureController();

	/** Applique une allure via l'API du jeu (jamais MaxWalkSpeed à la main). */
	void ApplyMoveSpeed(AFGCreature* Creature, EMoveSpeed DesiredSpeed);

	// --- État partagé avec les sous-classes ---

	FVector MarchTarget = FVector::ZeroVector;
	bool bHasMarchTarget = false;

	/** Bâtiment actuellement pris pour cible (weak : peut être détruit à tout moment). */
	TWeakObjectPtr<AActor> CurrentTarget;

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

	/** Le Behavior Tree est-il sous notre coupe ? (stoppé + perception éteinte — jamais détruit). */
	bool bBrainStopped = false;

	/** Temps de jeu (s) du dernier coup, pour le rechargement. */
	float LastAttackTime = -1000.f;

	/** Dernière allure demandée, pour ne pas re-notifier le serveur à chaque boucle. */
	EMoveSpeed CurrentMoveSpeed = EMoveSpeed::MS_Undefined;

	/** La configuration de rotation a-t-elle déjà été appliquée ? (une seule fois) */
	bool bRotationConfigured = false;

	FTimerHandle AttackTimerHandle;
};
