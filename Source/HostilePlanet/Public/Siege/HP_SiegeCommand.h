#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_SiegeCommand.generated.h"

/**
 * Cheat de la boucle de siège (étape 2) : /siege [n] | /siege stop
 *
 * Pilote AHP_SiegeSubsystem : lance des VAGUES autour du joueur (n créatures toutes les 2 s),
 * chacune focus sur le bâtiment le plus proche via UHP_SiegeComponent. /siege stop coupe les vagues.
 * Face tes bâtiments, /siege, et regarde les hordes déferler ; /siege stop quand tu en as assez.
 */
UCLASS()
class HOSTILEPLANET_API AHP_SiegeCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_SiegeCommand();

	/** Garde-fou : nombre max de créatures par vague. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet")
	int32 MaxSpawnCount = 50;

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
