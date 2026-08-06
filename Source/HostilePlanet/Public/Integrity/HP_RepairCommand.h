#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_RepairCommand.generated.h"

/**
 * `/repair` — remet en état le bâtiment visé, en payant le prix (#45, #46).
 *
 * L'OUTIL DE RÉPARATION AVANT L'OUTIL. La carte #45 prévoit un équipement tenu en main ; c'est un
 * asset, donc un passage par l'éditeur. Cette commande fait le même travail — viser, payer, réparer
 * — pour que l'ÉCONOMIE soit jouable et réglable tout de suite. Quand l'équipement existera, il
 * appellera exactement le même calcul de coût et la même consommation de kits ; seul le geste
 * changera.
 *
 * `/repair all` répare tout gratuitement : c'est le cheat de #52, pour enchaîner les essais sans
 * refabriquer des kits entre chaque.
 */
UCLASS()
class HOSTILEPLANET_API AHP_RepairCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_RepairCommand();

	/** Portée (cm) du trace de visée. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet")
	float AimReach = 50000.f;

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;
};
