#pragma once

#include "CoreMinimal.h"
#include "Resources/FGBuildingDescriptor.h"
#include "HP_CrankTurretDescriptor.generated.h"

/**
 * Ce que le menu de construction montre pour la tourelle à manivelle (#86).
 *
 * Descripteur de BÂTIMENT depuis l'abandon du chemin véhicule (voir `AHP_CrankTurret`) : la
 * tourelle se pose, se démonte et se sauvegarde comme n'importe quel bâtiment du mod, et le joueur
 * y prend les commandes sans que rien ne le possède.
 *
 * La chaîne reste la nôtre : Schematic -> Recipe -> Descriptor -> Buildable.
 */
UCLASS()
class HOSTILEPLANET_API UHP_CrankTurretDescriptor : public UFGBuildingDescriptor
{
	GENERATED_BODY()

public:
	UHP_CrankTurretDescriptor();
};
