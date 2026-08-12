#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "Fauna/HP_LootTypes.h"
#include "HP_LootSubsystem.generated.h"

class AFGCreature;

/**
 * LE SYSTÈME DE LOOT DU MOD (décision 2026-08-12) — le vanilla n'est pas overridable proprement
 * (SpawnDeathItem est un event Blueprint, les pickups sont Static), donc on reprend la main.
 *
 * TROIS RESPONSABILITÉS :
 *
 * 1. **Remplacer le drop de mort des hostiles.** Le balayage repère chaque créature hostile,
 *    se branche sur son `DeathDelegate`, et CAPTURE le `mItemToDrop` vanilla de l'espèce avant
 *    de le couper (réflexion — le même mur `protected` que `/fauna loot clean`). À la mort,
 *    c'est NOTRE fontaine qui crache le butin : des `AHP_LootPickup` éjectés en arc. Parité
 *    automatique : une espèce inconnue drope ce qu'elle a toujours dropé, en version aspirable.
 *    (Le butin ATTACHÉ au corps — la viande sur le cadavre — reste vanilla pour l'instant : il
 *    fonctionne, le vacuum l'aspire, on ne casse pas ce qui marche.)
 *
 * 2. **La fontaine, en API publique.** `SpawnLootFountain(position, table)` : c'est la brique
 *    que les boss (#92, plusieurs drops) et les nids (#65) réutiliseront telle quelle.
 *
 * 3. **Les hitbox fantômes** (ex-HP_LootGhostSubsystem, absorbé) : tout loot runtime devient
 *    transparent aux Pawns — les tas de viande ne bloquent plus le passage. Le sol le porte
 *    toujours, le ramassage E marche toujours, les placés dans la carte ne sont pas touchés.
 *
 * POURQUOI PAS LE FAUNADIRECTOR : son BeginPlay est volontairement vide depuis l'enquête crash
 * de la v0.3 et il est en plein chantier targeting. Ici tout vit seul et ne dépend de rien.
 *
 * ⚠️ CDO : couper `mItemToDrop` sur le CDO d'une espèce persiste jusqu'à la fermeture du JEU,
 * pas de la partie. D'où la capture dans une map STATIQUE de processus : après un save/load,
 * les tables capturées survivent alors que les CDO sont déjà vidés.
 */
UCLASS()
class HOSTILEPLANET_API AHP_LootSubsystem : public AModSubsystem
{
	GENERATED_BODY()

public:
	/** Période (s) du balayage (hitbox + branchement des créatures). Bon marché. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Loot")
	float SweepPeriod = 5.f;

	/** Vitesse verticale de la fontaine (cm/s), avec sa dispersion horizontale. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Loot")
	float FountainUpSpeed = 450.f;

	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Loot")
	float FountainSideSpeed = 220.f;

	/**
	 * Crache le butin de la table à cette position, en fontaine.
	 * LA porte d'entrée des boss (#92) : N lignes = N pickups qui giclent.
	 */
	void SpawnLootFountain(const FVector& Location, const FHP_LootTable& Table);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Un balayage : hitbox fantômes + branchement des créatures hostiles pas encore vues. */
	void Sweep();

	/** Branche une créature : capture de la table d'espèce, coupe du drop vanilla, DeathDelegate. */
	void HookCreature(AFGCreature* Creature);

	/** La mort d'une créature branchée : fontaine à l'emplacement du corps. */
	UFUNCTION()
	void OnCreatureDied(AActor* DeadActor);

	/** Créatures déjà branchées (nettoyées paresseusement quand elles meurent/disparaissent). */
	TSet<TWeakObjectPtr<AActor>> HookedCreatures;

	FTimerHandle SweepTimerHandle;
};
