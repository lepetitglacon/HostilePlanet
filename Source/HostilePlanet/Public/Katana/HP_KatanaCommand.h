#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_KatanaCommand.generated.h"

/**
 * Cheats du chantier katana.
 *
 *   /katana wave [portee_cm] [vitesse_cm_s] [degats] [demi_largeur_cm]
 *       l'onde de coupe nue, sans posséder l'arme.
 *       ex : /katana wave 1000 2500 50 200 -> mk3 qui one-shot les hogs
 *   /katana salve [on|off]
 *       le coup du katana ÉQUIPÉ lance (ou non) une onde — le futur mk2, testable avant lui.
 *   /katana grip [offset X Y Z | rot P Y R]
 *       cale le mesh dans la main, valeurs à figer ensuite dans AHP_Katana.
 */
UCLASS()
class HOSTILEPLANET_API AHP_KatanaCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_KatanaCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
