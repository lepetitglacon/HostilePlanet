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
 * APPROCHE ACTUELLE, SANS PARI : le vanilla drope comme il l'a toujours fait, et nous
 * CONVERTISSONS chaque pickup runtime en `AHP_LootPickup` — même stack, même endroit, petit
 * bond de fontaine — puis détruisons l'original. Aucune réflexion, aucun CDO, aucun hook de
 * mort : si le vanilla drope, nous convertissons ; s'il ne drope pas, il n'y avait rien à
 * convertir. Le butin ATTACHÉ à un cadavre est laissé tel quel tant qu'il y est accroché
 * (le détacher arracherait la viande des corps).
 *
 * LE DÉCLENCHEUR EST UN VRAI HOOK (demande du 2026-08-12) : `UWorld::AddOnActorSpawnedHandler`
 * nous appelle à CHAQUE spawn d'acteur — on filtre les pickups et on convertit un quart de
 * seconde plus tard (le temps que le jeu finisse d'initialiser le pickup et, pour la viande de
 * cadavre, de l'attacher au corps — l'attache est notre signal d'exclusion). Un acteur SPAWNÉ
 * est runtime par définition : les baies/limaces placées dans la carte ne passent jamais par
 * là. Le balayage lent, lui, reste comme FILET (un hook raté ne coûte qu'un délai) et porte
 * les hitbox fantômes.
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
	/** Période (s) du balayage-filet (hitbox fantômes + conversions que le hook aurait ratées). */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Loot")
	float SweepPeriod = 5.f;

	/** Délai (s) entre le spawn vu par le hook et la conversion — laisse le jeu initialiser le
	 *  pickup et attacher la viande de cadavre à son corps (notre signal d'exclusion). */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Loot")
	float ConvertDelay = 0.25f;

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
	/** Le hook : chaque acteur spawné passe ici ; les pickups partent en file de conversion. */
	void OnActorSpawned(AActor* SpawnedActor);

	/** Vide la file : convertit ce qui est encore là, posé, ni attaché ni aspiré. */
	void ProcessPendingConversions();

	/** Convertit UN pickup vanilla en AHP_LootPickup (même stack, petit bond). */
	bool ConvertPickup(class AFGItemPickup* Pickup);

	/** Le filet : hitbox fantômes + conversions que le hook aurait ratées. */
	void Sweep();

	/** Les pickups vus par le hook, en attente de leur conversion différée. */
	TArray<TWeakObjectPtr<class AFGItemPickup>> PendingConversions;

	FDelegateHandle ActorSpawnedHandle;
	FTimerHandle SweepTimerHandle;
	FTimerHandle ConvertTimerHandle;
};
