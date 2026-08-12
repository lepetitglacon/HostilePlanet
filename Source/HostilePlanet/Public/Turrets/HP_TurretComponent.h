#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Turrets/HP_TargetingSubsystem.h" // FHP_TargetHandle : la cible, avec ou sans acteur
#include "HP_TurretComponent.generated.h"

class AFGCreature;
class UFGInventoryComponent;
class UFGItemDescriptor;
class USceneComponent;
class UStaticMeshComponent;

/** Diffusé à chaque tir qui touche (pour futurs feedbacks : munitions, score, VFX). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FHPOnTurretFired, AActor*, Turret, AFGCreature*, Target);

/**
 * Transforme un bâtiment existant en tourelle de défense (boucle tourelles, étape 1).
 *
 * Symétrique de UHP_BuildingHealthComponent : attaché EN CODE (FindOrAdd) à n'importe quel
 * AFGBuildable déjà posé, donc AUCUN asset, AUCUN éditeur. Pas de nouveau buildable tant que la
 * mécanique n'est pas prouvée — un vrai bâtiment constructible exige BP + descriptor + recipe +
 * schematic, c'est l'étape 3.
 *
 * Boucle : toutes les FireInterval secondes, on cherche l'AFGCreature vivante la plus proche dans
 * Range, on vérifie la ligne de vue depuis le haut du bâtiment, et on lui applique Damage.
 *
 * TIR HITSCAN, pas de projectile : AFGProjectile est presque intégralement EditDefaultsOnly (mesh,
 * mouvement, cluster, homing) et suppose donc un Blueprint configuré. Pour régler portée/cadence/
 * dégâts, un tir instantané se comporte pareil et coûte zéro asset. Le projectile visible est un
 * problème de feedback, à traiter quand l'équilibrage est bon (étape 2).
 *
 * DÉGÂTS : contrairement aux bâtiments (aucun HP natif, d'où notre composant maison), les créatures
 * ont déjà la vraie santé du jeu — on tape donc dans UFGHealthComponent directement.
 *
 * Autorité serveur uniquement (comme le siège) : la boucle ne tourne pas côté client.
 */
UCLASS(ClassGroup = (HostilePlanet), meta = (BlueprintSpawnableComponent))
class HOSTILEPLANET_API UHP_TurretComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHP_TurretComponent();

	/** Récupère la tourelle du bâtiment, en la créant/attachant en code si absente. */
	static UHP_TurretComponent* FindOrAdd(AActor* Building);

	/** Retire la tourelle d'un bâtiment. Renvoie true s'il y en avait une. */
	static bool RemoveFrom(AActor* Building);

	/** Toutes les tourelles actives du monde (cheats /turret stats et /turret set). */
	static TArray<UHP_TurretComponent*> GetAllTurrets();

	// --- Réglages par modèle de tourelle (défauts posés sur la coquille BP) -
	// EditDefaultsOnly (et non EditAnywhere) : ces valeurs définissent un MODÈLE de tourelle et se
	// règlent sur la coquille Blueprint enfant de AHP_BuildableTurret — pas tourelle par tourelle.
	// C'est ce qui fait le pattern « une base C++ + N variantes = jeux de params ». Le cheat /turret
	// les écrit toujours à l'exécution (write C++, indépendant du spécificateur d'édition).

	/** Portée d'acquisition (cm). 3000 = 30 m, ordre de grandeur d'un mineur. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	float Range = 3000.f;

	/** Dégâts par tir, appliqués à la santé native de la créature. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	float Damage = 10.f;

	/** Secondes entre deux tirs. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	float FireInterval = 0.5f;

	/**
	 * La stratégie de ciblage de CE modèle (#111) : poids de score, priorités et exclusions par
	 * espèce. Même logique que Range/Damage — un jeu de valeurs par coquille BP, c'est ce qui fera
	 * les tourelles spécialisées (#93) sans réécrire une ligne.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	FHP_TargetingPolicy TargetingPolicy;

	/** Trait de debug du tir. OFF par défaut : le vrai projectile visible l'a remplacé. Réactivable à
	 *  chaud avec /turret set debug 1 pour visualiser la ligne de visée. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	bool bDrawDebug = false;

	/** Durée d'affichage (s) du trait de tir. Court : c'est un tracer, pas un laser continu. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	float TracerDuration = 0.15f;

	/** Épaisseur du trait de tir. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	float TracerThickness = 3.f;

	/** Change la cadence et relance le timer (sinon le nouveau réglage n'est pris qu'au tir suivant). */
	void SetFireInterval(float NewInterval);

	// --- Visée : pièces mobiles (yaw + pitch) -------------------------------
	// Ces composants appartiennent au bâtiment-tourelle (AHP_BuildableTurret) et lui sont passés au
	// BeginPlay via SetAimingParts. S'ils sont NULS (cheat /turret sur un bâtiment quelconque, sans
	// tête ni canon), la tourelle ne pivote pas et tire tout de suite : le comportement d'origine est
	// préservé. La visée est un rendu LOCAL (elle tourne sur serveur ET clients) ; seul le TIR reste
	// serveur. Elle ne se réplique donc pas via un champ réseau, chaque instance oriente son mesh.

	/** Tête pivotant autour de Z (direction). Null = tourelle sans pièces mobiles. */
	UPROPERTY()
	TObjectPtr<USceneComponent> YawComponent;

	/** Canon basculant autour de Y (élévation), enfant du yaw. Porte le socket "Muzzle". */
	UPROPERTY()
	TObjectPtr<USceneComponent> PitchComponent;

	/** Vitesse de rotation (deg/s) commune au yaw et au pitch. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	float TraverseSpeed = 150.f;

	/** Écart d'alignement (deg) sous lequel la tourelle est considérée « en joue » et peut tirer. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	float AimTolerance = 8.f;

	/** Élévation max/min du canon (deg) : bornes du pitch pour éviter qu'il traverse la base. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	float MaxPitch = 60.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	float MinPitch = -10.f;

	/** Branche les pièces mobiles et active le tick de visée. Appelé par AHP_BuildableTurret::BeginPlay. */
	void SetAimingParts(USceneComponent* Yaw, USceneComponent* Pitch);

	// --- Chargeur de munitions : translation en boucle ----------------------
	// Pas de skeletal mesh ni d'Anim Blueprint dans ce mod (règle du skill Blender) : le chargeur est
	// un Static Mesh Component de plus (tag hp.feed, enfant de la tête), qu'on translate à la main au
	// tick, exactement comme SlewTowards oriente yaw/pitch à la main. Piloté par la progression de
	// fabrication native du manufacturer (déjà répliquée pour la barre de rechargement du widget) :
	// pas de nouveau timer, synchro automatique avec le vrai cycle de tir.

	/** Chargeur (tag hp.feed). Null = tourelle sans pièce de chargement (cheat sur bâtiment quelconque). */
	UPROPERTY()
	TObjectPtr<USceneComponent> FeedComponent;

	/** Direction de translation de la bande, dans le repère LOCAL du composant (cf. FEED_AXIS du script
	 *  Blender -- v3 : verticale, la bande longe le socle jusqu'au canon). Normalisée avant usage. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	FVector FeedLocalAxis = FVector(0.f, 0.f, 1.f);

	/** Débattement de la bande (cm) sur un cycle complet = un maillon (cf. FEED_LINK_GAP du script
	 *  Blender, en mètres donc FeedTravel = FEED_LINK_GAP * 100). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	float FeedTravel = 13.f;

	/** Branche le chargeur et capture sa position de repos (modélisée dans Blender). Appelé par
	 *  AHP_BuildableTurret::BeginPlay ; `Feed` peut être null (mesh sans pièce de chargeur). */
	void SetFeedPart(USceneComponent* Feed);

	// --- Pilotage du tir : interne (cheat) ou externe (tourelle-machine) -----
	// Deux modes cohabitent :
	//  - INTERNE (défaut, cheat /turret sur un bâtiment quelconque) : le composant tire sur son propre
	//    timer, en munitions infinies.
	//  - EXTERNE (la vraie AHP_BuildableTurret, un manufacturer) : le composant NE lance PAS son timer ;
	//    c'est le cycle de production de la machine qui appelle FireAtCurrentTarget() à chaque tir, et
	//    la présence d'une cible (HasTargetInRange) gate la production. L'économie munition/douille
	//    est alors gérée nativement par le manufacturer, pas ici.

	/** true = tir piloté par la machine (manufacturer). Posé par AHP_BuildableTurret au constructeur. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet|Turret")
	bool bExternalFireControl = false;

	/** Une cible vivante est-elle à portée avec ligne de vue ? (SANS exiger l'alignement.) Sert la GATE
	 *  de production ET le tir : on tire dès qu'une cible est là, le canon pivote pour l'esthétique. */
	bool HasTargetInRange() const;

	/** Classe du projectile tiré. Par défaut : le projectile à tête chercheuse du fusil
	 *  (BP_CartridgeSmartProjectile) — il se guide vers la cible, d'où l'inutilité de l'alignement.
	 *  Résolue au constructeur ; réglable par modèle sur la coquille BP. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet|Turret")
	TSubclassOf<class AFGProjectile> ProjectileClass;

	/** Vitesse initiale du projectile (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Turret")
	float ProjectileSpeed = 15000.f;

	/** Applique un tir (dégâts + tracer) sur la cible visée. Appelé par la machine à chaque cycle
	 *  produit. Ne touche à AUCUN inventaire (le manufacturer s'en charge). */
	void FireAtCurrentTarget();

	/** Avancement du rechargement : 0 (vient de tirer) → 1 (prêt à tirer). Legacy (mode interne). */
	float GetReloadFraction() const;

	/** Point d'où part le tir : le haut du bâtiment, calculé depuis ses bounds (pas de socket requis). */
	FVector GetMuzzleLocation() const;

	/** Ligne d'état pour /turret stats. */
	FString GetDebugLine() const;

	UPROPERTY(BlueprintAssignable, Category = "HostilePlanet")
	FHPOnTurretFired OnTurretFired;

	/** Nombre de créatures tuées par cette tourelle (observabilité du cheat). */
	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet")
	int32 Kills = 0;

	// --- Compteurs de banc (#81) : où passe le temps des tourelles ----------
	// Agrégés sur TOUTES les tourelles du monde (statics) parce que la question du benchmark est
	// globale — « que coûte LA défense » — pas locale à une tourelle. Trois postes :
	//   Scan = AcquireTarget entier (itération sur les créatures, SES traces de LOS incluses) ;
	//   Los  = les traces de ligne de vue seules (sous-ensemble de Scan, + la gate HasTargetInRange) ;
	//   Fire = DoFireAt (dégâts + spawn du projectile).
	// `Scan - Los` isole donc l'itération pure : c'est LE chiffre qui décide, dans #54, entre
	// « une requête partagée suffit » et « il faut une grille spatiale / couverture pour les LOS ».
	//
	// Toujours actifs, pas seulement en mode banc : deux FPlatformTime::Seconds par scan sont
	// invisibles à côté du scan lui-même, et un compteur qui n'existe qu'au banc ne peut pas
	// répondre à « et en partie normale, ça coûte quoi ? ».

	struct FBenchCounters
	{
		double ScanSec = 0.0;  // cumul AcquireTarget (LOS incluses)
		double LosSec = 0.0;   // cumul HasLineOfSight
		double FireSec = 0.0;  // cumul DoFireAt
		uint64 ScanCalls = 0;
		uint64 LosCalls = 0;
		uint64 Shots = 0;
	};

	/** Totaux cumulés depuis le dernier reset. Le banc échantillonne des DELTAS, jamais le total. */
	static const FBenchCounters& GetBenchCounters() { return BenchCounters; }

	static void ResetBenchCounters() { BenchCounters = FBenchCounters(); }

	/**
	 * Écrase les réglages ci-dessus avec ceux de la config du mod (menu Mods /
	 * FactoryGame/Configs/HostilePlanet.cfg).
	 *
	 * Appelée une seule fois, au BeginPlay. La config est la valeur de DÉPART, pas la vérité
	 * permanente : les commandes de chat continuent d'écrire directement dans les UPROPERTY, et
	 * ces overrides runtime ne sont pas persistés. Voir docs/plan_config_mod.md.
	 */
	void ApplyConfig();
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	/** Callback du timer (mode interne) : acquiert une cible et tire si elle est visible. */
	void FireTick();

	/** Applique dégâts + projectile + comptage à `Target`. Cœur partagé du tir (interne ET externe). */
	void DoFireAt(AFGCreature* Target);

	/**
	 * Le tir sur une cible sans corps (#110) : dégâts au record du director, pas de projectile.
	 * Par VALEUR : un kill libère `AimHandle`, et l'appelant passe justement `AimHandle` — une
	 * référence serait invalidée sous nos pieds au milieu de la fonction.
	 */
	void DoFireAtNumeric(FHP_TargetHandle Target);

	/**
	 * LE GARDIEN DE LA CIBLE (#111) — target until death.
	 *
	 * Valide la cible courante (vivante, à portée, vue — avec le délai de grâce `LosLostGraceS`
	 * pour un simple poteau qui passe) et ne rescore QUE si elle est perdue : mort, sortie de
	 * portée, disparition de l'index, grâce expirée. Une tourelle qui change d'avis à chaque mob
	 * un mètre plus proche abandonne ses cibles entamées — c'est du DPS jeté.
	 *
	 * C'est aussi lui qui tient la réservation : libération à la perte, claim à l'acquisition.
	 */
	void RefreshAimTarget();

	/** Libère la réservation et oublie la cible. L'UNIQUE porte de sortie d'une poursuite. */
	void ReleaseCurrentTarget();

	/** Lance un projectile visible du canon vers `Target` (cosmétique + tête chercheuse). */
	void SpawnProjectileAt(const FVector& From, AFGCreature* Target);

	/** true si la tourelle possède une tête + un canon à orienter. */
	bool HasMovingParts() const { return YawComponent && PitchComponent; }

	/** Progression du cycle de fabrication en cours (0..1), lue sur le bâtiment-usine s'il en est un.
	 *  0 si le propriétaire n'est pas une factory (cheat /turret sur un bâtiment quelconque). */
	float GetOwnerProductionProgress() const;

	/** Position de repos du chargeur (capturée à SetFeedPart, celle modélisée dans Blender). */
	FVector FeedRestLocation = FVector::ZeroVector;

	/** Yaw/pitch (deg, repère de l'acteur) pour pointer `WorldTarget`. */
	void ComputeAimAngles(const FVector& WorldTarget, float& OutYaw, float& OutPitch) const;

	/** Oriente progressivement yaw + canon vers `WorldTarget` (TraverseSpeed * DeltaTime). */
	void SlewTowards(const FVector& WorldTarget, float DeltaTime);

	/** La tourelle est-elle assez alignée sur `WorldTarget` pour tirer ? (toujours vrai sans pièces mobiles) */
	bool IsAimedAt(const FVector& WorldTarget) const;

	/**
	 * Cible actuellement suivie par la visée, ré-acquise à intervalle (pas 60 fois/s).
	 *
	 * `AimHandle` est la vérité — elle peut désigner un record sans acteur (#110). `AimTarget` n'en
	 * est que le miroir « acteur », gardé pour tout ce qui exige une créature du monde (VFX, gate,
	 * délégué de tir) et null quand la cible n'a pas de corps.
	 */
	FHP_TargetHandle AimHandle;
	TWeakObjectPtr<AFGCreature> AimTarget;

	/** Temps monde où la ligne de vue sur la cible courante a été perdue. < 0 = vue dégagée. */
	float LosLostSince = -1.f;
	float ReacquireCooldown = 0.f;

	/** Temps monde du dernier tir effectif, base de calcul de GetReloadFraction. */
	float LastFireTime = -1000.f;

	/**
	 * LA cible : la plus proche à portée, acteur visible OU record numérique. false si aucune.
	 *
	 * Depuis #107 les candidats viennent de `AHP_TargetingSubsystem` (une requête sur l'index
	 * partagé au lieu d'un parcours du monde par tourelle) ; depuis #110 ils peuvent n'avoir aucun
	 * acteur — c'est ce qui permet à une tourelle hors champ de tirer sur autre chose que du vide.
	 */
	bool AcquireTargetHandle(FHP_TargetHandle& OutTarget) const;

	/** Le même, restreint aux créatures du monde, pour les appelants qui exigent un acteur. */
	AFGCreature* AcquireTarget() const;

	/** L'ancien chemin (parcours complet du monde), filet de sécurité si le ciblage partagé manque. */
	AFGCreature* AcquireTargetByWorldScan() const;

	/** Le tir est-il dégagé jusqu'à la créature ? */
	bool HasLineOfSight(const FVector& From, const AFGCreature* Target) const;

	/** Trait de tir visible EN JEU (via le line batcher, pas DrawDebugLine — voir le .cpp). */
	void DrawTracer(const FVector& From, const FVector& To, const FLinearColor& Color) const;

	/** Démarre le timer de tir (idempotent). */
	void StartFiring();

	FTimerHandle FireTimerHandle;

	/** Registre des tourelles vivantes, alimenté au BeginPlay (weak : pas de GC forcé). */
	static TArray<TWeakObjectPtr<UHP_TurretComponent>> ActiveTurrets;

	/** Compteurs de banc (voir GetBenchCounters). Écrits uniquement sur le game thread. */
	static FBenchCounters BenchCounters;
};
