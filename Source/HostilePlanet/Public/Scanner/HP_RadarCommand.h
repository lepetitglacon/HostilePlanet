#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_RadarCommand.generated.h"

/**
 * Pilote l'écran du scanner d'objets :
 *
 *   /radar              le dernier relevé (render target, cible, fréquence, témoin)
 *   /radar probe        sonde : on décrit l'écran, on n'y touche pas
 *   /radar mire         mire animée + vérification que notre dessin survit
 *   /radar off          on rend l'écran au jeu
 *
 * C'est l'instrument de l'étape 2 de docs/plan_radar_mobs.md : avant d'écrire un radar, il faut
 * savoir si on peut peindre cet écran du tout, et si ce qu'on peint tient une frame. Les cheats
 * d'abord — la commande existe avant le gameplay, comme partout dans ce mod.
 */
UCLASS()
class HOSTILEPLANET_API AHP_RadarCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_RadarCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
