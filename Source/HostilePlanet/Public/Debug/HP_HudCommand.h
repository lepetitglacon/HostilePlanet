#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_HudCommand.generated.h"

/**
 * Pilote le HUD de debug (FHP_DebugHud) :
 *
 *   /hud                  bascule l'affichage
 *   /hud on | off         force l'état
 *   /hud list             les sections déclarées et leur état
 *   /hud <section> on|off coupe ou rallume une section (ex: /hud threat off)
 *
 * La commande ne connaît AUCUNE section : elle ne fait que relayer des clés au HUD, qui les
 * reçoit des systèmes eux-mêmes. Ajouter un affichage de debug aux nids ne demandera donc pas
 * de toucher ce fichier — c'est tout l'intérêt du registre.
 */
UCLASS()
class HOSTILEPLANET_API AHP_HudCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_HudCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
