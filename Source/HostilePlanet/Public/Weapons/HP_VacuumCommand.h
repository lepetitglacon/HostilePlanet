#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_VacuumCommand.generated.h"

/**
 * Cheats du chantier vacuum cleaner (#87).
 *
 *   /vacuum give
 *       met un vacuum cleaner dans l'inventaire, sans passer par l'atelier.
 *   /vacuum radius [cm]
 *       lit/règle le rayon d'aspiration de l'outil ÉQUIPÉ.
 *   /vacuum grip [offset X Y Z | rot P Y R]
 *       cale le mesh dans la main, valeurs à figer ensuite dans AHP_VacuumCleaner.
 */
UCLASS()
class HOSTILEPLANET_API AHP_VacuumCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_VacuumCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
