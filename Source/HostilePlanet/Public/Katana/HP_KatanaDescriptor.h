#pragma once

#include "CoreMinimal.h"
#include "Resources/FGEquipmentDescriptor.h"
#include "HP_KatanaDescriptor.generated.h"

/**
 * L'ITEM katana : ce qui vit dans l'inventaire et s'équipe dans la barre d'outils.
 * Chaîne complète et pièges : docs/recettes/equipement-tenu-en-main.md.
 */
UCLASS()
class HOSTILEPLANET_API UHP_KatanaDescriptor : public UFGEquipmentDescriptor
{
	GENERATED_BODY()

public:
	UHP_KatanaDescriptor();

	/** mCachedStackSize n'est jamais calculé sur un CDO natif : sans ce recalcul,
	 *  GetStackSize() rend -1 et l'item n'entre dans AUCUN inventaire, sans un mot. */
	virtual void PostInitProperties() override;
};
