#pragma once

#include "CoreMinimal.h"
#include "Resources/FGItemDescriptor.h"
#include "HP_GunBarrelDescriptor.generated.h"

/**
 * Le « canon de tourelle » : la pièce mécanique de la branche bâtiment (#58) —
 * Iron → Steel (vanilla) → Canon → Tourelle.
 *
 * C'est lui qui accroche la tourelle à la production d'acier : le canon s'usine depuis des tubes
 * d'acier, la tourelle en demande deux. Le reste du coût (plaques) reste sur la branche fer.
 */
UCLASS()
class HOSTILEPLANET_API UHP_GunBarrelDescriptor : public UFGItemDescriptor
{
	GENERATED_BODY()

public:
	UHP_GunBarrelDescriptor();

	/** Même piège que la douille (voir UHP_CasingDescriptor) : mCachedStackSize jamais rempli sur un CDO natif. */
	virtual void PostInitProperties() override;
};
