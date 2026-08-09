#pragma once

#include "CoreMinimal.h"
#include "Resources/FGItemDescriptor.h"
#include "HP_AmmoDescriptor.generated.h"

/**
 * La « munition de tourelle » : l'item que la tourelle consomme à chaque tir (#58).
 *
 * Remplace la cartouche vanilla (Desc_CartridgeStandard) qui servait de bouche-trou : une munition
 * du mod peut avoir ses propres recettes (production ET recyclage des douilles), son propre coût,
 * et plus tard ses variantes (incendiaire, perforante — plan_arsenal_et_defenses.md).
 *
 * Chaîne : Copper → Poudre → Munition (primaire), Douille + Poudre → Munition (recyclage).
 */
UCLASS()
class HOSTILEPLANET_API UHP_AmmoDescriptor : public UFGItemDescriptor
{
	GENERATED_BODY()

public:
	UHP_AmmoDescriptor();

	/** Même piège que la douille (voir UHP_CasingDescriptor) : mCachedStackSize jamais rempli sur un CDO natif. */
	virtual void PostInitProperties() override;
};
