#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_PanelCommand.generated.h"

/**
 * `/panel` — ouvre le panneau de dev à onglets (voir FHP_DevPanel).
 *
 * Sans argument : bascule. Retaper la même commande est plus rapide que de se souvenir de l'état
 * courant (même choix que `/hud`).
 *
 * Le raccourci clavier équivalent est **F7**, câblé dans FHP_ChatInputProcessor — la commande reste
 * utile pour forcer un état précis (`/panel off`) et pour la découvrabilité via l'autocomplétion.
 */
UCLASS()
class HOSTILEPLANET_API AHP_PanelCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_PanelCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
