#pragma once

#include "CoreMinimal.h"
#include "FGItemPickup_Spawnable.h"
#include "HP_LootPickup.generated.h"

/**
 * LE PICKUP DE LOOT DU MOD — la brique de notre système de butin (décision 2026-08-12).
 *
 * Hérite d'`AFGItemPickup_Spawnable` : sauvegarde, ramassage E, réplication et mesh d'item sont
 * hérités GRATUITEMENT — on ne répare que ce qui nous gênait (pattern katana/StunSpear) :
 *
 * - **Mobilité Movable partout** : le pickup vanilla a une racine Static, impossible à déplacer —
 *   c'est ce qui a fait échouer la première aspiration du vacuum (#87). Le nôtre se déplace.
 * - **Fontaine balistique** : `Launch(vitesse)` l'éjecte en arc (gravité intégrée à la main, arrêt
 *   au sol par trace) — la mort d'une créature « crache » son butin, celle d'un boss (#92) en
 *   crachera une pluie. Pas de simulation physique : une trajectoire pilotée est prévisible, bon
 *   marché, et ne peut pas s'endormir dans un mur.
 */
UCLASS()
class HOSTILEPLANET_API AHP_LootPickup : public AFGItemPickup_Spawnable
{
	GENERATED_BODY()

public:
	AHP_LootPickup();

	virtual void PostInitializeComponents() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Éjecte le pickup avec cette vitesse initiale (cm/s). Serveur uniquement. */
	void Launch(const FVector& InVelocity);

private:
	/** Vitesse de vol courante ; le vol s'arrête au contact du sol (ou après FlightMaxSeconds). */
	FVector FlightVelocity = FVector::ZeroVector;

	/** Garde-fou : au-delà, le pickup se pose où il est (trou dans la géométrie, monde absent…). */
	float FlightSecondsLeft = 0.f;

	bool bInFlight = false;
};
