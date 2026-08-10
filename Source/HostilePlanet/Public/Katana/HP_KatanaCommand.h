#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_KatanaCommand.generated.h"

/**
 * Cheat du chantier katana : pilote l'onde de coupe SANS posséder l'arme,
 * pour valider la mécanique isolément avant de la brancher sur l'équipement.
 *
 * Usage en jeu :  /katana wave [portee_cm] [vitesse_cm_s] [degats] [demi_largeur_cm]
 *   ex : /katana wave                    -> défauts (10 m, 2500 cm/s, 9 dégâts, 150 cm)
 *        /katana wave 500 2500 9 100    -> la future salve du mk2
 *        /katana wave 1000 2500 50 200  -> mk3 qui one-shot les hogs, pour voir la trouée
 */
UCLASS()
class HOSTILEPLANET_API AHP_KatanaCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_KatanaCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
