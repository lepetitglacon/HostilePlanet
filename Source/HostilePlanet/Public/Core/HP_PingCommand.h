#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_PingCommand.generated.h"

/**
 * Commande racine du mod : /hp [sous-commande]
 *
 * Sans argument, repond simplement dans le chat. Sert de "hello world" pour
 * verifier que tout le pipeline fonctionne : C++ compile -> SML charge le mod
 * -> le module racine enregistre la commande -> elle repond in-game.
 *
 * Sous-commandes :
 *   /hp              -> ping
 *   /hp rifle        -> met le fusil de precision et ses munitions dans l'inventaire
 *   /hp rifle status -> diagnostic de l'arme equipee (etat, munitions, attache)
 *
 * IMPORTANT : c'est la SEULE commande qui doit s'appeler "hp". SML enregistre
 * le premier venu et ignore silencieusement les suivants
 * (AChatCommandSubsystem::RegisterCommand) : deux classes nommees "hp" et l'une
 * des deux disparait sans le moindre message d'erreur. Toute nouvelle feature
 * pilotee par /hp passe donc par une sous-commande ajoutee ici.
 */
UCLASS()
class HOSTILEPLANET_API AHP_PingCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_PingCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;

private:
	/** /hp rifle [status] : donne le fusil de precision, ou diagnostique l'arme equipee. */
	EExecutionStatus HandleRifle(UCommandSender* Sender, const TArray<FString>& Arguments);
};
