#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HP_NestComponent.generated.h"

class AFGCreature;
class AFGCreatureSpawner;

/**
 * Faction du nid. Un biome = une faction = un set de créatures (README, v0.5).
 *
 * L'enum existe alors que rien ne la lit encore : c'est une donnée de sauvegarde et de placement,
 * la faire apparaître plus tard obligerait à migrer des nids déjà posés.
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
 * CE QUI FAIT D'UN ENDROIT UN NID : une jauge de force, une faction, un territoire, et la
 * décision d'attaquer. Attaché EN CODE, à n'importe quel acteur.
 *
 * POURQUOI UN COMPOSANT ET PLUS UN BUILDABLE — la logique vivait dans `AHP_BuildableNest`, ce qui
 * marchait tant que les seuls nids étaient ceux que le joueur pose. Or la carte contient déjà des
 * centaines de `AFGCreatureSpawner` posés par Coffee Stain, et ce sont eux les vrais nids du jeu
 * (#31). Deux façons de les utiliser :
 *
 *   - poser un buildable à côté de chacun → deux systèmes de spawn au même endroit, donc des
 *     créatures en double, et des centaines d'AFGBuildable qui viendraient POLLUER LA GRILLE DE
 *     MENACE (un nid compterait comme un bâtiment du joueur) ;
 *   - ou attacher ce composant au spawner existant → il garde sa gestion de créatures (spawn,
 *     despawn par distance, respawn en jours), on n'ajoute que ce qui manque.
 *
 * La deuxième, évidemment. C'est le même geste que `UHP_BuildingHealthComponent` et
 * `UHP_TurretComponent` : on n'écrit pas un acteur, on ajoute une capacité à un acteur existant.
 *
 * ⚠️ L'ACCUMULATION N'EST PAS PILOTÉE ICI. Le composant expose `AccumulateStrength(DeltaSeconds)`
 * et `AHP_NestDirector` l'appelle en tourniquet. Un timer par nid coûterait, à plusieurs centaines
 * de nids, plusieurs centaines de réveils par seconde pour faire avancer des jauges qui bougent
 * de 0,02 par seconde — exactement l'erreur que la grille de menace a corrigée en #18.
 */
UCLASS(ClassGroup = (HostilePlanet), meta = (BlueprintSpawnableComponent))
class HOSTILEPLANET_API UHP_NestComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHP_NestComponent();

	/** Récupère le nid de cet acteur, en l'attachant en code s'il n'en a pas. */
	static UHP_NestComponent* FindOrAdd(AActor* Owner);

	/** Tous les nids vivants. Weak : le registre n'empêche rien d'être détruit. */
	static const TArray<TWeakObjectPtr<UHP_NestComponent>>& GetAll();

	/** Nid le plus proche, ou nullptr. Cible par défaut des cheats. */
	static UHP_NestComponent* FindNearest(const FVector& Location);

	/** Un `AFGCreature` de cette classe est-il hostile ? (filtre de promotion des spawners) */
	static bool IsHostileCreatureClass(const TSubclassOf<AFGCreature>& CreatureClass);

	static FString FactionToString(EHP_NestFaction InFaction);

	// --- Jauge de force ------------------------------------------------------
	// La monnaie du nid : elle monte avec la pression du joueur autour (#32), une attaque la
	// DÉPENSE (#33). Un nid n'attaque donc pas quand un timer sonne mais quand il en a les
	// moyens, et il en ressort affaibli — ce qui espace les vagues sans aucun cooldown à régler.

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|Nest")
	float Strength = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest")
	float MaxStrength = 100.f;

	UPROPERTY(SaveGame, EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest")
	EHP_NestFaction Faction = EHP_NestFaction::Neutral;

	/**
	 * Rayon (cm) du territoire, DISTINCT du rayon de spawn : « jusqu'où la présence du joueur me
	 * nourrit » (#32) et « jusqu'où ma destruction soulage » (#37), pas « où mes créatures
	 * apparaissent ». Les confondre donnerait des nids ignorant une usine posée à 100 m.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest")
	float TerritoryRadius = 15000.f;

	// --- Accumulation (#32) --------------------------------------------------

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest|Accumulation")
	float StrengthPerSecond = 0.02f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest|Accumulation")
	float StrengthPerThreatPerSecond = 0.01f;

	/** Interrupteur GLOBAL de test (`/nest auto on|off`), non sauvegardé. */
	static bool bAccumulationEnabled;

	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Nest|Accumulation")
	float LastGainPerSecond = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Nest|Accumulation")
	float LastThreatSample = 0.f;

	// --- Décision d'attaque (#33) --------------------------------------------

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest|Attack")
	float AttackThreshold = 50.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest|Attack")
	float StrengthPerCreature = 10.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest|Attack")
	int32 MaxCreaturesPerAssault = 6;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "HostilePlanet|Nest|Attack")
	float AttackRange = 60000.f;

	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Nest|Attack")
	FIntPoint LastTargetCell = FIntPoint::ZeroValue;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|Nest|Attack")
	int32 AssaultCount = 0;

	/**
	 * Le nid est-il issu d'un spawner déjà présent sur la carte (par opposition à un nid posé par
	 * le joueur) ? Sert à ne pas confondre les deux dans les cheats et le HUD.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Nest")
	bool bFromWorldSpawner = false;

	// --- Opérations ----------------------------------------------------------

	/** Fait progresser la jauge de `DeltaSeconds`. Appelé par le tourniquet du director. */
	void AccumulateStrength(float DeltaSeconds);

	float SetStrength(float NewStrength);
	float AddStrength(float Delta);

	UFUNCTION(BlueprintPure, Category = "HostilePlanet|Nest")
	float GetStrength() const { return Strength; }

	UFUNCTION(BlueprintPure, Category = "HostilePlanet|Nest")
	float GetStrengthFraction() const { return (MaxStrength > 0.f) ? FMath::Clamp(Strength / MaxStrength, 0.f, 1.f) : 0.f; }

	bool IsInTerritory(const FVector& Location) const;

	/** Position du nid = celle de son acteur porteur. */
	FVector GetNestLocation() const;

	/**
	 * Choisit une cellule cible dans la grille de menace. False s'il n'y a rien à attaquer.
	 *
	 * `OutScore` est l'OPPORTUNITÉ de ce nid : empreinte de la cible divisée par la distance. Elle
	 * sort d'ici parce que le director en a besoin pour arbitrer — sans elle il ne peut trier que
	 * par force, et quand tous les nids plafonnent, « le plus fort » ne veut plus rien dire.
	 */
	bool ChooseTargetCell(FIntPoint& OutCell, FVector& OutLocation, float& OutScore) const;

	/** Meilleur score d'opportunité, 0 si le nid n'a rien à attaquer à portée. */
	float GetBestTargetScore() const;

	/** Tente un assaut ; `bForce` ignore le seuil. Renvoie l'effectif envoyé. */
	int32 TryLaunchAssault(bool bForce = false);

	/** Créatures vivantes du spawner rattaché. */
	int32 GetAliveCreatureCount() const;

	// ⚠️ CORPS DANS LE .CPP, et pas en ligne ici. Affecter un `TWeakObjectPtr` exige le type
	// COMPLET, or `AFGCreatureSpawner` n'est que déclaré plus haut. Tant qu'un autre en-tête
	// incluait le vrai avant celui-ci dans le même blob de compilation unifiée, ça passait —
	// ajouter un fichier ailleurs dans le module a suffi à changer cet ordre et à révéler le
	// défaut. Inclure l'en-tête du spawner ici marcherait aussi, mais alourdirait tout ce qui
	// inclut les nids pour deux accesseurs.

	/** Rattache le spawner qui fournit les créatures de ce nid. */
	void SetLinkedSpawner(AFGCreatureSpawner* Spawner);

	AFGCreatureSpawner* GetLinkedSpawner() const;

	// --- Corps destructible (chemin légitime de destruction) -------------------

	/**
	 * Pose le corps frappable du nid (`AHP_NestBody`) s'il n'existe pas encore. Appelé par le
	 * tourniquet de promotion du director — pas par BeginPlay, qui court AVANT que le director ait
	 * posé `bFromWorldSpawner` et la faction.
	 */
	void EnsureBody();

	void DestroyBody();

	/** Interrupteur global (`/nest body on|off`), non sauvegardé. ON par défaut : les nids se voient. */
	static bool bNestBodiesEnabled;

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

private:
	/** Le spawner qui produit les créatures : le spawner vanilla porteur, ou celui du buildable. */
	TWeakObjectPtr<AFGCreatureSpawner> LinkedSpawner;

	/** Le corps frappable. Weak : il peut mourir de son côté (destruction à l'arme). */
	TWeakObjectPtr<class AHP_NestBody> Body;

	static TArray<TWeakObjectPtr<UHP_NestComponent>> ActiveNests;
};
