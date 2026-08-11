#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h" // DamagedTargets : un acteur en CLÉ, jamais en pointeur retenu
#include "HP_CreatureGroup.generated.h"

/**
 * La forme d'un mob du director (#71, #72).
 *
 * C'est LE levier de coût du mod entier. Mesuré en jeu (#70) : une créature vanilla complète coûte
 * 0,232 ms de frame, la même sans `AFGCreatureController` 0,006–0,014 ms, et sans animation
 * 0,0035 ms. Le director promeut et rétrograde les mobs entre ces formes selon la distance au
 * joueur et un budget en millisecondes (#73).
 *
 * `Visual` existe dès maintenant alors que rien ne le produit encore (#76) : la forme est une
 * donnée de SAUVEGARDE, et la faire apparaître plus tard obligerait à migrer des records déjà
 * sauvés.
 */
UENUM()
enum class EHP_MobForm : uint8
{
	/** Aucun acteur — la population qui vit hors de vue. C'est la forme de repos, et la seule que #72 produit. */
	Numeric,
	/** Acteur au mesh dessiné, ni controller ni animation : la chair des hordes (#76). */
	Visual,
	/** Acteur animé SANS controller (forme historique, en voie de disparition — voir `Vanilla`). */
	Instantiated,
	/**
	 * Acteur POSSÉDÉ par l'IA du jeu : comportement vanilla complet — aggro, attaques,
	 * déplacements du behavior tree. La forme de combat au contact (< ~100 m), et la plus chère
	 * (0,232 ms mesurés, #70) : c'est l'enveloppe en ms qui en limite le nombre, ~25 à budget
	 * plein. ⚠️ AJOUTÉE EN FIN d'enum : les valeurs précédentes sont sauvegardées.
	 */
	Vanilla,
};

/**
 * Ce que le director sait d'UNE créature. L'unité de données est le mob, pas le groupe : un blessé
 * reste blessé individuellement, et l'instanciation partielle sous budget (#73) a besoin de savoir
 * QUI promouvoir — un groupe tout-abstrait (position + effectif) ne sait répondre à aucune des deux
 * questions.
 */
USTRUCT()
struct FHP_MobRecord
{
	GENERATED_BODY()

	/**
	 * Identité stable du mob, unique sur toute la partie.
	 *
	 * ⚠️ UN COMPTEUR `uint64` DU DIRECTOR, JAMAIS UN POINTEUR NI UN `FGuid`. Un pointeur d'acteur en
	 * `SaveGame` est le piège déjà payé deux fois par ce mod (#38, #43) : l'acteur n'existe plus au
	 * moment de relire. Et un `FGuid`, c'est 16 octets d'aléatoire pour un objet qui n'a besoin que
	 * d'être distinct de ses frères — le compteur fait le même travail pour moitié moins.
	 */
	UPROPERTY(SaveGame)
	uint64 Id = 0;

	/**
	 * Index dans la table d'espèces du director — voir `AHP_FaunaDirector::SpeciesTable` et son
	 * avertissement : l'ordre de la table est une identité SAUVEGARDÉE.
	 */
	UPROPERTY(SaveGame)
	uint8 SpeciesIndex = 0;

	/**
	 * PV du mob. NÉGATIF = jamais blessé, « pleine santé quelle qu'elle soit » : on ne connaît pas
	 * les PV max d'une espèce sans charger sa classe, et écrire une valeur fixe amputerait un
	 * alpha. La première synchronisation (mob instancié) écrit la vraie valeur.
	 */
	UPROPERTY(SaveGame)
	float Health = -1.f;

	UPROPERTY(SaveGame)
	EHP_MobForm Form = EHP_MobForm::Numeric;

	/**
	 * Position du mob RELATIVE au groupe. Un mob numérique n'a pas de trajet propre — sa position
	 * est toujours « groupe + offset », sinon le coût CPU redeviendrait proportionnel à l'effectif,
	 * ce qui est exactement ce que l'architecture interdit (#71).
	 */
	UPROPERTY(SaveGame)
	FVector FormationOffset = FVector::ZeroVector;
};

/**
 * UN MOB NUMÉRIQUE VU DE L'EXTÉRIEUR : de quoi le viser, et rien de plus (#110).
 *
 * Le ciblage des tourelles a besoin de savoir OÙ sont les mobs sans acteur et COMMENT les
 * retrouver pour les blesser. Il n'a besoin ni de leur formation, ni de leur groupe entier — d'où
 * cette vue plate plutôt qu'un pointeur sur le record, qu'un `RemoveAt` dans le tableau du groupe
 * invaliderait au premier mort.
 */
USTRUCT()
struct FHP_MobLocation
{
	GENERATED_BODY()

	UPROPERTY()
	uint64 MobId = 0;

	UPROPERTY()
	FName GroupKey;

	/** Position monde résolue : `Group.Position + Mob.FormationOffset`. */
	UPROPERTY()
	FVector Location = FVector::ZeroVector;

	UPROPERTY()
	uint8 SpeciesIndex = 0;
};

/** Le rôle décide de la vie du groupe : un résident tient un lieu, un assaut a une destination. */
UENUM()
enum class EHP_GroupRole : uint8
{
	Resident,
	Assault,
};

/**
 * Un groupe de créatures : LES DÉCISIONS SE PRENNENT ICI (trajet, formation, fenêtre
 * d'instanciation), les données restent au mob. C'est le partage arrêté en #71 — une IA par mob
 * numérique rendrait le coût proportionnel à l'effectif, un groupe tout-abstrait rendrait
 * l'instanciation partielle impossible.
 */
USTRUCT()
struct FHP_CreatureGroup
{
	GENERATED_BODY()

	/** Clé stable : celle du nid (`AHP_NestDirector::MakeNestKey`) pour un résident, "assault_<n>" sinon. */
	UPROPERTY(SaveGame)
	FName Key;

	UPROPERTY(SaveGame)
	EHP_GroupRole Role = EHP_GroupRole::Resident;

	/** Le nid d'attache, EN DONNÉE — jamais un pointeur (#38, #43). */
	UPROPERTY(SaveGame)
	FName AnchorKey;

	UPROPERTY(SaveGame)
	FVector Position = FVector::ZeroVector;

	/** N'a de sens que pour un groupe `Assault`. */
	UPROPERTY(SaveGame)
	FVector Destination = FVector::ZeroVector;

	/** Cellule de la grille de menace visée (résolution abstraite hors champ). Assault seulement. */
	UPROPERTY(SaveGame)
	FIntPoint TargetCell = FIntPoint::ZeroValue;

	UPROPERTY(SaveGame)
	float Speed = 300.f;

	/**
	 * Espèce par défaut des naissances du groupe. Sur le mob pour les VIVANTS, ici pour les
	 * FUTURS : un groupe vidé par les pertes doit pouvoir se repeupler avec la bonne espèce, et
	 * `Mobs[0]` n'existe alors plus pour la lui donner.
	 */
	UPROPERTY(SaveGame)
	uint8 SpeciesIndex = 0;

	/**
	 * Effectif VISÉ, tiré de la phase du Space Elevator à la création. Ce n'est pas l'effectif —
	 * l'effectif est TOUJOURS `Mobs.Num()`, jamais stocké : un compteur séparé finirait par mentir.
	 * C'est l'objectif vers lequel la vie numérique repeuple.
	 */
	UPROPERTY(SaveGame)
	int32 TargetCount = 0;

	UPROPERTY(SaveGame)
	TArray<FHP_MobRecord> Mobs;

	/**
	 * Secondes accumulées vers la prochaine naissance. PAS sauvegardé : perdre une fraction de
	 * naissance au rechargement est sans conséquence, et c'est le même choix que `Remaining` des
	 * soulagements — aucune date absolue en sauvegarde, `GetTimeSeconds()` repart de zéro.
	 */
	float GrowthAccumulator = 0.f;

	// --- État de fenêtre (#73), runtime pur — remis à zéro à chaque chargement, et c'est bien :
	// la fenêtre se réévalue en une demi-seconde, la sauvegarder ne dirait rien de vrai.

	/** Le groupe est-il dans la fenêtre d'instanciation d'un joueur ? Se juge AU GROUPE, jamais au mob. */
	bool bInWindow = false;

	/** Bâtiments mis hors service par CET assaut (runtime) : décide de l'issue affichée (+/-). */
	int32 BrokenByAssault = 0;

	/**
	 * Bâtiments DISTINCTS touchés par cet assaut (runtime) — un set, parce qu'une créature frappe
	 * la même machine cent fois et que le HUD annonce des bâtiments, pas des coups. Le nombre
	 * d'ENDOMMAGÉS affiché est `Num() - BrokenByAssault` : ceux qui ont encaissé sans tomber.
	 */
	TSet<FObjectKey> DamagedTargets;

	/**
	 * Distance origine → destination au départ de l'assaut (cm), pour que le HUD sache dire OÙ EN
	 * EST la vague et pas seulement à quelle distance elle est. Runtime : au rechargement, la
	 * barre repart de la distance restante, ce qui reste vrai.
	 */
	float LaunchDistance = 0.f;

	/**
	 * Temps monde du moment où le groupe est sorti de la fenêtre (hystérésis dépassée), négatif si
	 * dedans. La ré-absorption n'agit qu'après `DeinstantiateDelay` secondes hors fenêtre.
	 */
	float OutOfWindowSince = -1.f;

	// --- Corridor d'approche (assauts), runtime pur — JAMAIS sauvegardé : la navmesh du jeu ne vit
	// qu'autour des invokers, des points sauvés décriraient un monde qui n'existe plus au
	// rechargement. Recalculé par `AHP_FaunaDirector::ComputeApproachPath`.

	/** Waypoints au sol vers `Destination`. Vide = trajet en ligne droite de données (hors champ). */
	TArray<FVector> ApproachPath;

	/** Waypoint courant. `>= ApproachPath.Num()` = corridor consommé. */
	int32 ApproachIndex = 0;

	/** Vrai chemin navmesh, ou corridor terrain de secours (ligne posée au sol) à améliorer ? */
	bool bApproachFromNavmesh = false;

	/** Temps monde avant lequel on ne retente pas un calcul de corridor (anti-spam : 5 s). */
	float NextApproachAttempt = 0.f;
};
