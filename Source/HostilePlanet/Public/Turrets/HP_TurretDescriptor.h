#pragma once

#include "CoreMinimal.h"
#include "Resources/FGBuildingDescriptor.h"
#include "HP_TurretDescriptor.generated.h"

/**
 * Ce que le menu de construction montre : nom, icône, catégorie — et surtout quelle classe poser.
 *
 * Satisfactory ne connaît pas « un bâtiment » mais une chaîne :
 *   Schematic -> débloque -> Recipe -> produit -> BuildingDescriptor -> construit -> Buildable
 *
 * Tout est renseigné ici en C++ : les propriétés de UFGBuildingDescriptor / UFGItemDescriptor sont
 * `protected`, donc accessibles depuis le constructeur d'une sous-classe. Icône et catégories sont
 * empruntées à la Radar Tower — aucun asset à produire.
 */
UCLASS()
class HOSTILEPLANET_API UHP_TurretDescriptor : public UFGBuildingDescriptor
{
	GENERATED_BODY()

public:
	UHP_TurretDescriptor();
};
