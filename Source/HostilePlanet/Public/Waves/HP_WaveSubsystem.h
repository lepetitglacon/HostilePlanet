#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "FGSaveInterface.h"
#include "Waves/HP_Wave.h"
#include "HP_WaveSubsystem.generated.h"

class UHP_NestComponent;

/**
 * Une vague, aplatie pour la sauvegarde.
 *
 * ON NE SAUVEGARDE PAS L'ACTEUR, on sauvegarde ses DONNÉES et on le recrée au chargement. C'est le
 * piège déjà payé en #38 et #43 : un `UPROPERTY(SaveGame)` sur un pointeur d'acteur suppose que le
 * jeu restaure cet acteur et rebranche la référence — vrai pour un buildable placé, faux pour un
 * acteur que le mod a spawné lui-même au runtime. Une vague est exactement ce deuxième cas.
 */
USTRUCT()
struct FHP_WaveSaveData
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FName NestKey;

	UPROPERTY(SaveGame)
	FVector OriginLocation = FVector::ZeroVector;

	/** Position courante : c'est elle qui fait qu'une vague ne recommence pas son voyage au reload. */
	UPROPERTY(SaveGame)
	FVector CurrentLocation = FVector::ZeroVector;

	UPROPERTY(SaveGame)
	FIntPoint TargetCell = FIntPoint::ZeroValue;

	UPROPERTY(SaveGame)
	FVector TargetLocation = FVector::ZeroVector;

	UPROPERTY(SaveGame)
	int32 Count = 0;

	UPROPERTY(SaveGame)
	int32 InitialCount = 0;

	UPROPERTY(SaveGame)
	float Strength = 1.f;

	UPROPERTY(SaveGame)
	EHP_WaveState State = EHP_WaveState::Traveling;
};

/**
 * LE CHEF D'ORCHESTRE DES VAGUES (#50, #51).
 *
 * Il tient les vagues actives, les fait avancer, décide à chaque tour si chacune doit se
 * matérialiser en créatures ou se résoudre toute seule, et les termine.
 *
 * UN SEUL TIMER POUR TOUTES LES VAGUES, à 1 Hz. Une vague avance de 300 cm/s : la regarder plus
 * souvent ne rendrait pas son trajet plus lisse, ça multiplierait les réveils. Et un timer PAR
 * vague ferait exactement ce que #34 a corrigé côté nids. La seconde est aussi l'unité naturelle
 * de la résolution abstraite : un tour de timer = un échange de coups.
 *
 * LES DEUX MODES DE RÉSOLUTION LISENT LA MÊME DONNÉE — `AHP_Wave::Count`. C'est la seule garantie
 * structurelle qu'on ait contre la dérive redoutée par #50 : si la vague matérialisée et la vague
 * abstraite divergent, ce sera sur un TAUX (réglable) et jamais sur la nature de ce qu'elles font.
 * D'où le fait que l'effectif vive sur la vague et non dans l'un des deux chemins.
 */
UCLASS()
class HOSTILEPLANET_API AHP_WaveSubsystem : public AModSubsystem, public IFGSaveInterface
{
	GENERATED_BODY()

public:
	static AHP_WaveSubsystem* Get(const UObject* WorldContext);

	// Begin IFGSaveInterface
	virtual bool ShouldSave_Implementation() const override { return true; }
	virtual void PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void PostSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PreLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void GatherDependencies_Implementation(TArray<UObject*>& out_dependentObjects) override {}
	virtual bool NeedTransform_Implementation() override { return false; }
	// End IFGSaveInterface

	// --- Lancement -----------------------------------------------------------

	/**
	 * Fait partir une vague du nid vers `TargetLocation`. Renvoie la vague, ou nullptr.
	 *
	 * Remplace l'appel direct à `AHP_SiegeSubsystem::LaunchAssault` : c'est le même assaut, mais
	 * qui commence par un voyage. Le nid n'est lu QU'ICI (position, clé) — la vague n'en garde
	 * ensuite plus rien qu'une clé, pour survivre au déchargement de sa cellule.
	 */
	AHP_Wave* LaunchWave(UHP_NestComponent* Nest, const FVector& TargetLocation, int32 Count);

	/** Vague partie d'un point quelconque : c'est la porte des cheats (`/wave spawn`). */
	AHP_Wave* LaunchWaveFrom(const FVector& Origin, FName NestKey, const FVector& TargetLocation, int32 Count);

	const TArray<TObjectPtr<AHP_Wave>>& GetActiveWaves() const { return ActiveWaves; }

	int32 GetActiveWaveCount() const { return ActiveWaves.Num(); }

	/** Termine toutes les vagues (`/wave kill`). Renvoie combien ont été terminées. */
	int32 KillAllWaves();

	/** Lignes de `/wave list` : une par vague active. */
	TArray<FString> GetWaveReport() const;

	// --- Réglages ------------------------------------------------------------

	/**
	 * Vitesse de déplacement (cm/s). 300 cm/s ≈ 11 km/h — une marche de créature soutenue.
	 *
	 * C'EST LE CURSEUR DE DIFFICULTÉ DE TOUT LE SYSTÈME : c'est lui qui décide combien de temps le
	 * joueur a pour rentrer défendre. Trop rapide, l'alerte est décorative ; trop lente, il rentre
	 * toujours à temps et le hors-champ ne sert à rien. Réglable en jeu par `/wave speed`.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Waves")
	float WaveSpeed = 300.f;

	/**
	 * Rayon (cm) d'ARRIVÉE : la vague a atteint le centre de la cellule visée, centre à centre.
	 *
	 * C'EST LE DÉCLENCHEUR PRINCIPAL, et il est volontairement petit. Une vague part d'un nid et va
	 * s'écraser sur le chunk le plus chargé en menace : « je suis arrivé » veut dire « j'y suis »,
	 * pas « j'en suis à 150 m ». Confondre ce seuil avec celui d'interception ci-dessous faisait
	 * matérialiser toute vague 150 m avant sa cible — donc jamais sur le chunk visé.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Waves")
	float ArrivalRadius = 2000.f;

	/**
	 * Distance (cm) AVANT la cible à laquelle les créatures apparaissent, pour finir à pied.
	 *
	 * UNE ATTAQUE DOIT ARRIVER, PAS SE MATÉRIALISER AU MILIEU. Faire naître les créatures au centre
	 * du chunk visé les pose au beau milieu de l'usine — sans approche, sans direction, sans le
	 * temps de les voir venir. Le joueur subit une apparition, pas un assaut.
	 *
	 * 8 000 cm = 80 m : assez pour que la marche d'approche se voie et se contre, assez peu pour
	 * qu'elles n'aient pas le temps de se perdre en route. À régler avec `/wave standoff`.
	 *
	 * ⚠️ Mesuré depuis la CIBLE, jamais depuis le joueur : l'apparition doit se produire au même
	 * endroit quelle que soit la position de celui qui regarde, sinon elle est irrégulière et
	 * impossible à équilibrer.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Waves")
	float MaterializeStandoff = 8000.f;

	/**
	 * Distance (cm) à laquelle un joueur INTERCEPTE une vague en chemin.
	 *
	 * Déclencheur SECONDAIRE, pour le joueur qui part au-devant de l'attaque : il doit trouver des
	 * créatures, pas un point invisible.
	 *
	 * ⚠️ Il ne suffit pas d'être à moins de cette distance : il faut être **plus près de la vague
	 * que ne l'est sa cible** (voir `TickTraveling`). Sans cette condition, un joueur immobile dans
	 * la cellule visée — le cas de loin le plus fréquent, puisque c'est SA base qui est visée —
	 * remplit la condition en permanence, et la vague se matérialise avant d'être arrivée. Cette
	 * comparaison distingue « je suis allé à sa rencontre » de « je me tiens à destination ».
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Waves")
	float MaterializeDistance = 15000.f;

	/**
	 * Délai (s) après matérialisation avant de pouvoir conclure « toutes les créatures sont mortes ».
	 *
	 * Le siège fait apparaître ses créatures ÉTALÉES sur plusieurs frames. Sans ce sursis, une vague
	 * dont la première créature meurt (ou se fait effacer par le jeu) avant que les autres soient
	 * nées se déclare anéantie et disparaît — assaut annulé, sans que rien ne le signale.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Waves")
	float MaterializeGraceSeconds = 5.f;

	/**
	 * Dégâts d'intégrité par créature et par seconde, en résolution abstraite.
	 *
	 * Valeur de départ = le DPS THÉORIQUE du siège : `UHP_SiegeComponent::AttackDamage` (20) divisé
	 * par `AttackInterval` (1,5 s). C'est un point de départ honnête, PAS une équivalence — et il
	 * penche volontairement du côté dur.
	 *
	 * Une vraie créature ne tape pas en continu : elle approche, elle tourne autour, elle charge,
	 * elle rate, elle change de cible. Son DPS réel est donc nettement inférieur à 13,3. Une vague
	 * abstraite réglée sur le maximum théorique fera **plus** de dégâts qu'un assaut vécu, ce qui
	 * punirait le joueur d'être parti — l'inverse de ce qu'on veut.
	 *
	 * C'est l'objet du test de l'étape 9 du plan : mesurer les deux, puis baisser cette valeur
	 * jusqu'à ce que les deux modes abîment du même ordre. Elle est `EditAnywhere` pour ça.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Waves")
	float AbstractDamagePerCreaturePerSecond = 13.3f;

	/** Garde-fou : au-delà, on refuse de lancer une vague de plus. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Waves")
	int32 MaxActiveWaves = 8;

	/**
	 * INDICE de phase à partir duquel les nids envoient des vagues (#51). 1 = phase 2 du Space
	 * Elevator, l'indice étant 0-based comme `AHP_NestDirector::GetGamePhaseIndex()`.
	 *
	 * Ne bride que le déclenchement AUTOMATIQUE : `/wave spawn` et `/nest attack` passent outre,
	 * sans quoi on ne pourrait pas tester le système avant d'avoir joué jusqu'à la phase 2.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Waves")
	int32 MinGamePhaseForWaves = 1;

	/** Période (s) du tourniquet. 1 Hz : voir l'en-tête de classe. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Waves")
	float TickInterval = 1.f;

	// --- Calque 3D (`/wave debug`) -------------------------------------------
	// UNE VAGUE EST INVISIBLE PAR CONSTRUCTION : ni mesh, ni collision, juste une position. Sans
	// calque, la seule façon de savoir où elle est, c'est de lire un nombre dans `/wave list` — ce
	// qui ne dit RIEN sur la question qui compte vraiment : « à partir d'où me voit-elle ? ».
	// Le cercle de matérialisation rend ce seuil visible au lieu de le laisser déduire.

	/** Affiche/masque le calque : mât vertical + cercle de matérialisation + trait vers la cible. */
	void SetWaveDebugDraw(bool bShow);

	bool IsWaveDebugDrawEnabled() const { return bWaveDebugDraw; }

	/** Hauteur (cm) du mât. 300 m : une vague au fond d'une vallée doit se voir depuis une falaise. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Waves|Debug")
	float DebugMastHeight = 30000.f;

	/** Épaisseur des traits. Volontairement grosse : le mât doit se lire de plusieurs km. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Waves|Debug")
	float DebugThickness = 20.f;

	/** Période (s) de redessin. Une vague BOUGE, contrairement à un nid : on repose à chaque fois. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Waves|Debug")
	float DebugRedrawInterval = 0.25f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Le tourniquet : avance, matérialise, résout et termine chaque vague. */
	void TickWaves();

	/** Avance une vague et décide si elle doit se matérialiser ou passer en résolution. */
	void TickTraveling(AHP_Wave* Wave, float DeltaSeconds);

	/** Un tour de résolution abstraite : les défenses tapent, puis la vague tape. */
	void TickResolving(AHP_Wave* Wave, float DeltaSeconds);

	/** Une vague matérialisée est finie quand sa dernière créature est morte. */
	void TickMaterialized(AHP_Wave* Wave);

	/** Dissout la vague en vraies créatures, via le siège existant. */
	void Materialize(AHP_Wave* Wave);

	/**
	 * Bâtiment que la résolution abstraite doit taper dans cette cellule, ou nullptr.
	 *
	 * `OutCandidates` reçoit le nombre de bâtiments ATTEIGNABLES trouvés — et ce n'est pas de la
	 * décoration. Toute la résolution hors champ repose sur une hypothèse que le dépôt ne tranche
	 * pas : les `AFGBuildable` du joueur restent-ils chargés quand il s'éloigne ? Le mod l'a
	 * longtemps supposé faux (`AHP_IntegritySubsystem`), mais ce sont des acteurs spawnés au
	 * runtime, donc dans le PersistentLevel, que le world partition ne décharge jamais — comme les
	 * vagues elles-mêmes. Si l'hypothèse pessimiste était la bonne, la grille de menace aurait déjà
	 * purgé la cellule et cette fonction renverrait 0 sans rien casser : le système aurait l'air de
	 * marcher tout en ne faisant rien. D'où ce compteur, remonté jusqu'à `/wave list`.
	 */
	AActor* FindAbstractTarget(const FIntPoint& Cell, int32& OutCandidates) const;

	/**
	 * Recale un point au sol par un trace vertical. Rend le point inchangé si aucun sol n'est
	 * trouvé. Indispensable avant de matérialiser : une vague vole à altitude constante et n'a
	 * jamais suivi le terrain.
	 */
	FVector ProjectToGround(const FVector& Location) const;

	/** Distance (cm) au joueur le plus proche, ou **-1 si aucun joueur n'a pu être localisé**. */
	float GetDistanceToNearestPlayer(const FVector& Location) const;

	/** Un joueur est-il à moins de `Distance` de `Location` ? */
	bool IsPlayerNear(const FVector& Location, float Distance) const;

public:
	/**
	 * Positions des joueurs, par trois voies successives (`GetPawn`, `GetControlledCharacter`,
	 * `GetPawnLocation`). Renvoie combien ont été trouvées.
	 *
	 * Public parce que `/wave diag` en a besoin : « combien de joueurs le subsystem voit-il ? » est
	 * la première question à poser quand aucune vague ne se matérialise.
	 */
	int32 GetPlayerLocations(TArray<FVector>& OutLocations) const;

	/** Lignes de `/wave diag` : l'état de tout ce dont la matérialisation dépend. */
	TArray<FString> GetDiagnostics() const;

private:

	/** Retire et détruit les vagues terminées. */
	void PruneFinishedWaves();

	/** Lignes de la section HUD (`/hud`), recalculées à chaque tour et non à chaque frame. */
	void RefreshHudCache();

	UPROPERTY()
	TArray<TObjectPtr<AHP_Wave>> ActiveWaves;

	/** Tampon de sérialisation. La source de vérité au runtime, ce sont les acteurs d'`ActiveWaves`. */
	UPROPERTY(SaveGame)
	TArray<FHP_WaveSaveData> SavedWaves;

	/** Texte du HUD, recalculé à 1 Hz : le fournisseur Slate, lui, est appelé à chaque frame. */
	TArray<FString> WaveHudCache;

	FTimerHandle TickTimerHandle;

	// --- Calque 3D -----------------------------------------------------------

	/** Callback du calque : repose le lot de traits à chaque passage (les vagues se déplacent). */
	void WaveDebugTick();

	void DrawWaveDebug();

	void ClearWaveDebugLines();

	/**
	 * Lot de traits du calque ('HPWV'). Le batcher est partagé (grille de menace, calque des nids,
	 * tracers de tir) : `ClearBatch` ne retire que le nôtre, là où un `Flush` effacerait tout.
	 */
	static constexpr uint32 WaveDebugBatchId = 0x48505756u;

	bool bWaveDebugDraw = false;

	FTimerHandle DebugTimerHandle;
};
