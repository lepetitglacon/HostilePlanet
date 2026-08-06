#pragma once

#include "CoreMinimal.h"
#include "Buildables/FGBuildable.h"
#include "HP_BuildableNest.generated.h"

class AFGCreature;
class AHP_CreatureSpawner;

/**
 * Faction du nid. Un biome = une faction = un set de créatures (README, v0.5).
 *
 * L'enum existe DÈS MAINTENANT parce que la faction est une donnée du nid — donc de sa
 * sauvegarde et de son placement baké (#64). La faire apparaître plus tard obligerait à migrer
 * des nids déjà posés. Ce qu'elle pilotera (set de créatures, résistances) vient en v0.5 ;
 * aujourd'hui elle ne fait que se transporter et s'afficher.
 */
UENUM(BlueprintType)
enum class EHP_NestFaction : uint8
{
	Neutral UMETA(DisplayName = "Neutre"),
	Forest  UMETA(DisplayName = "Foret"),
	Desert  UMETA(DisplayName = "Desert"),
	Cave    UMETA(DisplayName = "Grottes"),
	Swamp   UMETA(DisplayName = "Marais")
};

/**
 * Le nid : un bâtiment posable qui fait apparaître des créatures.
 *
 * Il ne spawn pas les mobs lui-même — il POSSÈDE un AHP_CreatureSpawner (le spawner vanilla
 * réutilisé, cf. docs/nid-buildable-spawner.md) qu'il crée à son BeginPlay et détruit, créatures
 * comprises, à son démantèlement. Tout le comportement de territoire (activation par distance,
 * despawn, respawn en jours) est donc hérité gratuitement du moteur.
 *
 * Rien de spatial ici : la classe C++ porte la logique, un futur BP_Nest portera le mesh. Le nid
 * est déjà fonctionnel (il spawn) même invisible tant que la coquille BP n'existe pas.
 */
UCLASS()
class HOSTILEPLANET_API AHP_BuildableNest : public AFGBuildable
{
	GENERATED_BODY()

public:
	AHP_BuildableNest();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Créature produite par ce nid. Soft : réglable par un BP enfant, chargée au BeginPlay. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet|Nest")
	TSoftClassPtr<AFGCreature> CreatureClass;

	/** Nombre de créatures que le nid maintient vivantes (min/max, tiré par le spawner). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet|Nest")
	int32 MinCreatures = 3;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet|Nest")
	int32 MaxCreatures = 5;

	/** Rayon (cm) dans lequel le nid fait apparaître ses créatures. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet|Nest")
	float SpawnRadius = 3000.f;

	// --- Jauge de force ------------------------------------------------------
	// C'est la monnaie du nid : elle monte avec la pression que le joueur exerce autour (#32),
	// et une attaque la DÉPENSE (#33). Un nid n'attaque donc pas « quand le timer sonne » mais
	// quand il en a les moyens — et une attaque le laisse affaibli, ce qui espace naturellement
	// les vagues sans qu'aucun cooldown n'ait à être réglé.

	/** Force accumulée. `SaveGame` : une jauge qui repart de zéro à chaque reload ne veut rien dire. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|Nest")
	float Strength = 0.f;

	/** Plafond de la jauge. Sert aussi d'échelle d'affichage (barres, HUD). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest")
	float MaxStrength = 100.f;

	/** Faction (biome). Sauvegardée : un nid ne change pas de camp au rechargement. */
	UPROPERTY(SaveGame, EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest")
	EHP_NestFaction Faction = EHP_NestFaction::Neutral;

	/**
	 * Rayon (cm) du territoire — la zone que le nid considère comme sienne, DISTINCTE du rayon
	 * de spawn. Le spawn dit « où mes créatures apparaissent » (quelques dizaines de mètres) ;
	 * le territoire dit « jusqu'où la présence du joueur me nourrit » (#32) et « jusqu'où ma
	 * destruction fait retomber la pression » (#37). Confondre les deux donnerait des nids qui
	 * ignorent une usine posée à 100 m.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest")
	float TerritoryRadius = 15000.f;

	// --- Accumulation (#32) --------------------------------------------------
	// La jauge monte de deux termes : un socle de TEMPS (un nid livré à lui-même finit par
	// devenir dangereux, sinon un joueur qui ne construit rien ne verrait jamais le mod) et un
	// terme de MENACE LOCALE lu autour du nid (l'usine qui mord sur son territoire).
	//
	// Coefficients en UPROPERTY : on ne recompile pas pour équilibrer, et cette courbe-là sera
	// retouchée cinquante fois.

	/** Force gagnée par seconde, indépendamment du joueur. Volontairement très lent. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest|Accumulation")
	float StrengthPerSecond = 0.02f;

	/** Force gagnée par seconde et par point de menace ressentie au nid. Le terme qui domine. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest|Accumulation")
	float StrengthPerThreatPerSecond = 0.01f;

	/** Période de recalcul (s). 1 s suffit : une jauge n'a pas besoin de 60 Hz. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest|Accumulation")
	float AccumulateInterval = 1.f;

	/**
	 * Accumulation active ? Interrupteur GLOBAL (`/nest auto on|off`), pas par nid.
	 *
	 * Statique et non sauvegardé, comme `bAutoCompute` côté menace : c'est un réglage de test.
	 * Le figer permet de régler une jauge à la main (`/nest strength 90`) et de la voir RESTER
	 * là le temps de tester le seuil d'attaque (#33) — sinon l'accumulation écrase la valeur
	 * forcée entre deux essais.
	 */
	static bool bAccumulationEnabled;

	/** Dernier gain calculé (force/s) et menace lue. Pour le HUD : montrer POURQUOI ça monte. */
	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Nest|Accumulation")
	float LastGainPerSecond = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Nest|Accumulation")
	float LastThreatSample = 0.f;

	// --- Décision d'attaque (#33) --------------------------------------------

	/** Force nécessaire pour envisager un assaut. En dessous, le nid attend. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest|Attack")
	float AttackThreshold = 50.f;

	/** Force dépensée par créature envoyée : c'est ce qui lie la taille du groupe au budget. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest|Attack")
	float StrengthPerCreature = 10.f;

	/** Plafond d'effectif par assaut, quel que soit le budget. Garde-fou de perf et de jouabilité. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest|Attack")
	int32 MaxCreaturesPerAssault = 6;

	/** Distance max (cm) à laquelle le nid va chercher une cellule à attaquer. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest|Attack")
	float AttackRange = 60000.f;

	/** Dernière cellule visée et instant du dernier assaut — observabilité (HUD, `/nest list`). */
	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Nest|Attack")
	FIntPoint LastTargetCell = FIntPoint::ZeroValue;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|Nest|Attack")
	int32 AssaultCount = 0;

	/**
	 * Choisit une cellule cible dans la grille de menace. Renvoie false s'il n'y a rien à attaquer.
	 *
	 * Score = empreinte de la cellule pondérée par la proximité. Ni « la plus proche » (le nid
	 * irait taper le premier bout de convoyeur venu) ni « la plus grosse » (il traverserait la
	 * carte pour la raffinerie principale, et les attaques n'auraient plus rien à voir avec la
	 * géographie). C'est le compromis entre les deux qui rend une attaque lisible : ça vient
	 * d'à côté, et ça vise ce qui compte à côté.
	 */
	bool ChooseTargetCell(FIntPoint& OutCell, FVector& OutLocation) const;

	/**
	 * Tente un assaut. `bForce` ignore le seuil (cheat `/nest attack`).
	 * @return nombre de créatures envoyées, 0 si rien ne s'est passé.
	 */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Nest")
	int32 TryLaunchAssault(bool bForce = false);

	/**
	 * Silhouette du nid. Mesh VANILLA emprunte, pose en C++ : sans lui le nid etait invisible une
	 * fois construit — on ne pouvait ni le retrouver, ni viser sa destruction (#37), ni juger d'un
	 * placement (#64). Un mesh propre viendra de Blender ; celui-ci est explicitement provisoire.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HostilePlanet|Nest")
	TObjectPtr<class UStaticMeshComponent> Mesh;

	/** Creatures actuellement vivantes issues du spawner de ce nid. */
	UFUNCTION(BlueprintPure, Category = "HostilePlanet|Nest")
	int32 GetAliveCreatureCount() const;

	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Nest")
	float GetStrength() const { return Strength; }

	/** 0..1, pour les jauges et le HUD. */
	UFUNCTION(BlueprintPure, Category = "HostilePlanet|Nest")
	float GetStrengthFraction() const { return (MaxStrength > 0.f) ? FMath::Clamp(Strength / MaxStrength, 0.f, 1.f) : 0.f; }

	/** Fixe la force (clampée). Renvoie la valeur retenue. */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Nest")
	float SetStrength(float NewStrength);

	/** Ajoute (ou retire, si négatif) de la force. Renvoie la valeur retenue. */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Nest")
	float AddStrength(float Delta);

	/** Le joueur est-il dans le territoire de ce nid ? */
	bool IsInTerritory(const FVector& Location) const;

	/** Libellé court de la faction, pour les cheats et le HUD. */
	static FString FactionToString(EHP_NestFaction InFaction);

	// --- Registre ------------------------------------------------------------

	/**
	 * Tous les nids vivants du monde. Weak : le registre n'empêche aucun nid d'être détruit.
	 *
	 * Un registre statique plutôt qu'un `TActorIterator` à chaque appel : le HUD lit cette liste
	 * à CHAQUE frame, et parcourir tous les acteurs du monde 60 fois par seconde pour afficher
	 * trois lignes de debug serait exactement le genre de coût qu'on chasse ailleurs.
	 */
	static const TArray<TWeakObjectPtr<AHP_BuildableNest>>& GetAllNests();

	/** Nid le plus proche de `Location`, ou nullptr. Cible par défaut des cheats. */
	static AHP_BuildableNest* FindNearest(const FVector& Location);

	/**
	 * Déclare la section « nests » du HUD de debug. Idempotent.
	 *
	 * Appelée au DÉMARRAGE DU MODULE, pas au premier nid : sinon « je n'ai pas encore posé de
	 * nid » et « le système de nids n'est pas chargé » donnent le même écran — c'est-à-dire rien.
	 * Un HUD de debug doit savoir dire « zéro ».
	 */
	static void EnsureDebugHudSection();

private:
	/** Le spawner possédé. SaveGame : s'il survit à la save on ne le recrée pas ; sinon BeginPlay le refait. */
	UPROPERTY(SaveGame)
	TObjectPtr<AHP_CreatureSpawner> mSpawner;

	void SpawnNestSpawner();

	/** Callback du timer d'accumulation. */
	void AccumulateStrength();

	FTimerHandle AccumulateTimerHandle;

	static TArray<TWeakObjectPtr<AHP_BuildableNest>> ActiveNests;
};
