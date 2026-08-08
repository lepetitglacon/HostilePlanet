#pragma once

#include "CoreMinimal.h"
#include "Siege/HP_BuildableAttackComponent.h"
#include "HP_HogLikeBuildableAttackComponent.generated.h"

class UFGCreatureActionCharge;

/** Phase de combat d'une créature de type hog face à son bâtiment cible. */
enum class EHPSiegePhase : uint8
{
	/** Trop loin : on marche simplement vers la cible. */
	Approach,
	/** Proche : on tourne autour de la cible (feinte) avant de foncer. */
	Circle,
	/** On fonce (action Charge native du jeu, ou repli sprint maison). */
	Charge,
};

/**
 * LA FAÇON DE FRAPPER D'UN HOG (#78) : Approche -> Cercle -> Charge, en boucle — le feeling
 * vanilla. La charge réutilise l'action C++ du jeu (UFGCreatureActionCharge, récupérée sur la
 * créature) : vitesse, montages d'anim et knockback hérités. Le « tourner autour » n'existe pas
 * en C++ dans le jeu (Behavior Tree/EQS, binaires) : on le refait en orbite calculée.
 *
 * Tout le reste — ciblage, priorité, dégâts, cycle de vie — vit sur la classe de base
 * `UHP_BuildableAttackComponent` : une nouvelle espèce d'attaquant n'écrit que sa chorégraphie.
 */
UCLASS(ClassGroup = (HostilePlanet), meta = (BlueprintSpawnableComponent))
class HOSTILEPLANET_API UHP_HogLikeBuildableAttackComponent : public UHP_BuildableAttackComponent
{
	GENERATED_BODY()

public:
	UHP_HogLikeBuildableAttackComponent();

	virtual FString GetDebugStatus() override;

	// --- Combat : cercle puis charge (feeling vanilla) ----------------------

	/** Active la boucle Approche -> Cercle -> Charge. Si false : on fonce droit au but. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	bool bUseCirclingBehavior = true;

	/** Distance (cm) à la cible sous laquelle la créature arrête d'approcher et se met à tourner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	float ChargeRadius = 1500.f;

	/** Rayon (cm) de l'orbite décrite autour de la cible pendant la phase Cercle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	float CircleRadius = 900.f;

	/** Durée (s) de la phase Cercle avant de déclencher la charge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	float CircleDuration = 3.f;

	/** Pas angulaire (degrés) parcouru sur l'orbite à chaque boucle de décision. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	float CircleAngleStep = 45.f;

	/** Sécurité (s) : durée max d'une charge avant de repasser en Cercle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	float ChargeTimeout = 4.f;

	/** Distance (cm) au-delà de la cible visée par la charge, pour "traverser" au lieu de freiner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Combat")
	float ChargeOvershoot = 500.f;

protected:
	virtual void BeginPlay() override;

	virtual void UpdateCombat(AFGCreature* Creature, AFGCreatureController* Controller, AActor* Target, const FVector& OwnerLoc, float Now) override;

	virtual void OnTargetChanged(float Now) override;

	virtual void StopAttackLoop() override;

private:
	/** Change de phase et horodate le changement. */
	void SetPhase(EHPSiegePhase NewPhase, float Now);

	/** Envoie la créature au point suivant de son orbite autour de la cible. */
	void MoveAlongOrbit(AFGCreatureController* Controller, const FVector& OwnerLoc, const FVector& TargetLoc);

	/** Action Charge native du jeu portée par cette créature, ou nullptr si elle n'en a pas. */
	UFGCreatureActionCharge* GetChargeAction(AFGCreature* Creature, AFGCreatureController* Controller);

	/** Phase de combat courante et instant (temps de jeu) de son démarrage. */
	EHPSiegePhase Phase = EHPSiegePhase::Approach;
	float PhaseStartTime = 0.f;

	/** La charge a-t-elle déjà été lancée dans la phase Charge courante ? */
	bool bChargeStarted = false;

	/** Point visé par la charge en cours : figé au départ, pour une trajectoire RECTILIGNE. */
	FVector ChargeDestination = FVector::ZeroVector;

	/** Sens de rotation de l'orbite, tiré au hasard par créature (varie le rendu d'une horde). */
	bool bOrbitClockwise = false;

	/** Action Charge du jeu, résolue une fois (weak : elle appartient à la créature). */
	TWeakObjectPtr<UFGCreatureActionCharge> CachedChargeAction;
	bool bChargeActionResolved = false;
};
