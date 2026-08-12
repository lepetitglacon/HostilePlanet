#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_AdoCommand.generated.h"

/**
 * Commande de cheat : fait parler ADO tout de suite, sans attendre le declencheur.
 *
 * Usage en jeu :  /ado [replique]
 *   /ado              -> la replique d'intro
 *   /ado Intro        -> pareil, explicitement
 *
 * L'argument est le suffixe du data asset : "Intro" cherche
 * /HostilePlanet/Narrative/MSG_HostilePlanet_ADO_Intro.
 *
 * Elle existe pour prouver que l'audio, l'Event Wwise, le Sender et le data asset sont bons
 * sans avoir a recharger une partie et attendre le delai (docs/recettes/voix-et-messages-ado.md, etape 18).
 */
UCLASS()
class HOSTILEPLANET_API AHP_AdoCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_AdoCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
