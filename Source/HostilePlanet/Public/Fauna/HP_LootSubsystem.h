#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "Fauna/HP_LootTypes.h"
#include "HP_LootSubsystem.generated.h"

/**
 * LE SYSTÈME DE LOOT DU MOD (décision 2026-08-12, approche révisée le jour même).
 *
 * PREMIÈRE APPROCHE, ABANDONNÉE : couper le drop vanilla (`mItemToDrop`, par réflexion sur les
 * CDO) et rejouer le butin à la mort via `DeathDelegate`. Résultat en jeu : PLUS AUCUN loot.
 * Trois angles morts structurels — les valeurs des CDO sont invérifiables localement (assets
 * placeholders), une créature tuée avant le balayage qui la branche ne drope RIEN (ni vanilla ni
 * nous), et `mItemToDrop` est une classe d'ACTEUR pickup, pas un item. Trop de paris empilés.
 *
 * APPROCHE ACTUELLE, SANS PARI : le vanilla drope comme il l'a toujours fait, et le balayage
 * CONVERTIT chaque pickup runtime fraîchement posé en `AHP_LootPickup` — même stack, même
 * endroit, petit bond de fontaine — puis détruit l'original. Aucune réflexion, aucun CDO,
 * aucun hook de mort : si le vanilla drope, nous convertissons ; s'il ne drope pas, il n'y
 * avait rien à convertir. Le discriminant reste `RF_WasLoaded` (les baies/limaces placées dans
 * la carte ne sont jamais touchées), et le butin ATTACHÉ à un cadavre est laissé tel quel tant
 * qu'il y est accroché (le détacher arracherait la viande des corps).
 *
 * S'Y AJOUTENT :
 * - **`SpawnLootFountain(position, table)`** : la brique multi-drops des boss (#92) et des
 *   nids (#65) — N lignes de table, N pickups qui giclent en arc.
 * - **Les hitbox fantômes** : tout loot runtime ignore les Pawns — les tas de viande ne
 *   bloquent plus le passage. Le sol le porte toujours, le ramassage E marche toujours.
 *
 * POURQUOI PAS LE FAUNADIRECTOR : son BeginPlay est volontairement vide depuis l'enquête crash
 * de la v0.3 et il est en plein chantier targeting. Ici tout vit seul et ne dépend de rien.
 */
UCLASS()
class HOSTILEPLANET_API AHP_LootSubsystem : public AModSubsystem
{
	GENERATED_BODY()

public:
	/** Période (s) du balayage — c'est aussi le délai max avant qu'un drop vanilla se convertisse. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Loot")
	float SweepPeriod = 1.5f;

	/** Vitesse verticale de la fontaine (cm/s), avec sa dispersion horizontale. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Loot")
	float FountainUpSpeed = 450.f;

	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Loot")
	float FountainSideSpeed = 220.f;

	/** Le petit bond d'un pickup converti — assez pour se voir, pas assez pour partir loin. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Loot")
	float ConvertPopSpeed = 200.f;

	/**
	 * Crache le butin de la table à cette position, en fontaine.
	 * LA porte d'entrée des boss (#92) : N lignes = N pickups qui giclent.
	 */
	void SpawnLootFountain(const FVector& Location, const FHP_LootTable& Table);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Un balayage : conversion des drops vanilla fraîchement posés + hitbox fantômes. */
	void Sweep();

	FTimerHandle SweepTimerHandle;
};
