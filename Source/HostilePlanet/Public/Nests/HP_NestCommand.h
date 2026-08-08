#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_NestCommand.generated.h"

class AFGCreature;
class UCommandSender;

/**
 * Commande de cheat des nids (Livraison A de docs/nid-buildable-spawner.md).
 *
 * Pose et pilote des AHP_CreatureSpawner au runtime — la mécanique que le futur
 * buildable nid réutilisera telle quelle. Usage en jeu :
 *
 *   /nest spawn [type]   pose un nid ~20 m devant le joueur (type par défaut : hog)
 *   /nest list           liste les nids HP : distance, actif, créatures vivantes,
 *                        et s'ils sont bien enregistrés au FGCreatureSubsystem
 *   /nest force          force les spawners à portée à spawner (debug, évite d'attendre)
 *   /nest clear          détruit tous les nids HP et leurs créatures
 *
 * Et sur le BUILDABLE nid (AHP_BuildableNest), posé depuis le menu de construction — le nid le
 * plus proche par défaut, `all` pour tous :
 *
 *   /nest attack               force un assaut du nid le plus proche, seuil ignore
 *   /nest scan [rayon_m]       compte les spawners vanilla charges, par espece (mesure pour #31)
 *   /nest debug show [on|off]  calque 3D : boite + mat + cercle de territoire sur chaque nid,
 *                              et les spawners vanilla en bleu (ancres candidates de #31)
 *   /nest auto on|off          fige ou relance l'accumulation des jauges
 *   /nest gate [n|on|off]      phase mini pour les assauts AUTOMATIQUES (0 = tout de suite)
 *   /nest strength <n> [all]   fixe la jauge de force (teste #32 sans attendre l'accumulation)
 *   /nest faction <f> [all]    neutre | foret | desert | grottes | marais
 */
UCLASS()
class HOSTILEPLANET_API AHP_NestCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_NestCommand();

	/** Table type -> classe de créature (mêmes clés que /spawn : "hog"...). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet")
	TMap<FString, TSubclassOf<AFGCreature>> CreatureClasses;

	/** Distance (cm) devant le joueur où poser le nid. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet")
	float NestDistance = 2000.f;

	/** Rayon (cm) dans lequel le nid fait apparaître ses créatures. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet")
	float NestSpawnRadius = 3000.f;

	/** Nombre de créatures par nid (min/max, tiré au sort par le spawner). */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet")
	int32 MinCreatures = 3;

	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet")
	int32 MaxCreatures = 5;

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;

private:
	EExecutionStatus HandleSpawn(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleList(UCommandSender* Sender);
	EExecutionStatus HandleForce(UCommandSender* Sender);
	EExecutionStatus HandleClear(UCommandSender* Sender);

	/** Filet de secours : AHP_DevUnlockSubsystem debloque normalement deja tout au chargement. */
	EExecutionStatus HandleUnlock(UCommandSender* Sender);

	/** `/nest attack` : force la decision d'assaut du nid le plus proche, seuil ignore. */
	EExecutionStatus HandleAttack(UCommandSender* Sender);

	/** `/nest kill` : détruit le nid le plus proche et laisse un soulagement régional (#37). */
	EExecutionStatus HandleKill(UCommandSender* Sender);

	/**
	 * `/nest gate [n|on|off]` : phase mini exigée pour les assauts AUTOMATIQUES.
	 *
	 * Le pendant de `/nest attack` : celui-ci force UN nid à la main et prouve la chaîne d'assaut ;
	 * celui-là ouvre le verrou et laisse l'ORCHESTRATEUR choisir, c'est-à-dire teste ce que le
	 * joueur subira vraiment. Sans lui, ce chemin ne s'observait qu'en phase 2 du Space Elevator.
	 */
	EExecutionStatus HandleGate(UCommandSender* Sender, const TArray<FString>& Arguments);

	/** `/nest biome` : quel biome le mod lit ici, et quelle faction il en tire (#31). */
	EExecutionStatus HandleBiome(UCommandSender* Sender);

	/** `/nest grudge [n] [faction]` : lit ou pose la rancune d'une faction (#37). */
	EExecutionStatus HandleGrudge(UCommandSender* Sender, const TArray<FString>& Arguments);

	/** `/nest pop [min] [max]` : population visée des spawners de la carte, réappliquée aussitôt. */
	EExecutionStatus HandlePopulation(UCommandSender* Sender, const TArray<FString>& Arguments);

	/** `/nest scan [rayon_m]` : compte les spawners deja poses par le jeu, par espece. */
	EExecutionStatus HandleScan(UCommandSender* Sender, const TArray<FString>& Arguments);

	/** `/nest strength <n> [all]` et `/nest faction <f> [all]` — nid le plus proche par défaut. */
	EExecutionStatus HandleNestProperty(UCommandSender* Sender, const FString& Property, const TArray<FString>& Arguments);
};
