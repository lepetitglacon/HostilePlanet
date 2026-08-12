#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "HP_TargetingSubsystem.generated.h"

class AFGCreature;
class UHP_TurretComponent;

/**
 * UNE CIBLE POSSIBLE, quelle que soit sa nature.
 *
 * Un mob près du joueur est un acteur ; loin de lui, c'est une ligne de tableau du director
 * (`FHP_MobRecord`, forme `Numeric`) sans acteur ni collision. Une tourelle doit pouvoir viser les
 * deux — sinon une tourelle éloignée ne tire sur rien. D'où cette poignée : elle porte de quoi
 * scorer (position), de quoi frapper (l'acteur OU l'identifiant du record), et rien d'autre.
 *
 * ⚠️ AU LOT 2 (#107), seules les cibles-ACTEURS sont indexées : `MobId` reste à 0 et `GroupKey`
 * vide. Les records numériques entrent au lot 5 (#110), qui est exactement là pour ça. La forme de
 * la structure est posée dès maintenant pour que ce lot-là n'ait rien à retoucher chez les
 * appelants.
 */
USTRUCT()
struct FHP_TargetHandle
{
	GENERATED_BODY()

	/** Renseigné pour les formes Visual / Instantiated / Vanilla. Null pour un mob purement numérique. */
	UPROPERTY()
	TWeakObjectPtr<AFGCreature> Actor;

	/** Identité du record côté director. 0 = cible sans record (lot 2, ou créature hors director). */
	UPROPERTY()
	uint64 MobId = 0;

	/** Groupe d'appartenance, pour retrouver le record sans le chercher. */
	UPROPERTY()
	FName GroupKey;

	/**
	 * Index dans la table d'espèces du director — ce sur quoi une politique de ciblage (#111)
	 * priorise ou ignore. Résolu à l'indexation : par le record pour un mob numérique, par la
	 * classe (cache du director) pour un acteur. 0 = hog, y compris pour une classe inconnue.
	 */
	UPROPERTY()
	uint8 SpeciesIndex = 0;

	/**
	 * Position résolue AU MOMENT DE L'INDEXATION, pas à la lecture.
	 *
	 * C'est le « gather » du gather → compute → apply : on copie les positions une fois, puis on
	 * score sur la copie. Redemander `GetActorLocation()` à chaque comparaison remettrait un accès
	 * UObject dans la boucle chaude, ce que l'index est justement là pour supprimer.
	 */
	UPROPERTY()
	FVector Location = FVector::ZeroVector;

	bool IsValidTarget() const { return Actor.IsValid() || MobId != 0; }
};

/**
 * LA STRATÉGIE DE CIBLAGE D'UN MODÈLE DE TOURELLE (#111) — une donnée, pas du code.
 *
 * Portée par `UHP_TurretComponent` (défauts de classe ou du Blueprint-coquille) : c'est LE point de
 * configuration par modèle, et ça couvre aussi les tourelles de cheat qui n'ont pas de descriptor.
 * Quand les rôles de créature arriveront (#90, #91), une tourelle anti-aérienne sera : ce struct
 * avec `SpeciesIgnored` = tout sauf les volants. #93 remplit des valeurs, ne réécrit rien.
 *
 * Le score d'un candidat : `(WeightProximity × proximité + WeightLowHealth × PV manquants) ×
 * multiplicateur d'espèce`. Chaque terme est normalisé 0..1. Pas de poids « progression vers les
 * bâtiments » tant qu'aucun signal de menace ne l'alimente — un réglage mort qui ne fait rien est
 * pire que pas de réglage.
 */
USTRUCT(BlueprintType)
struct FHP_TargetingPolicy
{
	GENERATED_BODY()

	/** Poids du terme « proche > loin » (1 − distance/portée). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Targeting")
	float WeightProximity = 1.f;

	/** Poids du terme « achever plutôt qu'entamer » (1 − PV/PVmax). Acteurs seulement : on ne lit pas les PV d'un record à chaque scan. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Targeting")
	float WeightLowHealth = 0.f;

	/** Multiplicateur de score par index d'espèce. Absent = 1. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Targeting")
	TMap<uint8, float> SpeciesPriority;

	/** Espèces que ce modèle de tourelle refuse de viser, même seul face à elles. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Targeting")
	TSet<uint8> SpeciesIgnored;
};

/**
 * Réglages du ciblage, tous surchargeables à chaud par `/turret targeting set`.
 *
 * Regroupés dans une struct plutôt qu'éparpillés en UPROPERTY : la commande de banc doit pouvoir
 * les lister, les afficher et les remettre à zéro d'un bloc, et le lot 2 (#107) en passera la
 * moitié à l'indexeur d'un seul argument.
 */
USTRUCT()
struct FHP_TargetingSettings
{
	GENERATED_BODY()

	/** Fréquence de reconstruction de l'index et de rescoring (Hz). Rien à voir avec la cadence de tir. */
	UPROPERTY()
	float TargetingTickHz = 5.f;

	/**
	 * Maille du hachage spatial des candidats (cm). ~50 m par défaut, soit un peu plus que la portée
	 * d'une tourelle (3000 cm) : une requête touche 2×2 cellules, rarement 3×3.
	 *
	 * ⚠️ CE N'EST PAS la maille de la grille de menace (100 m, `FHP_ThreatGrid::CellSizeCm`), qui
	 * reste celle du registre de défense ci-dessous. Deux index, deux usages : celui-ci sert à
	 * trouver des mobs, l'autre à savoir qui défend une zone.
	 */
	UPROPERTY()
	float IndexCellSizeCm = 5000.f;

	/** Plafond global de traces de ligne de vue par frame, toutes tourelles confondues (#108). */
	UPROPERTY()
	int32 MaxLosTracesPerFrame = 64;

	/** Durée de validité d'un résultat de ligne de vue (s) (#108). */
	UPROPERTY()
	float LosCacheTtlS = 0.4f;

	/** Déplacement d'une cible au-delà duquel son résultat de LOS est jeté (cm) (#108). */
	UPROPERTY()
	float LosCacheMoveToleranceCm = 300.f;

	/**
	 * Délai avant qu'une cible perdue de vue soit relâchée (s) (#111). Sans ce délai, un mob qui
	 * passe derrière un poteau fait lâcher la cible — et le target-until-death ne tient plus.
	 */
	UPROPERTY()
	float LosLostGraceS = 1.f;

	/** Au-delà de cette distance au joueur, la tourelle ne s'anime plus (cm) (#109). */
	UPROPERTY()
	float PresentationDistanceCm = 15000.f;

	/** Nombre de tourelles autorisées sur une même cible avant qu'elle soit « prise » (#111). */
	UPROPERTY()
	int32 MaxTurretsPerTarget = 2;

	/** Traces de LOS différées d'une frame. Interrupteur pour comparer sync/async au banc (#108). */
	UPROPERTY()
	bool bAsyncLos = true;
};

/**
 * LE CIBLAGE PARTAGÉ (#54) — une seule requête spatiale par tick pour toutes les tourelles.
 *
 * POURQUOI IL EXISTE — aujourd'hui chaque tourelle parcourt tous les acteurs créature du monde à
 * chaque scan (`TActorIterator` dans `UHP_TurretComponent::AcquireTarget`) et tire une trace de
 * ligne de vue synchrone par candidat. Vingt tourelles = vingt parcours. Mesuré au banc (#81) :
 * 21,6 ms/s de scan à 25 tourelles × 500 mobs, dont 17,4 de traces. C'est la décision
 * d'architecture qui décide si le mod tient à 50 tourelles ou s'écroule à 10.
 *
 * CE QU'IL SERA (plan complet sur #54) — un index plat des candidats + un hachage spatial
 * reconstruit par tick, alimenté par le director de faune ; des cibles qui peuvent être un acteur
 * OU un simple record numérique ; des LOS asynchrones plafonnées ; une politique de ciblage
 * portée par le descriptor de la tourelle.
 *
 * CE QU'IL EST AUJOURD'HUI (lot 1, #106) — le squelette : il sait quelles tourelles existent et
 * dans quelle cellule de menace elles se trouvent, et il sait le dire. AUCUN changement de
 * comportement : les tourelles continuent de scanner elles-mêmes. On pose la pièce et on la rend
 * observable avant de déplacer quoi que ce soit.
 *
 * PAS DE QUADTREE, ni ici ni plus tard : la densité est à peu près uniforme, le rayon de requête
 * est borné par la portée d'arme, et l'effectif est plafonné par le budget du director (~1500 en
 * horde). Le rééquilibrage d'un arbre sur des données qui bougent toutes les frames coûterait plus
 * que ce qu'il ferait gagner.
 *
 * PERSISTANCE : aucune, volontairement. C'est un AModSubsystem (la convention du mod, cf.
 * `AHP_ThreatSubsystem`) mais SANS `IFGSaveInterface` : tout son contenu se reconstruit à
 * l'inscription des tourelles au `BeginPlay`. Un registre sauvegardé, ce serait des pointeurs
 * d'acteurs en sauvegarde — le piège déjà payé deux fois par ce mod (#38, #43).
 */
UCLASS()
class HOSTILEPLANET_API AHP_TargetingSubsystem : public AModSubsystem
{
	GENERATED_BODY()

public:
	AHP_TargetingSubsystem();

	static AHP_TargetingSubsystem* Get(const UObject* WorldContext);

	// --- Inscription des tourelles ------------------------------------------------------

	/**
	 * Inscrit une tourelle et la range dans sa cellule de menace.
	 *
	 * Appelé au `BeginPlay` du composant — PAS depuis `StartFiring()`, qui sort avant en pilotage
	 * externe : c'est ce détour qui laissait les vraies tourelles-machines hors du registre
	 * historique `UHP_TurretComponent::ActiveTurrets`.
	 */
	void RegisterTurret(UHP_TurretComponent* Turret);

	void UnregisterTurret(UHP_TurretComponent* Turret);

	/** Range la tourelle dans la cellule correspondant à sa position actuelle (idempotent). */
	void RefreshCell(UHP_TurretComponent* Turret);

	int32 GetTurretCount() const { return Turrets.Num(); }

	int32 GetOccupiedCellCount() const { return CellDefenders.Num(); }

	// --- Registre de défense par cellule ------------------------------------------------

	/**
	 * Les tourelles qui défendent cette cellule de la grille de menace (maille 100 m), ou nullptr.
	 *
	 * C'est la pièce que #57 réclamera telle quelle : en champ elle borne le ciblage, hors champ
	 * elle dit qui participe au combat résolu en chiffres.
	 */
	const TArray<TWeakObjectPtr<UHP_TurretComponent>>* FindCellDefenders(const FIntPoint& Cell) const;

	/** Cellules occupées, triées — pour l'affichage de `/turret targeting`. */
	TArray<FIntPoint> GetOccupiedCells() const;

	// --- Réglages -----------------------------------------------------------------------

	const FHP_TargetingSettings& GetSettings() const { return Settings; }

	/**
	 * Écrit un réglage par son nom (celui du champ, insensible à la casse).
	 * Retourne false si la clé est inconnue — la commande s'en sert pour répondre proprement.
	 */
	bool SetSetting(const FString& Key, float Value);

	/** Toutes les clés réglables avec leur valeur courante, prêtes à afficher. */
	TArray<FString> GetSettingsReport() const;

	/** État complet : tourelles, cellules, index, réglages. Sortie de `/turret targeting`. */
	TArray<FString> GetReport() const;

	// --- L'index partagé (#107) ---------------------------------------------------------

	/**
	 * Les cibles à portée de `Center`, les plus proches d'abord.
	 *
	 * C'EST LA REQUÊTE QUI REMPLACE LE PARCOURS DU MONDE. Elle ne touche que les cellules du
	 * hachage couvertes par `RadiusCm` — 2×2 cellules pour une tourelle de portée standard, jamais
	 * la carte entière. Vingt tourelles font donc vingt lectures de tableau, pas vingt parcours.
	 *
	 * Ne filtre NI la ligne de vue (l'appelant décide, c'est le poste cher) NI les cibles déjà
	 * prises (lot 6, #111). Le tri par distance est fait ici parce qu'il est presque gratuit sur
	 * une poignée de candidats et qu'il évite à chaque tourelle de le refaire.
	 */
	void QueryTargets(const FVector& Center, float RadiusCm, TArray<FHP_TargetHandle>& OutTargets) const;

	int32 GetCandidateCount() const { return Candidates.Num(); }

	/**
	 * Recale `Handle.Location` sur la position de l'index courant, pour une cible numérique.
	 *
	 * Le target-until-death (#111) rend ceci obligatoire : les groupes voyagent, et une poignée
	 * gardée d'un tick sur l'autre porterait pour toujours la position du moment de l'acquisition.
	 * Rend false si le mob n'est plus dans l'index (tué par une autre tourelle, promu en acteur,
	 * groupe dissous) — le signal pour l'appelant de lâcher la cible.
	 */
	bool RefreshHandleLocation(FHP_TargetHandle& Handle) const;

	// --- Réservations : l'anti-doublon (#111) ---------------------------------------------

	/**
	 * Combien de tourelles sont déjà engagées sur cette cible.
	 *
	 * La table est la mémoire PARTAGÉE du choix : sans elle, vingt tourelles voient le même « plus
	 * proche » et vident vingt chargeurs dans un seul mob pendant que la vague avance. Une cible
	 * est « prise » à `MaxTurretsPerTarget` engagements — et la contrainte saute côté appelant s'il
	 * ne reste aucune cible libre (mieux vaut deux tourelles sur le dernier mob que zéro tir).
	 */
	int32 GetClaimCount(const FHP_TargetHandle& Target) const;

	/** Engage `Turret` sur la cible. Idempotent. Ne refuse jamais : la décision de saturation appartient au choix, pas à la table. */
	void ClaimTarget(const FHP_TargetHandle& Target, UHP_TurretComponent* Turret);

	/** Libère l'engagement. À appeler à CHAQUE fin de poursuite : mort, perte, changement, destruction de la tourelle. */
	void ReleaseTarget(const FHP_TargetHandle& Target, UHP_TurretComponent* Turret);

	int32 GetReservationCount() const { return Reservations.Num(); }

	/** Âge de l'index (s). Au-delà d'un tick de ciblage, c'est que la reconstruction ne tourne plus. */
	float GetIndexAgeSeconds() const;

	/**
	 * Compteurs de banc, mêmes règles que ceux de `UHP_TurretComponent` : cumuls depuis le dernier
	 * reset, le banc échantillonne des DELTAS. Statiques parce que le banc ne connaît pas le monde
	 * au moment où il les lit.
	 */
	struct FBenchCounters
	{
		double IndexSec = 0.0;   // cumul RebuildIndex
		double QuerySec = 0.0;   // cumul QueryTargets (la part « score » du scan)
		uint64 Rebuilds = 0;
		uint64 Queries = 0;
		int32 LastCandidates = 0;
	};

	static const FBenchCounters& GetBenchCounters() { return BenchCounters; }

	static void ResetBenchCounters() { BenchCounters = FBenchCounters(); }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/**
	 * Purge les tourelles mortes et recale celles qui ont bougé.
	 *
	 * Un bâtiment ne se déplace pas, mais les socles du banc (#81) naissent et meurent en série, et
	 * une tourelle démolie ne passe pas toujours par `EndPlay` avant que son acteur parte au GC.
	 * Un balayage lent vaut mieux qu'un registre qui ment.
	 */
	void Sweep();

	/**
	 * Sort une entrée des trois structures, à partir de sa CLÉ et non de son pointeur.
	 *
	 * Indispensable au balayage : une tourelle déjà détruite ne donne plus de pointeur valide, mais
	 * son `TWeakObjectPtr` reste une clé de hachage exploitable (index + numéro de série
	 * conservés). Passer par le pointeur laisserait l'entrée morte dans les maps.
	 */
	void RemoveEntry(const TWeakObjectPtr<UHP_TurretComponent>& Key);

	/** Applique la section « Tourelles » de la config du mod. */
	void ApplyConfig();

	FHP_TargetingSettings Settings;

	/** Toutes les tourelles vivantes. Weak : le registre ne retient jamais un acteur en vie. */
	TArray<TWeakObjectPtr<UHP_TurretComponent>> Turrets;

	/** Cellule de menace → tourelles qui y sont posées. */
	TMap<FIntPoint, TArray<TWeakObjectPtr<UHP_TurretComponent>>> CellDefenders;

	/** Cellule où chaque tourelle est actuellement rangée, pour la retirer sans balayer la carte. */
	TMap<TWeakObjectPtr<UHP_TurretComponent>, FIntPoint> TurretCell;

	// --- L'index partagé ----------------------------------------------------------------

	/**
	 * Reconstruit l'index complet : un parcours du monde, payé UNE FOIS pour toutes les tourelles.
	 *
	 * Reconstruction totale plutôt qu'entretien incrémental : les cibles bougent toutes, tout le
	 * temps. Repartir de zéro coûte ~1500 insertions de hachage (quelques dizaines de µs) et se
	 * raisonne, là où un index entretenu accumulerait des entrées fantômes au premier oubli de
	 * notification.
	 *
	 * Ne fait RIEN s'il n'y a aucune tourelle : une partie sans tourelle du mod ne paie pas le
	 * ciblage.
	 */
	void RebuildIndex();

	/** Cellule du hachage de ciblage (maille `IndexCellSizeCm`) — PAS la cellule de menace. */
	FIntPoint IndexCellFor(const FVector& Location) const;

	/** (Ré)arme le timer de reconstruction sur `TargetingTickHz`. */
	void RestartIndexTimer();

	/**
	 * Identité STABLE d'une cible pour la table de réservation. Les index de `Candidates`, eux,
	 * changent à chaque reconstruction — les utiliser ferait pointer les réservations n'importe où.
	 *
	 * On garde le `TWeakObjectPtr` LUI-MÊME, jamais son `Get()` : un weak reste hashable et
	 * comparable après la mort de l'acteur (index + numéro de série), là où une clé reconstruite
	 * d'un `Get()` nul ferait collisionner toutes les cibles mortes sur la même entrée.
	 */
	struct FTargetKey
	{
		TWeakObjectPtr<AFGCreature> Actor;
		uint64 MobId = 0;

		explicit FTargetKey(const FHP_TargetHandle& Handle)
			: Actor(Handle.Actor), MobId(Handle.MobId)
		{
		}

		bool operator==(const FTargetKey& Other) const { return Actor == Other.Actor && MobId == Other.MobId; }

		friend uint32 GetTypeHash(const FTargetKey& Key)
		{
			return HashCombine(GetTypeHash(Key.Actor), GetTypeHash(Key.MobId));
		}
	};

	/** Cible → tourelles engagées. Nettoyée au balayage (tourelles mortes, entrées vides). */
	TMap<FTargetKey, TArray<TWeakObjectPtr<UHP_TurretComponent>>> Reservations;

	/** Candidats de la dernière reconstruction, à plat. Les cellules pointent dedans par index. */
	TArray<FHP_TargetHandle> Candidates;

	/** Hachage spatial : cellule → indices dans `Candidates`. */
	TMap<FIntPoint, TArray<int32>> CandidateCells;

	/** MobId → index dans `Candidates`, pour recaler une cible numérique verrouillée (#111). */
	TMap<uint64, int32> CandidateByMobId;

	/** Temps monde de la dernière reconstruction, pour dire l'âge de l'index. */
	float LastRebuildTime = -1.f;

	FTimerHandle IndexTimerHandle;

	static FBenchCounters BenchCounters;

	FTimerHandle SweepTimerHandle;

	/** Période du balayage (s). Pas un réglage de gameplay : de l'hygiène de registre. */
	static constexpr float SweepIntervalS = 5.f;
};
