#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_DamageCommand.generated.h"

/**
 * Cheat de la boucle de siège (étape 1) : /dmg <n>
 *
 * Inflige n dégâts au bâtiment que le joueur VISE (line trace depuis la caméra).
 * À 0 HP le bâtiment est détruit proprement (dismantle). Prouve le système HP+destruction
 * isolément, avant que les mobs s'en chargent (étape 3).
 */
UCLASS()
class HOSTILEPLANET_API AHP_DamageCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_DamageCommand();

	/** Portée (cm) du trace de visée. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet")
	float AimReach = 50000.f;

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
