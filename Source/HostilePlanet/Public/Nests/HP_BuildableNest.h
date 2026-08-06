#pragma once

#include "CoreMinimal.h"
#include "Buildables/FGBuildable.h"
#include "Nests/HP_NestComponent.h"
#include "HP_BuildableNest.generated.h"

class AFGCreature;
class AHP_CreatureSpawner;

/**
 * Le nid POSABLE : un bâtiment qui fait apparaître des créatures.
 *
 * Il ne porte plus la logique de nid — elle vit dans UHP_NestComponent, pour être partagée avec
 * les nids promus depuis les spawners déjà présents sur la carte (#31). Ce qui reste ici est ce
 * qu'un buildable est seul à savoir faire : exister dans le menu de construction, se poser, et
 * posséder son propre AHP_CreatureSpawner (le spawner vanilla réutilisé, cf.
 * docs/nid-buildable-spawner.md) qu'il détruit, créatures comprises, à son démantèlement.
 *
 * ⚠️ Un nid posé est un AFGBuildable : il COMPTE donc dans la grille de menace, comme n'importe
 * quel bâtiment du joueur. C'est bénin pour un outil de test posé à la main, et c'est l'une des
 * raisons pour lesquelles les nids de la carte sont des composants et non des buildables.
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

	/**
	 * Silhouette provisoire (mesh vanilla emprunté, posé en C++). Sans elle le nid était
	 * invisible une fois construit, donc introuvable sur le terrain.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HostilePlanet|Nest")
	TObjectPtr<class UStaticMeshComponent> Mesh;

	/** La logique de nid (jauge, faction, territoire, décision), partagée avec les nids de la carte. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HostilePlanet|Nest")
	TObjectPtr<UHP_NestComponent> Nest;

private:
	/** Le spawner possédé. SaveGame : s'il survit à la save on ne le recrée pas ; sinon BeginPlay le refait. */
	UPROPERTY(SaveGame)
	TObjectPtr<AHP_CreatureSpawner> mSpawner;

	void SpawnNestSpawner();
};
