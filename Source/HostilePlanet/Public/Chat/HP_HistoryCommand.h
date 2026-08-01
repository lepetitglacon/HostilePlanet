#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_HistoryCommand.generated.h"

/**
 * Commande de DEV : /hist
 *
 * Affiche l'historique des commandes enregistré par UHP_ChatDevSubsystem, et permet de le vider.
 * Sert de cheat de vérification ("les cheats d'abord") : on prouve que le hook ChatMessageEntered
 * enregistre bien les messages, indépendamment de l'interception clavier Haut/Bas/Tab.
 *
 * Usage : /hist            -> liste l'historique
 *         /hist clear      -> vide l'historique
 */
UCLASS()
class HOSTILEPLANET_API AHP_HistoryCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_HistoryCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
