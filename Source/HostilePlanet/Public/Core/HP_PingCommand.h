#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_PingCommand.generated.h"

/**
 * La commande racine du mod : /hp [on|off]
 *
 *   /hp        etat : mod charge, maitre faune, et les quatre leviers
 *   /hp on     allume TOUTE la faune d'un coup (inventaire + coupure du spawn vanilla +
 *              peuplement + fenetre d'instanciation) — RETENU EN SAUVEGARDE : le maitre
 *              se rearme seul au chargement, plus rien a retaper
 *   /hp off    eteint tout (re-absorption comprise) et rend le spawn au jeu
 *
 * POURQUOI UN MAITRE — la convention « tout demarre eteint » reste vraie brique par brique
 * (c'est l'outil de bisection), mais quatre commandes par session etaient devenues le prix
 * de cette prudence. /hp on les bascule ensemble ; /fauna garde les leviers fins.
 *
 * Historiquement le "hello world" du mod (POC v0) : /hp sans argument repond toujours.
 */
UCLASS()
class HOSTILEPLANET_API AHP_PingCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_PingCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
