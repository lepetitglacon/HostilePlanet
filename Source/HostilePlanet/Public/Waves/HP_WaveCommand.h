#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_WaveCommand.generated.h"

class UCommandSender;

/**
 * Cheats des assauts du director (#74, étape 7). La commande garde son nom historique (#50) mais
 * ne parle plus qu'au director de faune : AHP_WaveSubsystem n'existe plus, un assaut est un
 * groupe de rôle `Assault`.
 *
 *   /wave spawn [n] [dist_m]  un assaut de n creatures (defaut 4) parti a dist metres (defaut
 *                             300) du joueur, droit sur lui — trajet hors champ, materialisation
 *                             par la fenetre d'instanciation
 *   /wave list                les assauts en cours (effectif, distance, etat)
 *   /wave kill                dissout tous les assauts (re-absorption, records supprimes)
 *   /wave debug [on|off]      calque des assauts : mat cyan = la wave, mat rouge = sa cible,
 *                             chemin vert (navmesh) / orange (filet terrain), piquets jaunes =
 *                             waypoints (le courant plus haut)
 */
UCLASS()
class HOSTILEPLANET_API AHP_WaveCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_WaveCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
