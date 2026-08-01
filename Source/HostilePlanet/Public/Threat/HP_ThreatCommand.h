#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_ThreatCommand.generated.h"

/**
 * Commande de cheat pour le Threat Level (philosophie "les cheats d'abord").
 *
 * Usage en jeu :
 *   /threat get         -> affiche la valeur globale actuelle
 *   /threat set <n>     -> force la valeur globale (clampée) ET met le calcul auto en pause
 *   /threat add <n>     -> ajoute n (peut être négatif), met l'auto en pause
 *   /threat here        -> menace ressentie à ta position (global + pression locale à venir)
 *   /threat auto on|off -> (ré)active ou fige le calcul auto de l'empreinte
 *   /threat breakdown   -> détaille l'empreinte terme par terme (pour régler les coefficients)
 *
 * Permet de piloter/observer le Threat à la main. Lit/écrit AHP_ThreatSubsystem.
 */
UCLASS()
class HOSTILEPLANET_API AHP_ThreatCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_ThreatCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
