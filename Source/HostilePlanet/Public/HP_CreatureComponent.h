#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HP_CreatureComponent.generated.h"

/**
 * Rôle d'une créature Hostile Planet (cf. README : Scout, Tank, Runner, Flying...).
 * On en ajoutera au fur et à mesure. Le rôle décide du comportement appliqué au spawn.
 */
UENUM(BlueprintType)
enum class EHPCreatureRole : uint8
{
	None,
	Runner,   // petit et rapide
	Flyer,    // vole (ignore le sol)
};

/**
 * Composant de comportement pour les créatures de Hostile Planet.
 *
 * Toute la logique custom vit ici, en C++. On l'attache EN CODE au spawn
 * (voir HP_SpawnCommand) -> pas besoin d'ouvrir l'éditeur.
 */
UCLASS(ClassGroup = (HostilePlanet), meta = (BlueprintSpawnableComponent))
class HOSTILEPLANET_API UHP_CreatureComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHP_CreatureComponent();

	/** Rôle appliqué au spawn. Défini en code (HP_SpawnCommand) ou dans un BP. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	EHPCreatureRole Role = EHPCreatureRole::Runner;

	// --- Réglages Runner ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Runner")
	float RunnerSpeedMultiplier = 4.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Runner")
	float RunnerScaleMultiplier = 0.5f;

	// --- Réglages Flyer ---
	/** Vitesse de vol (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Flyer")
	float FlySpeed = 1200.0f;

	/** Hauteur de décollage au spawn (cm au-dessus du point de spawn). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Flyer")
	float FlyTakeoffHeight = 800.0f;

protected:
	virtual void BeginPlay() override;
};
