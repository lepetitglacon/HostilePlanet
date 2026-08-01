#pragma once

#include "CoreMinimal.h"
#include "Module/GameWorldModule.h"
#include "HP_GameWorldModule.generated.h"

/**
 * Module racine "GameWorld" du mod, en C++ (pas de Blueprint).
 *
 * SML découvre automatiquement les sous-classes natives de UGameWorldModule
 * dont bRootModule == true, et enregistre leur contenu (ici : nos commandes de chat).
 */
UCLASS()
class HOSTILEPLANET_API UHP_GameWorldModule : public UGameWorldModule
{
	GENERATED_BODY()

public:
	UHP_GameWorldModule();
};
