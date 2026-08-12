#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HP_TurretBench.generated.h"

class UStaticMeshComponent;

/**
 * Un socle de tourelle de banc : un acteur minimal, visible, armé par UHP_TurretComponent.
 *
 * PAS un AHP_BuildableTurret : spawner un manufacturer à la main (hors build gun) suppose recette,
 * hologramme et enregistrement au subsystem des buildables — trois occasions de crasher pour un
 * objet qui vit dix minutes. Le banc mesure le COMBAT (scan, LOS, tir), pas l'économie du
 * manufacturer, et le composant en mode interne (munitions infinies) a exactement le même chemin
 * de scan que la vraie tourelle. Mesh du rotor en guise de socle : provisoire et ASSUMÉ (#61).
 */
UCLASS()
class HOSTILEPLANET_API AHP_TurretStand : public AActor
{
	GENERATED_BODY()

public:
	AHP_TurretStand();

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> MeshComponent;
};

/**
 * LE BANC DE DÉFENSE (#81) : vagues sans fin contre un anneau de tourelles, en une commande.
 *
 * POURQUOI UN ACTEUR ET PAS UN SUBSYSTEM — le banc est un outil de mesure ponctuel : il naît à
 * `/turret bench`, meurt à `/turret bench off`, ne se sauvegarde pas, et il ne doit RIEN coûter
 * quand il n'existe pas. Un subsystem enregistré vivrait dans toutes les parties pour toujours.
 *
 * CE QU'IL FAIT, en boucle :
 *   1. pose T socles-tourelles en anneau autour du centre (le joueur au moment de la commande) ;
 *   2. fait naître une vague de créatures de banc (noai) en quatre poches autour de l'arène, et les
 *      pilote vers le centre en boids (la machinerie de #70/#76, réutilisée telle quelle) ;
 *   3. quand la vague est morte : écrit UNE ligne datée dans FactoryGame.log avec les deltas des
 *      compteurs (scan / los / fire, ms par frame, fps) — c'est la donnée brute de #81 ;
 *   4. recommence. En mode `ramp`, chaque vague grossit de RampStep, jusqu'à ce que la frame
 *      moyenne crève BudgetMs : le POINT DE RUPTURE s'écrit alors tout seul dans le log.
 *
 * La section `/hud turrets` montre l'état en direct ; le log garde l'historique dépouillable.
 *
 * ⚠️ LE BANC NE MESURE QUE CE QUI EXISTE. Les créatures sont `noai` pilotées en boids — pas de
 * controller, comme les assauts de la v0.3 — et les tourelles tirent en munitions infinies. On
 * mesure le combat, pas le réseau électrique ni l'économie munition/douille (natives au jeu).
 */
UCLASS()
class HOSTILEPLANET_API AHP_TurretBench : public AActor
{
	GENERATED_BODY()

public:
	AHP_TurretBench();

	/** Le banc en cours, ou null. Un seul à la fois : le second /turret bench remplace le premier. */
	static AHP_TurretBench* Get();

	/**
	 * Démarre un banc : T tourelles en anneau autour de `Center`, vagues de `WaveSize` créatures.
	 * `bRamp` : chaque vague grossit jusqu'à crever le budget de frame. Renvoie null si le director
	 * de faune est introuvable (le banc dépend de sa machinerie de spawn/boids).
	 *
	 * `bAssault` : au lieu de poches de créatures nues, chaque vague est un VRAI ASSAUT du director
	 * (`LaunchAssault`) parti à `AssaultDistM` mètres — c'est LUI qui décide des formes selon la
	 * distance (numérique → Visual → complète), comme en partie réelle. Deux modes, deux questions :
	 * les poches mesurent un COÛT contrôlé (on choisit ce que les mobs paient) ; l'assaut mesure CE
	 * QUE LE JEU LIVRERA (le mélange de formes du director, avec ses budgets et son hystérésis).
	 */
	static AHP_TurretBench* StartBench(UWorld* World, const FVector& Center, int32 TurretCount,
		int32 WaveSize, float InterWaveDelayS, bool bRamp, bool bAssault = false,
		float AssaultDistM = 150.f);

	/** Arrête tout : vagues, boids, socles, section HUD. Écrit le bilan dans le log. */
	void StopBench(const FString& Reason);

	/**
	 * L'AXE C DE #81 : la même bataille, JOUÉE EN PUR CALCUL — aucun acteur, aucune trace, aucune
	 * physique. T tourelles en anneau, M mobs qui convergent, tick de sim à SimHz, jusqu'à ce que
	 * tout soit mort ou que MaxSimSeconds s'écoule. Renvoie le rapport : temps réel consommé, coût
	 * par seconde simulée, issue du combat. C'est le chiffre qui dit si la résolution hors champ
	 * de #57 peut se permettre de « jouer » plutôt que de tirer aux dés.
	 */
	static FString RunNumericSim(int32 TurretCount, int32 MobCount, float MaxSimSeconds = 120.f,
		float SimHz = 2.f);

	/** Lignes d'état (HUD + /turret bench sans argument). */
	void GetStatusLines(TArray<FString>& OutLines) const;

	// --- Réglages (écrits par StartBench, modifiables à chaud si besoin) ----

	/** Rayon (cm) de l'anneau de tourelles autour du centre. */
	UPROPERTY(EditAnywhere, Category = "HostilePlanet|Bench")
	float RingRadius = 2000.f;

	/** Distance (cm) des poches de spawn des vagues. Assez près pour que le sol soit chargé (#70). */
	UPROPERTY(EditAnywhere, Category = "HostilePlanet|Bench")
	float SpawnDistance = 6000.f;

	/** Frame moyenne (ms) au-delà de laquelle le mode ramp déclare la rupture. 33.3 = 30 fps. */
	UPROPERTY(EditAnywhere, Category = "HostilePlanet|Bench")
	float BudgetMs = 33.3f;

	/** Accroissement de la vague en mode ramp. 0 = la taille de départ (la vague double, triple…). */
	UPROPERTY(EditAnywhere, Category = "HostilePlanet|Bench")
	int32 RampStep = 0;

	/** Coupe une vague qui s'éternise (mobs coincés) : on tue le reliquat et on la compte finie. */
	UPROPERTY(EditAnywhere, Category = "HostilePlanet|Bench")
	float WaveTimeoutS = 180.f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	/** Pose l'anneau de socles armés. Renvoie le nombre réellement posé (sol introuvable = sauté). */
	int32 SpawnTurretRing();

	/** Fait naître la vague suivante et relance le pilotage boids vers le centre. */
	void SpawnWave();

	/** La vague est finie (morte ou timeout) : ligne de log, ramp, et enchaînement. */
	void FinishWave(bool bTimedOut);

	/** Cadence lente du banc (2 Hz) : détection de fin de vague, timeout, rupture. */
	void BenchTick();

	/** Photographie des compteurs + frames, pour mesurer des deltas par vague et par fenêtre HUD. */
	struct FSnapshot
	{
		double ScanSec = 0.0, LosSec = 0.0, FireSec = 0.0;
		/** Ciblage partagé (#107) : construction de l'index, et requêtes des tourelles dedans. */
		double IndexSec = 0.0, QuerySec = 0.0;
		int32 Candidates = 0;
		uint64 Shots = 0;
		uint64 Frames = 0;
		double WorldTime = 0.0;
	};
	FSnapshot TakeSnapshot() const;

	/** Formate « scan=X ms/f (los=Y) fire=Z ms/f | frame=W ms (N fps) » entre deux photos. */
	static FString FormatDelta(const FSnapshot& From, const FSnapshot& To);

	FVector Center = FVector::ZeroVector;
	int32 TurretCount = 0;
	int32 WaveSize = 0;
	int32 CurrentWave = 0;   // n° de la vague en cours (1-based), 0 = pas encore lancée
	float InterWaveDelay = 3.f;
	bool bRampMode = false;

	/**
	 * Créatures hostiles déjà chargées AVANT la première vague. La fin de vague se juge contre ce
	 * plancher, pas contre zéro : la faune ambiante de la zone compte dans CountHostileCreatures,
	 * et attendre zéro rendait la vague infinissable (observé le 2026-08-09 : 7 sessions, aucune
	 * ligne de vague — toutes arrêtées à la main).
	 */
	int32 AmbientBaseline = 0;

	/** Vivants au dernier BenchTick (cache : le HUD ne doit pas payer un CountHostileCreatures/frame). */
	int32 AliveCache = -1;

	/** Compte de frames rendues depuis BeginPlay (le tick par frame ne fait que ça, et la fenêtre HUD). */
	uint64 FrameCount = 0;

	/** Début de la vague en cours : photo des compteurs + horloge, pour la ligne de log. */
	FSnapshot WaveStart;

	/** Fenêtre glissante ~1 s pour la section HUD (rafraîchie par le tick par frame). */
	FSnapshot WindowStart;
	FString WindowLine;

	/** Mode assaut : les vagues passent par LaunchAssault, le director gère les formes. */
	bool bAssaultMode = false;

	/** Distance de départ (cm) des assauts en mode assaut. 150 m par défaut : le groupe démarre en
	 *  Visual (fenêtre 100-250 m) et se complète en approchant — le mélange réel du director. */
	float AssaultDistanceCm = 15000.f;

	float NextWaveAt = 0.f;  // temps monde du prochain SpawnWave (0 = vague en cours)
	float WaveDeadline = 0.f;

	/**
	 * Mesure PÉRIODIQUE pendant le combat (10 s), en plus de la ligne de fin de vague : une session
	 * arrêtée à la main doit quand même avoir livré ses chiffres — c'est exactement ce qui a manqué
	 * à la première nuit de mesures.
	 */
	FSnapshot PeriodicStart;
	float NextPeriodicLogAt = 0.f;

	// --- Export CSV, 1 ligne/seconde (#81/#83) ------------------------------
	// Le log raconte ; le CSV se DÉPOUILLE : formes, tirs, kills, et la ventilation complète de la
	// frame (tourelles / director / boids / résidu moteur), seconde par seconde, dans un tableur.
	// C'est lui qui départage « les boids coûtent » de « le CharacterMovementComponent coûte » :
	// boids_ms est mesuré, dirtick_ms le contient, et tout ce que la frame paie AU-DELÀ est le
	// moteur qui déplace/rend les acteurs — le résidu.

	/** Écrit l'en-tête et loggue le chemin. Appelé par StartBench. */
	void OpenCsv();

	/** Une ligne : deltas de la dernière seconde. Appelée depuis Tick à 1 Hz. */
	void WriteCsvRow();

	FString CsvPath;
	FSnapshot CsvLast;
	double CsvLastDirTickSec = 0.0;
	double CsvLastSteerSec = 0.0;
	double CsvLastBoidsSec = 0.0;
	// Ventilation du director (enquête dirtick 2026-08-12) : spawnq et corpses vivent DANS dirtick,
	// window/sync/growth sont sur timers donc HORS dirtick — sans eux le CSV sous-estimait le
	// director entier.
	double CsvLastSpawnQueueSec = 0.0;
	double CsvLastCorpseSec = 0.0;
	double CsvLastWindowSec = 0.0;
	double CsvLastSyncSec = 0.0;
	double CsvLastGrowthSec = 0.0;
	uint64 CsvLastBoidsAgents = 0;
	int32 CsvLastKills = 0;
	double CsvStartTime = 0.0;
	double NextCsvAt = 0.0;

	UPROPERTY()
	TArray<TObjectPtr<AHP_TurretStand>> Stands;

	FTimerHandle BenchTimerHandle;

	static TWeakObjectPtr<AHP_TurretBench> ActiveBench;
};
