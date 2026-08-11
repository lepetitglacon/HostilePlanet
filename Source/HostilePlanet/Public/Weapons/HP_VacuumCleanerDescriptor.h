#pragma once

#include "CoreMinimal.h"
#include "Resources/FGEquipmentDescriptor.h"
#include "HP_VacuumCleanerDescriptor.generated.h"

/**
 * L'item d'inventaire du vacuum cleaner (#87). Il pointe vers `AHP_VacuumCleaner`.
 *
 * Mesh convoyeur : le nôtre (SM_HP_VacuumCleaner, réimport statique du même FBX). Icônes
 * empruntées au scanner d'objets — le boîtier tenu à une main dont la vignette lit le plus
 * « appareil » — en attendant des icônes à nous.
 */
UCLASS()
class HOSTILEPLANET_API UHP_VacuumCleanerDescriptor : public UFGEquipmentDescriptor
{
	GENERATED_BODY()

public:
	UHP_VacuumCleanerDescriptor();

	/**
	 * ⚠️ `mCachedStackSize` est calculé depuis `PostLoad()` — jamais appelée sur un CDO natif.
	 * Sans ce recalcul, la taille de pile reste à -1 et l'item n'entre dans AUCUN inventaire,
	 * sans un mot dans les logs. Voir `UHP_MaintenanceKitDescriptor` pour le détail.
	 */
	virtual void PostInitProperties() override;
};
