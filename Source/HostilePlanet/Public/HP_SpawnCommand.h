#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_SpawnCommand.generated.h"

class AFGCreature;

/**
 * Commande de cheat (POC v1) : fait apparaître des créatures autour du joueur.
 *
 * Usage en jeu :  /spawn <type> [nombre]
 *   ex : /spawn hog 5
 *
 * Les types disponibles sont définis dans CreatureClasses (à remplir dans un
 * Blueprint enfant de cette classe). On peut y mettre les créatures du jeu
 * OU ses propres créatures (BP héritant de AFGCreature) = "nouveaux mobs".
 */
UCLASS()
class HOSTILEPLANET_API AHP_SpawnCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_SpawnCommand();

	/** Table type -> classe de créature. Clés en minuscules recommandées (ex: "hog"). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet")
	TMap<FString, TSubclassOf<AFGCreature>> CreatureClasses;

	/** Rayon (cm) du cercle de spawn autour du joueur. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet")
	float SpawnRadius = 800.f;

	/** Garde-fou POC : nombre max de créatures par commande. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet")
	int32 MaxSpawnCount = 50;

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
