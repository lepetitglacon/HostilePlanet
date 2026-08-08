#pragma once

#include "CoreMinimal.h"
#include "Resources/FGEquipmentDescriptor.h"
#include "HP_RepairToolDescriptor.generated.h"

/**
 * L'item d'inventaire de l'outil de réparation (#45). Il pointe vers `AHP_RepairTool`.
 *
 * Assets empruntés au jeu — rien à produire. Mesh de la clé à molette pour la version au sol,
 * icônes de la tronçonneuse : c'est l'équipement vanilla dont la vignette lit le plus « outil ».
 */
UCLASS()
class HOSTILEPLANET_API UHP_RepairToolDescriptor : public UFGEquipmentDescriptor
{
	GENERATED_BODY()

public:
	UHP_RepairToolDescriptor();

	/**
	 * ⚠️ Même piège que pour le kit : `UFGItemDescriptor` rend `mCachedStackSize`, calculé depuis
	 * `PostLoad()` — qui n'est JAMAIS appelée sur un CDO natif. Sans ce recalcul, la taille de pile
	 * reste à -1 et l'item est impossible à mettre dans le moindre inventaire, sans un mot dans les
	 * logs. Voir `UHP_MaintenanceKitDescriptor` pour le détail.
	 */
	virtual void PostInitProperties() override;
};
