#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HP_BuildingHealthComponent.generated.h"

/** Diffusé quand un bâtiment est détruit par la boucle de siège (pour futurs feedbacks : Threat, score...). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHPOnBuildingDestroyed, AActor*, Building);

/**
 * HP d'un bâtiment pour la boucle de siège (module gameplay visible).
 *
 * Les AFGBuildable du jeu n'ont AUCUN HP natif : on ajoute donc les nôtres via ce composant,
 * attaché EN CODE (FindOrAdd) au bâtiment la première fois qu'il prend des dégâts → code-first,
 * pas d'éditeur.
 *
 * À 0 HP, on détruit proprement le bâtiment via IFGDismantleInterface::Execute_Dismantle
 * (nettoie connexions/circuits/effets), pas un Destroy() brut.
 */
UCLASS(ClassGroup = (HostilePlanet), meta = (BlueprintSpawnableComponent))
class HOSTILEPLANET_API UHP_BuildingHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHP_BuildingHealthComponent();

	/** Récupère le composant HP du bâtiment, en le créant/attachant en code s'il n'existe pas encore. */
	static UHP_BuildingHealthComponent* FindOrAdd(AActor* Building);

	/** Points de vie max du bâtiment. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet")
	float MaxHealth = 100.f;

	UFUNCTION(BlueprintCallable, Category = "HostilePlanet")
	float GetHealth() const { return CurrentHealth; }

	UFUNCTION(BlueprintCallable, Category = "HostilePlanet")
	float GetMaxHealth() const { return MaxHealth; }

	/**
	 * Inflige des dégâts. Détruit (dismantle) le bâtiment si les HP tombent à 0.
	 * Renvoie true si le bâtiment a été détruit par ce coup.
	 */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet")
	bool ApplyDamage(float Amount);

	/** Diffusé au moment de la destruction (avant le dismantle effectif). */
	UPROPERTY(BlueprintAssignable, Category = "HostilePlanet")
	FHPOnBuildingDestroyed OnBuildingDestroyed;

protected:
	virtual void BeginPlay() override;

private:
	/** Met CurrentHealth à MaxHealth une seule fois (robuste quel que soit l'ordre BeginPlay/registration). */
	void EnsureInitialized();

	UPROPERTY()
	float CurrentHealth = 0.f;

	bool bInitialized = false;
};
