#pragma once

#include "CoreMinimal.h"
#include "Resources/FGItemDescriptor.h"
#include "HP_PowderDescriptor.generated.h"

/**
 * La « poudre » : l'intermédiaire de la branche munitions (#58) — Copper → Poudre → Munition.
 *
 * C'est elle qui donne son coût à la munition : la production primaire brûle 1 poudre pour
 * 2 munitions, le recyclage des douilles en tire 4 — récupérer ses douilles divise le coût
 * en cuivre par deux (README > Économie de guerre).
 */
UCLASS()
class HOSTILEPLANET_API UHP_PowderDescriptor : public UFGItemDescriptor
{
	GENERATED_BODY()

public:
	UHP_PowderDescriptor();

	/** Même piège que la douille (voir UHP_CasingDescriptor) : mCachedStackSize jamais rempli sur un CDO natif. */
	virtual void PostInitProperties() override;
};
