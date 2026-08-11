#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "HP_TargetingSubsystem.generated.h"

class UHP_TurretComponent;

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

	/** État complet : tourelles, cellules, réglages. Sortie de `/turret targeting`. */
	TArray<FString> GetReport() const;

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

	FTimerHandle SweepTimerHandle;

	/** Période du balayage (s). Pas un réglage de gameplay : de l'hygiène de registre. */
	static constexpr float SweepIntervalS = 5.f;
};
