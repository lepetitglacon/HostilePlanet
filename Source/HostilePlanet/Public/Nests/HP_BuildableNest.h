#pragma once

#include "CoreMinimal.h"
#include "Buildables/FGBuildable.h"
#include "HP_BuildableNest.generated.h"

class AFGCreature;
class AHP_CreatureSpawner;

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

private:
	/** Le spawner possédé. SaveGame : s'il survit à la save on ne le recrée pas ; sinon BeginPlay le refait. */
	UPROPERTY(SaveGame)
	TObjectPtr<AHP_CreatureSpawner> mSpawner;

	void SpawnNestSpawner();
};
