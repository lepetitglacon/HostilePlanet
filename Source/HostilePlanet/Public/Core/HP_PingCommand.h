#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_PingCommand.generated.h"

/**
 * Commande de test (POC v0) : /hp
 *
 * Ne fait rien d'autre que repondre dans le chat. Sert de "hello world" pour
 * verifier que tout le pipeline fonctionne : C++ compile -> SML charge le mod
 * -> le module racine enregistre la commande -> elle repond in-game.
 *
 * Aucune dependance a un asset Blueprint, donc testable immediatement.
 */
UCLASS()
class HOSTILEPLANET_API AHP_PingCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_PingCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
