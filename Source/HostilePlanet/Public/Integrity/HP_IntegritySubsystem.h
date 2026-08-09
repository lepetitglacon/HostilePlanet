#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "FGSaveInterface.h"
#include "HP_IntegritySubsystem.generated.h"

class UHP_BuildingHealthComponent;

/**
 * L'état d'un bâtiment abîmé, gardé hors de lui.
 *
 * Deux façons de le retrouver, et les deux servent :
 *
 *   - `BuildingKey`, le chemin d'objet de l'acteur : la seule qui marche quand l'acteur n'existe
 *     PLUS en mémoire (cellule déchargée) ;
 *   - `Building`, la référence directe : la seule fiable au rechargement d'une sauvegarde, où le
 *     jeu restaure lui-même l'acteur et rebranche les pointeurs sérialisés.
 *
 * Garder les deux coûte huit octets par bâtiment ABÎMÉ — c'est-à-dire rien — et évite de parier
 * sur une seule hypothèse non vérifiée.
 */
USTRUCT()
struct FHP_IntegritySaveData
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FName BuildingKey;

	UPROPERTY(SaveGame)
	TObjectPtr<AActor> Building = nullptr;

	UPROPERTY(SaveGame)
	float Health = 0.f;

	UPROPERTY(SaveGame)
	float MaxHealth = 100.f;
};

/**
 * La mémoire des bâtiments abîmés (#43).
 *
 * ON STOCKE L'EXCEPTION, PAS LA NORME. Une base de 5 000 bâtiments intacts ne doit peser aucune
 * entrée : un bâtiment n'apparaît ici qu'à partir du moment où il a pris un coup, et il en
 * disparaît dès qu'il est réparé à 100 %. Le coût du système suit donc les DÉGÂTS, pas la taille
 * de l'usine.
 *
 * POURQUOI CE N'EST PAS QU'UNE AFFAIRE DE SAUVEGARDE — c'est la leçon exacte des nids en v0.2. Un
 * `UHP_BuildingHealthComponent` est attaché en code : il n'est jamais sérialisé, et surtout il
 * MEURT AVEC SA CELLULE quand le world partition décharge la zone. Sans mémoire extérieure, un
 * mineur abîmé redevient neuf dès qu'on s'en éloigne — ce qui viderait de son sens tout le
 * harcèlement hors champ que la v0.3 cherche à produire.
 *
 * L'intégrité appartient donc au BÂTIMENT EN TANT QUE LIEU, pas à son composant. Le composant la
 * lit en arrivant, la rend en partant ; la sauvegarde n'est qu'un aplatissement de cette mémoire.
 *
 * ÉCART ASSUMÉ AVEC L'ÉNONCÉ DE #43 : la carte proposait « un pool d'intégrité par cellule de
 * grille + la liste des IDs cassés ». Une seule table des bâtiments abîmés suffit et se lit mieux ;
 * découper par cellule n'apporterait quelque chose que si le nombre d'abîmés devenait ingérable,
 * or il est déjà borné par ce que les créatures ont eu le temps de casser.
 */
UCLASS()
class HOSTILEPLANET_API AHP_IntegritySubsystem : public AModSubsystem, public IFGSaveInterface
{
	GENERATED_BODY()

public:
	static AHP_IntegritySubsystem* Get(const UObject* WorldContext);

	// Begin IFGSaveInterface
	virtual bool ShouldSave_Implementation() const override { return true; }
	virtual void PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void PostSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PreLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void GatherDependencies_Implementation(TArray<UObject*>& out_dependentObjects) override {}
	virtual bool NeedTransform_Implementation() override { return false; }
	// End IFGSaveInterface

	/** Identité stable d'un bâtiment, valable même quand l'acteur n'est plus chargé. */
	static FName MakeBuildingKey(const AActor* Building);

	/** Rend à ce composant l'intégrité gardée pour son bâtiment. Sans entrée connue, ne fait rien. */
	void RestoreInto(UHP_BuildingHealthComponent* Health);

	/** Recueille l'état d'un composant : dégâts subis, réparation, ou départ en déchargement. */
	void Remember(const UHP_BuildingHealthComponent* Health);

	/** Le bâtiment est intact : il sort de la mémoire (on ne stocke que l'exception). */
	void Forget(const AActor* Building);

	/** Bâtiments abîmés connus, chargés ou non. C'est la liste que lira le poste de maintenance (#60). */
	const TMap<FName, FHP_IntegritySaveData>& GetDamaged() const { return Damaged; }

	int32 GetDamagedCount() const { return Damaged.Num(); }

	/**
	 * Le bâtiment LE PLUS ABÎMÉ dans un rayon, ou nullptr s'il n'y en a aucun.
	 *
	 * Le plus abîmé et non le plus proche : à kits égaux, remettre en route une machine à 10 %
	 * rend dix fois plus de production qu'une machine à 90 %. C'est le seul tri qui se justifie
	 * pour un réparateur automatique.
	 *
	 * La requête vit ICI et pas chez l'appelant parce qu'ils sont déjà trois à en avoir besoin —
	 * l'agent d'entretien, la vue `/repair list`, et l'UI du poste. Une seule définition de « le
	 * plus abîmé », sinon les trois finiront par ne pas désigner le même bâtiment.
	 *
	 * `OutHealth` reçoit le composant de la cible, déjà résolu — l'appelant a besoin du prix juste
	 * après, autant ne pas le rechercher deux fois. Il peut être nul si seul le registre se
	 * souvient du bâtiment : c'est à l'appelant de décider s'il le recrée.
	 */
	AActor* FindMostDamagedNear(const FVector& Origin, float Radius,
		UHP_BuildingHealthComponent*& OutHealth, const AActor* Ignore = nullptr) const;

	// --- Prix d'une remise a neuf (#45, #46) ---------------------------------

	/**
	 * Kits pour remonter ce bâtiment de 0 à 100 %, selon la PHASE où le jeu l'a débloqué.
	 *
	 * POURQUOI PAS LA VALEUR DES MATÉRIAUX. Le premier jet additionnait les points AWESOME des
	 * ingrédients de construction et en prenait 10 %. Élégant sur le papier, absurde en jeu : un
	 * constructeur revenait à **44 kits**. La division se faisait par la valeur d'un kit, or notre
	 * item n'est pas dans la table du collecteur — le jeu lui donne 0 point, la garde `Max(1, ...)`
	 * transformait ça en 1, et diviser par 1 rendait la fraction sans effet.
	 *
	 * La phase de déblocage est une bien meilleure mesure, et pas seulement parce qu'elle est
	 * robuste : elle dit ce qu'un bâtiment REPRÉSENTE dans la progression, pas ce qu'il pèse en
	 * matières premières. Un constructeur de début de partie doit se réparer avec ce qu'on a sous
	 * la main ; une usine de fin de partie doit coûter. Cinq paliers, une échelle qui se retient :
	 * 1, 2, 5, 10, 50.
	 */
	int32 GetRepairCostInKits(const AActor* Building);

	// --- Retour visuel des dégâts (#44) -------------------------------------

	/**
	 * Distance (cm) au-delà de laquelle un bâtiment abîmé n'affiche plus rien. 80 m : la fumée reste
	 * visible du bout d'une grande allée, et le budget ne dépend pas de la taille de l'usine.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Integrity")
	float VfxVisibleDistance = 8000.f;

	/**
	 * Nombre maximum d'effets allumés en même temps. Garde-fou dur : une base entière ravagée
	 * n'allume pas trois cents panaches. Les plus proches gagnent.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Integrity")
	int32 VfxMaxSimultaneous = 24;

	/** Coût par phase de déblocage (indice 0 = phase 1). Au-delà, la dernière entrée s'applique. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Integrity")
	TArray<int32> RepairCostByPhase = { 1, 2, 5, 10, 50 };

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
	/** Indexé par clé et non par pointeur : l'acteur peut ne plus exister au moment où l'on lit. */
	TMap<FName, FHP_IntegritySaveData> Damaged;

	/**
	 * Recette de construction → palier technologique, construit une fois.
	 *
	 * Le jeu ne sait pas remonter d'une recette au schematic qui la débloque : il faut parcourir
	 * TOUS les schematics et lire leurs déblocages. Une fois, au premier calcul de prix — pas à
	 * chaque réparation, ni au démarrage (le gestionnaire de schematics n'existe pas encore).
	 */
	TMap<TSubclassOf<class UFGRecipe>, int32> RecipeTechTier;
	bool bTechTiersBuilt = false;

	void BuildRecipeTechTiers();

	/**
	 * Allume/éteint les effets de dégâts, à 2 Hz, sur le SEUL registre des abîmés.
	 *
	 * Une boucle unique pour tout le mod plutôt qu'un tick par bâtiment : le coût suit les dégâts,
	 * pas la taille de l'usine, et il n'y a rien à enregistrer quand une machine casse ou guérit.
	 * Voir `UHP_IntegrityVfxComponent` pour l'écart assumé avec `IFGSignificanceInterface`.
	 */
	void VfxTick();

	FTimerHandle VfxTimerHandle;

	UPROPERTY(SaveGame)
	TArray<FHP_IntegritySaveData> SavedDamaged;
};
